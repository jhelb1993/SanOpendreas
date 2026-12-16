#pragma once

#include "game/scm_menu.h"

namespace veh {

// One local transaction for the driven vehicle, including ambient cars
// which have no SCM handle. Never consume a mission's 096B snapshot.
struct Workshop {
	static constexpr int Rows=8;
	enum Feedback : uint8_t { Browse, Purchased, Poor, Owned, Loading };
	const scm::ShopItem* items[40]{};
	int car=-1, bay=-1;
	int branch=0, count=0, jobs=0, selected=0, first=0, colour=-1;
	Feedback feedback=Browse;
	struct Finish {
		uint8_t primary,secondary,paint,parts[17],lift[4];
		uint16_t charge;
	} base{};
	bool active() const { return car>=0; }
	const scm::ShopItem* item(int row) const {
		return row>=2+jobs && row<count ? items[row-2-jobs] : nullptr;
	}
	int price(int row) const;
	bool owned(int row) const;
};
const Workshop& workshop();
void closeWorkshop();
}
