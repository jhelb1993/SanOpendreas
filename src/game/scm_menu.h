#pragma once

#include <stdint.h>

namespace scm {

// CMenuSystem subset. A panel is allocated only while its script owns it.
struct ScriptMenu {
	static constexpr int Columns=3, Rows=12, Colours=64;
	struct Cell {
		char key[9];
		uint8_t count;
		int32_t numbers[2];
	};
	struct Column {
		char title[9];
		uint8_t align;
		uint16_t width;
		Cell cells[Rows];
	} columns[Columns];
	char header[9];
	uint16_t x,y,width,handle;
	int8_t selected,accepted;
	uint8_t count,alignment;
	bool interactive,background,grid,fromHost;
	uint64_t disabled,highlight;

	int size() const { return grid ? Colours : Rows; }
	bool valid(int row) const { return unsigned(row)<unsigned(size()); }
	bool enabled(int row) const {
		if (!valid(row) || (disabled & (uint64_t(1)<<row))) return false;
		if (grid) return true;
		for (int i=0; i<count; ++i) if (columns[i].cells[row].key[0]) return true;
		return false;
	}
	void move(int delta) {
		int row=selected;
		for (int i=0; i<size(); ++i) {
			row=(row+size()+delta)%size();
			if (enabled(row)) { selected=row; return; }
		}
	}
	void refresh() {
		if (!enabled(selected)) { selected=-1; move(1); }
	}
};

struct ShopItem {
	enum Kind : uint8_t { Wear, Hair, Tattoo, Upgrade, Meal, Calories, Inventory, Armour };
	uint32_t id, model;
	char label[8];
	uint16_t price;
	int16_t extra;
	Kind kind;
	uint8_t inventory;
	int8_t respect, appeal;
};
struct Shop {
	char name[9];
	uint16_t start, count;
};

} // namespace scm
