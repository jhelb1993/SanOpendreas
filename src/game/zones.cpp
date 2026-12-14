#include "game/zones.h"

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdint.h>

#include "mem/mem.h"
#include "platform/files.h"

namespace zones {

struct Zone { int32_t x1, y1, x2, y2; char gxt[10], label[8]; int16_t low, high; };   // 1/16 m: integer lookups
static Zone* s_zones;
static int s_count;
struct CityBox { float left,bottom,low,right,top,high; int level; };
static CityBox s_cities[16];
static int s_cityCount;

int cityAt(float x,float y,float z) {
	for (int i=0; i<s_cityCount; ++i) {
		const auto& b = s_cities[i];
		if (x>=b.left && x<=b.right && y>=b.bottom && y<=b.top && z>=b.low && z<=b.high) return b.level;
	}
	return 0;
}

bool contains(const char* label,float x,float y,bool infoKey) {
	char key[9]{};
	for (int k=0; k<8 && label[k]; ++k)
		key[k] = label[k] >= 'a' && label[k] <= 'z' ? label[k]-32 : label[k];
	for (int i=0; i<s_count; ++i) {
		const auto& b = s_zones[i];
		if (!strncmp(key,infoKey ? b.gxt : b.label,8) &&
		    x*16>=b.x1 && x*16<=b.x2 && y*16>=b.y1 && y*16<=b.y2) return true;
	}
	return false;
}
static bool s_loaded;

// info.zon lines: NAME, type, x1,y1,z1, x2,y2,z2, island, GXTKEY
static bool parse(const char* line, Zone& z) {
	float x1, y1, x2, y2, z1, z2;
	char name[12], gkey[12];
	int type, island;
	// fields: skip name, type; grab x1 y1 z1 x2 y2 z2 island gxtkey
	if (sscanf(line, "%11[^,], %d, %f, %f, %f, %f, %f, %f, %d, %11[^,\r\n]",
	           name, &type, &x1, &y1, &z1, &x2, &y2, &z2, &island, gkey) != 10 || type != 0)
		return false;   // only info zones (not gang/navig fields)
	z.x1 = (int32_t)(x1 * 16.0f); z.y1 = (int32_t)(y1 * 16.0f);
	z.x2 = (int32_t)(x2 * 16.0f); z.y2 = (int32_t)(y2 * 16.0f);
	z.low=(int16_t)roundf(fmaxf(-32768.f,fminf(32767.f,z1*16)));
	z.high=(int16_t)roundf(fmaxf(-32768.f,fminf(32767.f,z2*16)));
	memset(z.label, 0, sizeof z.label);
	for (unsigned i = 0; i < sizeof z.label && name[i]; ++i)
		z.label[i] = name[i] >= 'a' && name[i] <= 'z' ? name[i] - 32 : name[i];
	strncpy(z.gxt, gkey, sizeof z.gxt - 1);
	z.gxt[sizeof z.gxt - 1] = 0;
	return true;
}

// Two passes over the file (count, then fill) so the table is one exact PERM
// block instead of a growing realloc'd array.
static void load() {
	s_loaded = true;
	if (FILE* map = files::open("game:/data/map.zon","r")) {
		char row[160];
		while (s_cityCount < 16 && fgets(row,sizeof row,map)) {
			auto& b = s_cities[s_cityCount];
			int type;
			if (sscanf(row,"%*[^,], %d, %f, %f, %f, %f, %f, %f, %d",&type,
			           &b.left,&b.bottom,&b.low,&b.right,&b.top,&b.high,&b.level)==8 && type==3) ++s_cityCount;
		}
		fclose(map);
	}
	FILE* f = files::open("game:/data/info.zon", "r");
	if (!f) return;
	char line[256];
	Zone z;
	int n = 0;
	while (fgets(line, sizeof line, f))
		if (strchr(line, ',') && parse(line, z)) n++;
	s_zones = n ? (Zone*)mem::perm(n * sizeof(Zone), mem::TAG_WORLD) : nullptr;
	fseek(f, 0, SEEK_SET);
	while (s_zones && s_count < n && fgets(line, sizeof line, f))
		if (strchr(line, ',') && parse(line, s_zones[s_count])) s_count++;
	fclose(f);
}

// SCM refers to the unique zone label (GAN1), not its HUD key (GAN).
int findInfo(const char* label, int16_t bounds[4]) {
	if (!label || !*label) return -1;
	char key[8] = {};
	for (unsigned i = 0; i < sizeof key && label[i]; ++i)
		key[i] = label[i] >= 'a' && label[i] <= 'z' ? label[i] - 32 : label[i];
	for (int i = 0; i < s_count; ++i) {
		const Zone& z = s_zones[i];
		if (memcmp(z.label, key, sizeof key)) continue;
		bounds[0] = z.x1 / 16; bounds[1] = z.y1 / 16;
		bounds[2] = z.x2 / 16; bounds[3] = z.y2 / 16;
		return i;
	}
	return -1;
}

static const Zone* smallest(float x,float y,const float* height) {
	if (!(fabsf(x)<=32768 && fabsf(y)<=32768)) return nullptr;
	const float iz=height ? *height*16.f : 0;
	const Zone* best = nullptr;
	int64_t bestArea = INT64_MAX;
	const int32_t ix = (int32_t)(x * 16.0f), iy = (int32_t)(y * 16.0f);
	for (int i = 0; i < s_count; i++) {
		const Zone& z = s_zones[i];
		if (ix < z.x1 || ix > z.x2 || iy < z.y1 || iy > z.y2) continue;
		if (height && !(iz>=z.low && iz<=z.high)) continue;
		const int64_t a = (int64_t)(z.x2 - z.x1) * (z.y2 - z.y1);
		if (a < bestArea) { bestArea = a; best = &z; }
	}
	return best;
}

void scriptName(float x,float y,float z,bool info,char out[8]) {
	const auto* zone=smallest(x,y,&z);
	memset(out,0,8);
	if (!zone) return;
	const char* src=info ? zone->label : zone->gxt;
	for (int i=0;i<8 && src[i];++i) out[i]=src[i];
}

const GxtChar* nameAt(float x,float y) {
	if (!s_loaded) load();
	const auto* best=smallest(x,y,nullptr);
	return best ? TheText.get(best->gxt) : nullptr;
}

void preload() {
	if (!s_loaded) load();
}

}
