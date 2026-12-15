#include "game/vehicledata.h"

#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <string.h>

#include "assets/ds_formats.h"
#include "game/streaming.h"
#include "hud/hud.h"
#include "mem/mem.h"

namespace vehdata {

static_assert(sizeof(Info) == sizeof(ds::VehInfo) &&
              offsetof(Info, mass) == offsetof(ds::VehInfo, mass) &&
              offsetof(Info, ext) == offsetof(ds::VehInfo, ext) &&
              offsetof(Info, fly) == offsetof(ds::VehInfo, fly));
static_assert(sizeof(WaterPolygon) == sizeof(ds::WaterPoly) &&
              sizeof(TrackInfo) == sizeof(ds::TrackInfo) &&
              sizeof(TrackNode) == sizeof(ds::TrackNode));

// DVEH subtype in bits 0..3 (15 = unknown), archive bit 4,
// IDE class + 1 in bits 5..8, spawn frequency in bits 9..15.
struct Index { uint16_t modelId, flags; };
static_assert(sizeof(Index) == 4 && VEH_TRAILER < 15);

static FILE* s_file;
static ds::VehHeader s_hdr;
static Index* s_index;
static uint8_t (*s_colours)[4];
static ds::VehSurface* s_surf;
static int s_cached = -1;
static Info s_cache;
static bool s_tried;

static bool s_indexReady;
bool ready() { return s_indexReady; }
int count() { return ready() ? s_hdr.numVehicles : 0; }
int modelId(int i) { return (unsigned)i < (unsigned)count() ? s_index[i].modelId : -1; }
uint8_t type(int i) {
	const unsigned t = (unsigned)i < (unsigned)count() ? s_index[i].flags & 15 : 15;
	return t <= VEH_TRAILER ? (uint8_t)t : (uint8_t)VEH_UNKNOWN;
}

static bool readAt(uint32_t offset, void* out, uint32_t size) {
	return s_file && !fseek(s_file, (long)offset, SEEK_SET) && fread(out, 1, size, s_file) == size;
}

int waterCount() { return s_file ? s_hdr.numWater : 0; }
bool readWater(WaterPolygon* out, int n) {
	return out && n == waterCount() &&
	       readAt(s_hdr.waterOffset, out, (uint32_t)n * sizeof(ds::WaterPoly));
}
int trackCount() { return s_file ? s_hdr.numTracks : 0; }
int trackNodeCount() { return s_file ? s_hdr.numTrackNodes : 0; }
bool readTracks(TrackInfo* tracks, TrackNode* nodes) {
	if (!tracks || !nodes || !s_file) return false;
	const uint32_t bytes = (uint32_t)s_hdr.numTracks * sizeof(ds::TrackInfo);
	return readAt(s_hdr.trackOffset, tracks, bytes) &&
	       readAt(s_hdr.trackOffset + bytes, nodes,
	              s_hdr.numTrackNodes * sizeof(ds::TrackNode));
}

bool read(int i, Info& out) {
	if (!s_file || (unsigned)i >= (unsigned)count()) return false;
	if (i != s_cached) {
		if (fseek(s_file, (long)(s_hdr.vehOffset + i * sizeof(ds::VehInfo)), SEEK_SET) ||
		    fread(&s_cache, sizeof s_cache, 1, s_file) != 1)
			return false;
		s_cached = i;
	}
	out = s_cache;
	return true;
}

void colour(int index, uint8_t& r, uint8_t& g, uint8_t& b) {
	if (!s_colours || (unsigned)index >= s_hdr.numColours) index = 1;
	if (!s_colours) { r = g = b = 200; return; }
	r = s_colours[index][0];
	g = s_colours[index][1];
	b = s_colours[index][2];
}

// SURFACE_WHEELBASE is in the RUBBER adhesion group (0)
float tyreAdhesion(uint8_t surface) {
	const int g = s_surf && surface < s_hdr.numSurfaces ? s_surf[surface].adhesionGroup : 2;
	return s_hdr.adhesive[g < 6 ? g : 2][0];
}

float wetMultiplier(uint8_t surface, float wetRoads) {
	const int w = s_surf && surface < s_hdr.numSurfaces ? s_surf[surface].wetGrip : 0;
	return (float)w * 0.01f * wetRoads + 1.0f;
}

int surfaceGroup(uint8_t surface) {
	const int g = s_surf && surface < s_hdr.numSurfaces ? s_surf[surface].adhesionGroup : 2;
	return g < 6 ? g : 2;
}
int wetGrip(uint8_t surface) { return s_surf && surface < s_hdr.numSurfaces ? s_surf[surface].wetGrip : 0; }
float groupAdhesion(int g) { return s_hdr.adhesive[g < 6 && g >= 0 ? g : 2][0]; }

uint8_t skidmark(uint8_t surface) {
	return s_surf && surface < s_hdr.numSurfaces ? s_surf[surface].skidmark : 0;
}

bool inArchive(int i) { return (unsigned)i < (unsigned)count() && (s_index[i].flags & 16); }
int carClass(int i) { return (unsigned)i < (unsigned)count() ? ((s_index[i].flags >> 5) & 15) - 1 : -1; }
int frequency(int i) { return (unsigned)i < (unsigned)count() ? s_index[i].flags >> 9 : 0; }

static void parseClass(char* line) {
	static const char* const classes[] = {
		"normal", "poorfamily", "richfamily", "executive", "worker", "big", "taxi",
		"moped", "motorbike", "leisureboat", "workerboat", "bicycle"
	};
	char* cursor = nullptr;
	const char* sep = " ,\t\r\n";
	char* token = strtok_r(line, sep, &cursor);
	if (!token || *token < '0' || *token > '9') return;
	const int index = findModel(atoi(token));
	if (index < 0) return;
	for (int col = 1; col <= 7 && token; ++col) token = strtok_r(nullptr, sep, &cursor);
	if (!token) return;
	const char* weight = strtok_r(nullptr, sep, &cursor);
	const int freq = weight ? atoi(weight) : 1;
	auto& flags = s_index[index].flags;
	flags = (flags & 31) | ((freq < 0 ? 0 : freq > 127 ? 127 : freq) << 9);
	for (unsigned k = 0; k < sizeof classes / sizeof *classes; ++k) {
		if (strcasecmp(token, classes[k])) continue;
		flags |= (k + 1) << 5;
		break;
	}
}

// Keep the copcar script's model scan off the paged DSPK directory in gameplay.
bool indexModelsStep() {
	static FILE* ide;
	static int next;
	if (!s_index) return true;
	if (next < s_hdr.numVehicles) {
		constexpr int chunk = 12;
		const int left = s_hdr.numVehicles - next;
		const int n = left < chunk ? left : chunk;
		mem::Scratch scratch;
		auto* records = (Info*)scratch.alloc(n * sizeof(Info));
		if (!records || !readAt(s_hdr.vehOffset + next * sizeof(Info), records, n * sizeof(Info))) {
			hud::log("vehicles.dveh index read failed");
			mem::free(s_index);
			s_index = nullptr;
			return true;
		}
		for (int k = 0; k < n; ++k) {
			const auto& v = records[k];
			char name[32];
			snprintf(name, sizeof name, "%.24s.dff", v.model);
			ds::PackEntry entry;
			const unsigned type = v.type <= VEH_TRAILER ? v.type : 15;
			const unsigned archive = streaming::g_models.find(name, entry) ? 16 : 0;
			s_index[next + k] = { v.modelId, uint16_t(type | archive | (1 << 9)) };
		}
		next += n;
		if (next < s_hdr.numVehicles) return false;
		s_indexReady = true;
		ide = fopen("game:/data/vehicles.ide", "rb");
	}
	if (!ide) return true;
	char line[256];
	for (int i = 0; i < 32; ++i) {
		if (fgets(line, sizeof line, ide)) { parseClass(line); continue; }
		fclose(ide);
		ide = nullptr;
		return true;
	}
	return false;
}

bool initStep() {
	if (s_tried) return true;
	s_tried = true;
	s_file = fopen("game:/data/vehicles.dveh", "rb");
	if (!s_file || fread(&s_hdr, sizeof s_hdr, 1, s_file) != 1 || s_hdr.magic != DS_FOURCC('D', 'V', 'E', 'H') ||
	    s_hdr.version != 2 || !s_hdr.numVehicles) {
		hud::log("\x1b[33mvehicles.dveh missing: no vehicles\x1b[39m");
		if (s_file) fclose(s_file);
		s_file = nullptr;
		return true;
	}
	s_index = (Index*)mem::alloc(sizeof(Index) * s_hdr.numVehicles, mem::TAG_WORLD);
	s_colours = (uint8_t(*)[4])mem::alloc(4 * (s_hdr.numColours ? s_hdr.numColours : 1), mem::TAG_WORLD);
	s_surf = (ds::VehSurface*)mem::alloc(sizeof(ds::VehSurface) * (s_hdr.numSurfaces ? s_hdr.numSurfaces : 1), mem::TAG_WORLD);
	bool ok = s_index && s_colours && s_surf;
	ok = ok && !fseek(s_file, (long)s_hdr.colourOffset, SEEK_SET) &&
	     fread(s_colours, 4, s_hdr.numColours, s_file) == s_hdr.numColours;
	ok = ok && !fseek(s_file, (long)s_hdr.surfaceOffset, SEEK_SET) &&
	     fread(s_surf, sizeof(ds::VehSurface), s_hdr.numSurfaces, s_file) == s_hdr.numSurfaces;
	if (!ok) {
		mem::free(s_index);
		mem::free(s_colours);
		mem::free(s_surf);
		s_index = nullptr;
		s_colours = nullptr;
		s_surf = nullptr;
		hud::log("\x1b[31mvehicles.dveh read failed\x1b[39m");
		return true;
	}
	hud::log("vehicles: %u models, %u colours", s_hdr.numVehicles, s_hdr.numColours);
	return true;
}

}
