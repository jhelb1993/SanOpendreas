#pragma once

#include <stdint.h>
#include <string.h>

namespace roadprops {

// CObjectData::m_fUprootLimit. Only standalone street furniture with its own
// COL is eligible. Never infer destructibility from a substring of a building.
inline int limit(const char* name) {
	static constexpr const char* small[] = {
		"postbox1", "mpostbox1", "noparkingsign1", "phonesign", "ce_hairpinr", "ce_hairpinl",
		"ce_mailbox1", "ce_mailbox2", "bollard", "ws_ref_bollard", "bollardlight", "bussign1",
		"cardboardbox", "cardboardbox2", "cardboardbox4", "woodenbox", "bin1",
		"barrel1", "barrel2", "barrel3", "barrel4", "kb_barrel",
		"roadworkbarrier1", "barrierm", "dyn_roadbarrier_2", "dyn_roadbarrier_6"
	};
	static constexpr const char* poles[] = {
		"vegaslampost", "chinalamp_sf", "mlamppost", "streetlamp1", "streetlamp2",
		"lampost_coast", "lamppost1", "lamppost2", "lamppost3", "gay_lamppost",
		"mtraffic1", "mtraffic2", "mtraffic3", "mtraffic4", "cj_traffic_light3",
		"cj_traffic_light4", "cj_traffic_light5", "gay_traffic_light"
	};
	static constexpr const char* fences[] = {
		"cxreffencesld", "cxreffence", "cxreffencemsh",
		"privatesign1", "privatesign2", "privatesign3", "privatesign4"
	};
	for (auto s : small) if (!strcmp(name,s)) return 100;
	for (auto s : poles) if (!strcmp(name,s)) return 240;
	if (!strcmp(name,"trafficlight1")) return 280;
	for (auto s : fences) if (!strcmp(name,s)) return 1000;
	if (!strncmp(name,"des_ghotfenc",12) && (name[12]=='0' ? name[13]>='1' && name[13]<='9' :
	    name[12]=='1' && name[13]=='0') && !name[14]) return 1500;
	return 0;
}

struct Impact {
	int vx, vy; // horizontal velocity in Q12 metres per simulation step
	float mass;
	int resistance = 0;
	uint16_t contacted = 0; // one damage event per script object per car step

	bool breaks(int limit, int dx, int dy, int length) const {
		if (!limit || !length) return false;
		// Approach speed along the contact normal. A sideswipe or a slow
		// parking manoeuvre should not uproot a pole, even in a heavy truck.
		const int approach = -(vx*dx + vy*dy);
		// Approximate the higher impulse of a broad panel catching the bumper.
		const int threshold=limit>=1000 ? limit/2 : limit;
		return approach >= 246*length && int64_t(approach)*int(mass) >= int64_t(threshold)*4096*length;
	}
};

struct Fallen {
	int32_t pos[3];
	uint32_t start;
	uint16_t model;
	int16_t x, y; // Q12 fall direction
	uint8_t motion; // one-based loose body slot
	int16_t pivot[3]; // from base to model origin, in 1/128 m

	bool matches(uint16_t id, const int32_t* p) const {
		return model==id && !memcmp(pos,p,sizeof pos);
	}
	// Rotate in the vertical plane of travel, keeping the foot fixed.
	void rotate(int& a, int& b, int& z, int cs, int sn) const {
		const int along=(a*x+b*y)>>12;
		const int delta=((cs-4096)*along+sn*z)>>12;
		a+=(delta*x)>>12;
		b+=(delta*y)>>12;
		z=(cs*z-sn*along)>>12;
	}
};

} // namespace roadprops
