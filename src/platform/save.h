#pragma once

#include <stdint.h>
#include "game/fitness.h"
#include "game/scm_garages.h"

namespace save {

constexpr int MAX_SLOTS = 8;           // Pause-menu slots 1..8 (slot 0 = autosave)
constexpr int NUM_WEAPON_SLOTS = 13;
constexpr int MAX_SAVED_GLOBALS = 256; // Non-zero SCM global (byteOffset, value) deltas

struct ScmGlobalDelta {
	uint16_t offset;
	int32_t value;
};

// Logical progress + full player/inventory/SCM snapshot; backend owns wire codec & path.
struct Progress {
	scm::GarageCars cars;
	scm::GarageTuning tuning;
	uint8_t jumps[9];
	bool gangWars;
	uint32_t zoneHash;
	uint8_t territory[128]; // two bits per DPED zone
	uint8_t pickups[23]; // stock collectibles and property purchases
	uint8_t missionsPassed;
	uint8_t taxiFares = 0;
	uint16_t vigilanteBest = 0, vigilanteStops = 0;
	int32_t money;
	bool highFade;
	bool hasState;
	float x, y, z, heading;
	uint8_t area;
	uint8_t clockH, clockM, clockDay, clockMonth;
	uint16_t health, armour;
	player::Fitness fitness;
	float maxHealth = 100, maxArmour = 100, fat = 0, muscle = 0;
	uint8_t style = 0, moves = 0, learnedStyles = 0;
	uint8_t wantedLevel;
	uint8_t equippedSlot;
	int16_t outsideEntry;
	uint8_t entryOn[64];
	uint8_t entryOff[64];
	int16_t weaponType[NUM_WEAPON_SLOTS];
	int16_t weaponAmmo[NUM_WEAPON_SLOTS];
	uint16_t numGlobals;
	ScmGlobalDelta globals[MAX_SAVED_GLOBALS];
};

enum class ReadStatus { MISSING, INVALID, OK };
ReadStatus read(Progress& out, int slot = 0);
bool write(const Progress& progress, int slot = 0);
bool removeSlot(int slot);
bool slotFilled(int slot);
bool slotSummary(int slot, char* buf, int cap);

}
