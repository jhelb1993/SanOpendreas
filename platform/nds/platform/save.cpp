#include "platform/save_codec.h"

namespace save {
static FILE* openSlot(int slot, const char* mode) {
	char p1[48], p2[48];
	if (slot <= 0) {
		snprintf(p1, sizeof p1, "sd:/sanopendreas_missions.dat");
		snprintf(p2, sizeof p2, "fat:/sanopendreas_missions.dat");
	} else {
		if (slot > MAX_SLOTS) return nullptr;
		snprintf(p1, sizeof p1, "sd:/sanopendreas_slot%d.dat", slot);
		snprintf(p2, sizeof p2, "fat:/sanopendreas_slot%d.dat", slot);
	}
	FILE* file = fopen(p1, mode);
	if (!file) file = fopen(p2, mode);
	return file;
}

ReadStatus read(Progress& out,int slot) {
    return decode(openSlot(slot,"rb"),out);
}

bool write(const Progress& progress,int slot) {
    return encode(openSlot(slot,"wb"),progress);
}

bool removeSlot(int slot) {
	if (slot < 1 || slot > MAX_SLOTS) return false;
	char p1[48], p2[48];
	snprintf(p1, sizeof p1, "sd:/sanopendreas_slot%d.dat", slot);
	snprintf(p2, sizeof p2, "fat:/sanopendreas_slot%d.dat", slot);
	const bool r1 = remove(p1) == 0;
	const bool r2 = remove(p2) == 0;
	return r1 || r2;
}

bool slotFilled(int slot) {
	Progress p{};
	return read(p, slot) == ReadStatus::OK;
}

bool slotSummary(int slot, char* buf, int cap) {
	Progress p{};
	if (read(p, slot) != ReadStatus::OK) return false;
	snprintf(buf, (size_t)cap, "SLOT %d  $%ld  %02u:%02u",
	         slot, (long)p.money, (unsigned)p.clockH, (unsigned)p.clockM);
	return true;
}

}
