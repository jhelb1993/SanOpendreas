#pragma once
#include "platform/nds/assets/ds_formats.h"
#include "game/scm_clothes.h"
#include "platform/save.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace save {

static constexpr uint32_t MAGIC = 0x53494d47; // 'GMIS'
static constexpr uint16_t VERSION_V2 = 2;
static constexpr uint16_t VERSION_V3 = 3;
static constexpr uint16_t VERSION_V4 = 4;
static constexpr uint16_t VERSION_V5 = 5;

struct RecordV2 {
	uint32_t magic;
	uint16_t version;
	uint8_t passed, reserved;
	int32_t money;
	uint32_t check;
};
static_assert(sizeof(RecordV2) == 16);

struct RecordV3 {
	uint32_t magic;
	uint16_t version;
	uint8_t passed, flags;
	int32_t money;
	float x, y, z, heading;
	uint8_t area, clockH, clockM, clockDay;
	uint8_t clockMonth, pad[3];
	uint16_t health, armour;
	int16_t weaponType, weaponAmmo;
	uint32_t reserved[4];
	uint32_t crc;
};
static_assert(sizeof(RecordV3) == 64);

struct WireGlobal {
	uint16_t offset;
	uint16_t pad;
	int32_t value;
};
static_assert(sizeof(WireGlobal) == 8);

struct RecordV4 {
	uint32_t magic;
	uint16_t version;
	uint8_t passed, flags; // flags bit 0 = hasState, bits 1..6 = taxi progress in v10
	int32_t money;
	float x, y, z, heading;
	uint8_t area, clockH, clockM, clockDay;
	uint8_t clockMonth, wantedLevel, equippedSlot, highFade; // reserved in v4
	uint16_t health, armour;
	int16_t outsideEntry;
	uint16_t vigilanteBest;
	uint8_t entryOn[64];
	uint8_t entryOff[64];
	int16_t weaponType[NUM_WEAPON_SLOTS];
	int16_t weaponAmmo[NUM_WEAPON_SLOTS];
	uint16_t numGlobals;
	uint16_t vigilanteStops;
	WireGlobal globals[MAX_SAVED_GLOBALS];
	uint32_t crc;
};

static uint32_t checksumV2(const RecordV2& r) {
	return r.magic ^ ((uint32_t)r.version << 16 | (uint32_t)r.passed << 8 | r.reserved) ^
	       (uint32_t)r.money ^ 0xa62b317du;
}

static constexpr uint16_t VERSION_V6 = 6;
struct RecordV6 {
	RecordV4 base;
	ds::PickupProgress pickups;
	uint32_t crc;
};

static constexpr uint16_t VERSION_V7 = 7;
struct RecordV7 {
	RecordV4 base;
	ds::PickupProgress pickups;
	ds::JumpProgress jumps;
	uint32_t crc;
};

static constexpr uint16_t VERSION_V8 = 8;
static constexpr uint16_t VERSION_V9 = 9; // same size as v8
static constexpr uint16_t VERSION_V10 = 10; // two reserved words in RecordV4
struct RecordV8 {
	RecordV4 base;
	ds::PickupProgress pickups;
	ds::JumpProgress jumps;
	ds::FitnessProgress fitness;
	uint32_t crc;
};

static constexpr uint16_t VERSION_V11 = 11;
struct RecordV11 {
	RecordV4 base;
	ds::PickupProgress pickups;
	ds::JumpProgress jumps;
	ds::FitnessProgress fitness;
	ds::TurfProgress turf;
	uint32_t crc;
};

static constexpr uint16_t VERSION_V12 = 12;
struct RecordV12 {
	RecordV4 base;
	ds::PickupProgress pickups;
	ds::JumpProgress jumps;
	ds::FitnessProgress fitness;
	ds::TurfProgress turf;
	ds::GarageProgress cars[16];
	uint32_t crc;
};

static constexpr uint16_t VERSION_V13 = 13;
static constexpr uint16_t VERSION_V14 = ds::GMIS_VERSION_WITH_OUTFIT;
struct RecordV13 {
	RecordV4 base;
	ds::PickupProgress pickups;
	ds::JumpProgress jumps;
	ds::FitnessProgress fitness;
	ds::TurfProgress turf;
	ds::GarageProgress cars[16];
	ds::GarageTuning tuning[16];
	uint32_t crc;
};

static uint32_t crc32(const void* data, size_t len) {
	const uint8_t* p = (const uint8_t*)data;
	uint32_t c = 0xFFFFFFFFu;
	for (size_t i = 0; i < len; i++) {
		c ^= p[i];
		for (int b = 0; b < 8; b++) c = (c >> 1) ^ (0xEDB88320u & -(c & 1u));
	}
	return ~c;
}


// A default outfit fits GMIS v13. V14 adds the complete CJ wardrobe and
// unsigned ammo counts. Keep the legacy prefix and validate the whole record.
struct Extras {
    scm::Clothes clothes;
    uint16_t ammo[NUM_WEAPON_SLOTS];
    uint16_t hasOutfit;
};
static_assert(sizeof(Extras)==172);
struct RecordV14 {
    RecordV13 prefix;
    Extras extra;
    uint32_t crc;
};

static ReadStatus decode(FILE* file, Progress& out, Extras* extra=nullptr) {
	if (!file) return ReadStatus::MISSING;
	// Keep the shared v4 prefix in place. The extra byte rejects oversized files.
	struct { RecordV14 record; uint8_t extra; } input;
	auto* buf=reinterpret_cast<uint8_t*>(&input);
	const size_t n = fread(buf, 1, sizeof(RecordV14)+1, file);
	const bool error = ferror(file);
	fclose(file);
	if (error) return ReadStatus::INVALID;
	out = {};

	if (n == sizeof(RecordV2)) {
		RecordV2 r{};
		memcpy(&r, buf, sizeof r);
		if (r.magic != MAGIC || r.version != VERSION_V2 || r.passed > 2 ||
		    r.reserved != 0 || r.money < 0 || r.money > 99999999 || r.check != checksumV2(r))
			return ReadStatus::INVALID;
		out.missionsPassed = r.passed;
		out.money = r.money;
		return ReadStatus::OK;
	}
	if (n == sizeof(RecordV3)) {
		RecordV3 r{};
		memcpy(&r, buf, sizeof r);
		if (r.magic != MAGIC || r.version != VERSION_V3 || r.passed > 2 ||
		    r.money < 0 || r.money > 99999999 || r.area > 18 ||
		    r.clockH >= 24 || r.clockM >= 60 ||
		    r.crc != crc32(&r, sizeof(RecordV3) - sizeof(uint32_t)))
			return ReadStatus::INVALID;
		out.missionsPassed = r.passed;
		out.money = r.money;
		out.hasState = (r.flags & 1u) != 0 && isfinite(r.x) && isfinite(r.y) &&
		               isfinite(r.z) && isfinite(r.heading) &&
		               fabsf(r.x) < 4000.0f && fabsf(r.y) < 4000.0f && fabsf(r.z) < 2000.0f;
		if ((r.flags & 1u) && !out.hasState) return ReadStatus::INVALID;
		out.x = r.x; out.y = r.y; out.z = r.z; out.heading = r.heading;
		out.area = r.area;
		out.clockH = r.clockH; out.clockM = r.clockM;
		out.clockDay = r.clockDay ? r.clockDay : 1;
		out.clockMonth = r.clockMonth ? r.clockMonth : 1;
		out.health = r.health ? r.health : 100;
		out.armour = r.armour;
		if (r.weaponType > 0 && r.weaponAmmo > 0) {
			out.weaponType[2] = r.weaponType;
			out.weaponAmmo[2] = r.weaponAmmo;
			out.equippedSlot = 2;
		}
		return ReadStatus::OK;
	}
	const bool full = n == sizeof(RecordV14);
	const bool tuned = full || n == sizeof(RecordV13);
	const bool hasCars = tuned || n == sizeof(RecordV12);
	const bool hasTurf = hasCars || n == sizeof(RecordV11);
	const bool hasFitness = hasTurf || n == sizeof(RecordV8);
	const bool hasJumps = hasFitness || n == sizeof(RecordV7);
	const bool extended = hasJumps || n == sizeof(RecordV6);
	if (extended || n == sizeof(RecordV4)) {
		const auto& r=input.record.prefix.base;
		if (extended) {
			uint32_t check;
			memcpy(&check, buf+n-4, 4);
			if (check != crc32(buf, n-4)) return ReadStatus::INVALID;
			memcpy(out.pickups, buf+sizeof r, sizeof out.pickups);
			if (hasJumps) memcpy(out.jumps,buf+sizeof r+sizeof(ds::PickupProgress),sizeof out.jumps);
		}
		if (hasFitness) {
			ds::FitnessProgress f;
			memcpy(&f, buf + sizeof(RecordV8) - 4 - sizeof f, sizeof f);
			if (hasTurf) {
				const auto& turf=input.record.prefix.turf;
				if (turf.enabled>1) return ReadStatus::INVALID;
				for (uint8_t bits:turf.territory)
					if ((bits & (bits>>1)) & 0x55) return ReadStatus::INVALID;
				out.gangWars=turf.enabled;
				out.zoneHash=turf.zoneHash;
				memcpy(out.territory,turf.territory,sizeof out.territory);
			}
			if (!(f.maxHealth >= 1 && f.maxHealth <= 65535 && f.maxArmour >= 0 && f.maxArmour <= 65535 &&
			      f.fat >= 0 && f.fat <= 1000 && f.muscle >= 0 && f.muscle <= 1000 &&
			      f.stamina >= 0 && f.stamina <= 1000 && f.healthStat >= 569 && f.healthStat <= 1000 &&
			      f.training < 36000 && f.conditioning < 18000 && f.ticks[0] < 18000 &&
			      f.ticks[1] < 18000 && f.ticks[2] < 18000 && f.ticks[3] < 10800))
				return ReadStatus::INVALID;
			out.maxHealth = f.maxHealth;
			out.maxArmour = f.maxArmour;
			out.fat = f.fat;
			out.muscle = f.muscle;
			out.style = f.style;
			out.moves = f.moves;
			if (r.version >= VERSION_V10) {
				if (r.vigilanteBest > 12 || r.vigilanteBest > r.vigilanteStops) return ReadStatus::INVALID;
				out.taxiFares = r.flags >> 1;
				if (out.taxiFares > 50) return ReadStatus::INVALID;
				out.vigilanteBest = r.vigilanteBest;
				out.vigilanteStops = r.vigilanteStops;
			}
			if (r.version >= VERSION_V9) {
				if (f.learnedStyles > 7) return ReadStatus::INVALID;
				out.learnedStyles = f.learnedStyles;
			}
			out.fitness = {f.stamina, f.healthStat, f.hoursHungry, f.training, f.conditioning, {}};
			memcpy(out.fitness.ticks, f.ticks, sizeof f.ticks);
		}
		if (hasCars) {
			static_assert(sizeof out.cars == sizeof(RecordV12::cars));
			memcpy(out.cars,input.record.prefix.cars,sizeof out.cars);
		}
		if (tuned) {
			static_assert(sizeof out.tuning==sizeof input.record.prefix.tuning);
			memcpy(out.tuning,input.record.prefix.tuning,sizeof out.tuning);
			for (const auto& t:out.tuning) {
				if (t.paint>3 || t.charge>600) return ReadStatus::INVALID;
				for (auto part:t.parts) if (part>194) return ReadStatus::INVALID;
			}
		}
		const bool versionOK = full ? r.version==VERSION_V14 :
		    tuned ? r.version==VERSION_V13 : hasCars ? r.version==VERSION_V12 :
		    hasTurf ? r.version==VERSION_V11 : hasFitness ? (r.version>=VERSION_V8 && r.version<=VERSION_V10) :
		    extended ? r.version==(hasJumps ? VERSION_V7 : VERSION_V6) :
		    (r.version==VERSION_V4 || r.version==VERSION_V5);
		if (r.magic != MAGIC || !versionOK || r.passed > 150 ||
		    r.money < (full ? -9999999 : 0) || r.money > 99999999 || r.area > 18 ||
		    r.clockH >= 24 || r.clockM >= 60 || r.numGlobals > MAX_SAVED_GLOBALS ||
		    r.crc != crc32(&r, sizeof(RecordV4) - sizeof(uint32_t)))
			return ReadStatus::INVALID;
		out.missionsPassed = r.passed;
		out.money = r.money;
		out.hasState = (r.flags & 1u) != 0 && isfinite(r.x) && isfinite(r.y) &&
		               isfinite(r.z) && isfinite(r.heading) &&
		               fabsf(r.x) < 4000.0f && fabsf(r.y) < 4000.0f && fabsf(r.z) < 2000.0f;
		if ((r.flags & 1u) && !out.hasState) return ReadStatus::INVALID;
		out.x = r.x; out.y = r.y; out.z = r.z; out.heading = r.heading;
		out.area = r.area;
		out.clockH = r.clockH; out.clockM = r.clockM;
		out.clockDay = r.clockDay ? r.clockDay : 1;
		out.clockMonth = r.clockMonth ? r.clockMonth : 1;
		out.highFade = r.version >= VERSION_V5 && r.highFade != 0;
		out.wantedLevel = r.wantedLevel <= 6 ? r.wantedLevel : 0;
		out.equippedSlot = r.equippedSlot < NUM_WEAPON_SLOTS ? r.equippedSlot : 0;
		out.health = r.health ? r.health : 100;
		out.armour = r.armour;
		out.outsideEntry = r.outsideEntry;
		memcpy(out.entryOn, r.entryOn, 64);
		memcpy(out.entryOff, r.entryOff, 64);
		memcpy(out.weaponType, r.weaponType, sizeof out.weaponType);
		memcpy(out.weaponAmmo, r.weaponAmmo, sizeof out.weaponAmmo);
		if (full) {
            if (input.record.extra.hasOutfit!=1) return ReadStatus::INVALID;
            if (extra) *extra=input.record.extra;
        }
		out.numGlobals = r.numGlobals;
		for (uint16_t i = 0; i < r.numGlobals; i++) {
			out.globals[i].offset = r.globals[i].offset;
			out.globals[i].value = r.globals[i].value;
		}
		return ReadStatus::OK;
	}
	return ReadStatus::INVALID;
}

static void pack(RecordV14& data,const Progress& progress,const Extras* extra) {
	auto& record=data.prefix;
	memcpy(record.tuning,progress.tuning,sizeof record.tuning);
	memcpy(record.cars,progress.cars,sizeof record.cars);
	auto& r = record.base;
	r.magic = MAGIC;
	r.version = extra ? VERSION_V14 : VERSION_V13;
	r.vigilanteBest = progress.vigilanteBest;
	r.vigilanteStops = progress.vigilanteStops;
	r.highFade = progress.highFade;
	r.passed = progress.missionsPassed;
	r.flags = (progress.hasState ? 1u : 0u) | (progress.taxiFares << 1);
	r.money = progress.money;
	r.x = progress.x; r.y = progress.y; r.z = progress.z; r.heading = progress.heading;
	r.area = progress.area;
	r.clockH = progress.clockH < 24 ? progress.clockH : 12;
	r.clockM = progress.clockM < 60 ? progress.clockM : 0;
	r.clockDay = progress.clockDay ? progress.clockDay : 1;
	r.clockMonth = progress.clockMonth ? progress.clockMonth : 1;
	r.wantedLevel = progress.wantedLevel <= 6 ? progress.wantedLevel : 0;
	r.equippedSlot = progress.equippedSlot < NUM_WEAPON_SLOTS ? progress.equippedSlot : 0;
	r.health = progress.health;
	r.armour = progress.armour;
	r.outsideEntry = progress.outsideEntry;
	memcpy(r.entryOn, progress.entryOn, 64);
	memcpy(r.entryOff, progress.entryOff, 64);
	memcpy(r.weaponType, progress.weaponType, sizeof r.weaponType);
	memcpy(r.weaponAmmo, progress.weaponAmmo, sizeof r.weaponAmmo);
	const uint16_t ng = progress.numGlobals < MAX_SAVED_GLOBALS ? progress.numGlobals : (uint16_t)MAX_SAVED_GLOBALS;
	r.numGlobals = ng;
	for (uint16_t i = 0; i < ng; i++) {
		r.globals[i].offset = progress.globals[i].offset;
		r.globals[i].value = progress.globals[i].value;
	}
	r.crc = crc32(&r, sizeof(RecordV4) - sizeof(uint32_t));
	static_assert(sizeof record.pickups.bits == sizeof progress.pickups);
	memcpy(record.pickups.bits, progress.pickups, sizeof progress.pickups);
	static_assert(sizeof record.jumps.bits == sizeof progress.jumps);
	memcpy(record.jumps.bits,progress.jumps,sizeof progress.jumps);
	const auto& f = progress.fitness;
	record.fitness = {progress.maxHealth, progress.maxArmour, progress.fat, progress.muscle, f.stamina,
	                  f.healthStat, f.hoursHungry, f.training, f.conditioning, {}, progress.style, progress.moves, progress.learnedStyles, 0};
	memcpy(record.fitness.ticks, f.ticks, sizeof f.ticks);
	record.turf.zoneHash=progress.zoneHash;
	record.turf.enabled=progress.gangWars;
	static_assert(sizeof record.turf.territory==sizeof progress.territory);
	memcpy(record.turf.territory,progress.territory,sizeof progress.territory);
	record.crc = crc32(&record, sizeof record - sizeof record.crc);
    if (extra) {
        data.extra=*extra;
        data.crc=crc32(&data,sizeof data-sizeof data.crc);
    }
}

static bool encode(FILE* file,const Progress& progress,const Extras* extra=nullptr) {
    if (!file) return false;
    RecordV14 data{};
    pack(data,progress,extra);
    const auto& record=data.prefix;
    const size_t bytes=extra ? sizeof data : sizeof record;
    const bool ok=fwrite(&data,bytes,1,file)==1 && fflush(file)==0;
    return fclose(file)==0 && ok;
}
}
