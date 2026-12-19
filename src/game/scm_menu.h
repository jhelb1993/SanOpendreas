#pragma once

#include <stdint.h>

namespace scm {

// CMenuSystem subset. A panel is allocated only while its script owns it.
struct ScriptMenu {
	static constexpr int Columns=3, Rows=12, Colours=127, Across=16;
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
	uint64_t disabled,highlight,disabledHigh,highlightHigh;
	bool marked(int i) const {
		return valid(i) && ((i<64 ? highlight : highlightHigh) & (uint64_t(1)<<(i&63)));
	}
	struct Layout {
		int x,y,w,h,rows,weights;
		bool titles;
	};
	Layout layout() const {
		Layout l{x*2/5,y*2/5,width*2/5,0,0,0,false};
		for (int i=0;i<count;++i) {
			const auto& c=columns[i];
			l.titles|=c.title[0]!=0;
			l.weights+=c.width ? c.width : width/count;
			for (int j=l.rows;j<Rows;++j) if (c.cells[j].key[0]) l.rows=j+1;
		}
		const int minimum=grid ? 192 : 48;
		if (l.w<minimum) l.w=minimum;
		l.h=20+(grid ? 128 : (l.rows+l.titles)*12);
		if (l.x+l.w>256) l.x=256-l.w;
		if (l.y+l.h>192) l.y=192-l.h;
		return l;
	}
	int hit(int px,int py) const {
		const auto l=layout();
		px-=l.x;
		py-=l.y+18+(grid ? 0 : l.titles*12);
		if (px<0 || px>=l.w || py<0) return -1;
		const int i=grid ? (py/16)*Across+((px+1)*Across-1)/l.w : py/12;
		return enabled(i) ? i : -1;
	}

	int size() const { return grid ? Colours : Rows; }
	bool valid(int row) const { return unsigned(row)<unsigned(size()); }
	bool enabled(int row) const {
		if (!valid(row) || ((row<64 ? disabled : disabledHigh) & (uint64_t(1)<<(row&63)))) return false;
		if (grid) return true;
		for (int i=0; i<count; ++i) if (columns[i].cells[row].key[0]) return true;
		return false;
	}
	// Shared with SA:MP menus, whose labels are literal strings instead of GXT keys.
	template<class Enabled>
	static int nextRow(int selected,int delta,int span,Enabled enabled) {
		int row=selected;
		for (int i=0; i<span; ++i) {
			row=(row+span+delta)%span;
			if (enabled(row)) return row;
		}
		return selected;
	}
	void move(int delta) {
		const int span=grid && (delta==Across || delta==-Across) ? 128 : size();
		selected=nextRow(selected,delta,span,[this](int row){ return enabled(row); });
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
