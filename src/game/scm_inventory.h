#pragma once

#include <stdint.h>

namespace scm {

// CWeaponInfo model and slot columns from the local data/weapon.dat,
// indexed by the SCM WeaponType enum (not file order).
struct Inventory {
	static constexpr int Slots=13;
	static constexpr int model(int type) {
		constexpr int16_t ids[]={
			-1,331,333,334,335,336,337,338,339,341,321,322,323,324,325,326,
			342,343,344,345,345,345,346,347,348,349,350,351,352,353,355,356,
			372,357,358,359,360,361,362,363,364,365,366,367,368,369,371
		};
		return unsigned(type)<sizeof ids/sizeof *ids ? ids[type] : -1;
	}
	static constexpr int slot(int type) {
		constexpr int8_t slots[]={
			0,0,1,1,1,1,1,1,1,1,10,10,10,10,10,10,
			8,8,8,8,8,8,2,2,2,3,3,3,4,4,5,5,4,6,6,7,7,7,7,8,12,9,9,9,11,11,11
		};
		return unsigned(type)<sizeof slots ? slots[type] : -1;
	}
	static int fromModel(int id) {
		if (id>0) for (int i=1;i<=46;++i) if (model(i)==id) return i;
		return 0;
	}
	static bool supported(int type) {
		return type>0 && type<=46 && (type<19 || type>21) && type!=44 && type!=45;
	}
	static int amount(int old,int value) {
		return value>99999-old ? 99999 : value < -old ? 0 : old+value;
	}

	// Script actors retain their slots while their resident ped is streamed out.
	uint16_t counts[Slots];
	uint8_t types[Slots],selected;
	bool initialized;
	int at(int i) const { return unsigned(i)<Slots ? types[i] : 0; }
	bool has(int type) const { return !type || (type>0 && at(slot(type))==type); }
	int ammo(int type) const { return type>0 && has(type) ? counts[slot(type)] : 0; }
	void setAmmo(int type,int value) {
		if (type>0 && has(type)) counts[slot(type)]=value<0 ? 0 : value>65535 ? 65535 : value;
	}
	void give(int type,int value) {
		if (!supported(type)) return;
		const int i=slot(type), total=amount(ammo(type),value<0 ? 0 : value);
		initialized=true;
		selected=types[i]=type;
		setAmmo(type,type<=15 || type==46 ? 1 : total);
	}
	void remove(int type) {
		if (type==-1) *this={};
		else if (type>0 && has(type)) {
			counts[slot(type)]=types[slot(type)]=0;
			if (selected==type) selected=0;
		}
		initialized=true;
	}
};

} // namespace scm
