#include "game/hud/chud.h"

#include <stdio.h>
#include <string.h>

#include "assets/txdfile.h"
#include "game/cutscene.h"
#include "game/hud/hudfont.h"
#include "game/hud/hudtex.h"
#include "game/hud/radar.h"
#include "game/hud/subfb.h"
#include "game/menu/menu.h"
#include "game/missions.h"
#include "game/vigilante.h"
#include "game/taxi.h"
#include "game/player.h"
#include "game/scm_host.h"
#include "game/sfx.h"
#include "game/streaming.h"
#include "platform/input.h"
#include "platform/timing.h"

// Port of the CHud pieces that fit the DS bottom screen (gta-reversed
// Hud.cpp). PC positions are in virtual 640x480 coords; ours are hand-tuned
// for 256x192 but keep the original ordering and scales (font scales are the
// original values x ~0.65).
namespace chud {

// HudColours.cpp subset (index = eHudColours)
static const u16 COL_GREEN       = 0; // filled in init (54,104,44)
static u16 c_green, c_red, c_lightBlue, c_lightGray, c_darkGray, c_gold, c_cream, c_black;
static u16 c_bg;                        // backdrop, matches glClearColor

// layout constants (fb pixels) — user spec: top-left weapon icon + ammo,
// bottom-left radar disc, top-right stats (clock, money, bars, stars),
// bottom-right zone/vehicle names only.
static const int RCOL = 248;            // right-aligned column edge
static const int CLOCK_Y = 4;
static const int MONEY_Y = 32;
// the stat column: clock/money right-align on RCOL; the bar stack's left
// edge tracks the money text's left edge (measured per frame — the block
// width moves with the digit count)
static const float MONEY_SW = 0.72f, MONEY_SH = 1.35f;
static const int BAR_H = 6;
static const int HEALTH_Y = 66, BAR_PITCH = 10;
static const int N_STARS = 6;
// star glyph "]" draws a 32*sw px quad; at sw=0.5 that's 16px, slots 19px
// apart -> real gaps between stars instead of the overlap we had at 22/16
static const int STAR_W = 19;
static const float STAR_SW = 0.5f, STAR_SH = 1.0f;
static const int ICON_X = 8, ICON_Y = 8, ICON_S = 46;       // weapon icon box
static const int AMMO_Y = 56;
static const int VEHICLE_Y = 158, ZONE_Y = 170;

// DrawWanted state (0xBAA414 block in the original): level display + flash
enum NameState { NAME_DONT_SHOW, NAME_FADE_IN, NAME_SHOW, NAME_FADE_OUT, NAME_SWITCH };
static int s_zoneState, s_vehicleState;
static int s_zoneTimer, s_zoneFade;
static int s_vehicleTimer, s_vehicleFade;
static const GxtChar* s_zoneShow;     // name currently printed
static const GxtChar* s_zoneLast;     // last requested name
static const GxtChar* s_vehShow;
static const GxtChar* s_vehLast;

static int s_wantedShown;             // stars currently lit
static int s_wantedFlash;             // frames since level change (flashes new star)

static subfb::Sprite s_fist, s_weapon;
static constexpr int ICON_PIXELS = 32 * 32; // default.ide texture limit in resources.toml
static u16* s_iconPixels;
static const char* s_weaponTxd;       // txd name of the loaded weapon sprite
static bool s_ok;

// ---- helpers ---------------------------------------------------------------

static u16 rgb(int r, int g, int b) { return subfb::rgb(r, g, b); }
static int frameMs() { return (int)(timing::vblanks() * 1000 / 60); }

// CSprite2d::DrawBarChart port (fill + half-bright tail + 1px black border)
static void barChart(int x, int y, int w, int h, float pct, u16 color) {
	if (pct < 0) pct = 0;
	if (pct > 100) pct = 100;
	const int cur = w * (int)pct / 100;
	const u16 dim = (u16)((((color >> 0) & 31) / 2) | (((((color >> 5) & 31) / 2) << 5)) |
	                      (((((color >> 10) & 31) / 2) << 10)) | BIT(15));
	subfb::rect(x, y, cur, h, color);
	subfb::rect(x + cur, y, w - cur, h, dim);
	subfb::hline(x, y, w, c_black);
	subfb::hline(x, y + h - 1, w, c_black);
	subfb::rect(x, y, 1, h, c_black);
	subfb::rect(x + w - 1, y, 1, h, c_black);
}

// NAME_* fade machine used by both zone and vehicle names; dt = ms this frame
static int nameFsm(int& state, int& timer, int& fade, const GxtChar* req,
                   const GxtChar*& last, const GxtChar*& show, int& otherState, int dt) {
	if (!req) {
		state = NAME_DONT_SHOW;
		timer = fade = 0;
		last = nullptr;
		return -1;
	}
	if (req != last) {
		switch (state) {
		case NAME_DONT_SHOW:
			state = NAME_FADE_IN;
			timer = fade = 0;
			show = req;
			if (otherState == NAME_SHOW || otherState == NAME_FADE_IN) otherState = NAME_FADE_OUT;
			break;
		default:
			state = NAME_SWITCH;
			timer = 0;
			break;
		}
		last = req;
	}
	if (state == NAME_DONT_SHOW) return -1;
	int alpha;
	switch (state) {
	case NAME_SHOW:
		if (timer > 3000) { state = NAME_FADE_OUT; fade = 1000; }
		alpha = 255;
		break;
	case NAME_FADE_IN:
		fade += dt;
		if (fade > 1000) { fade = 1000; state = NAME_SHOW; }
		alpha = fade * 255 / 1000;
		break;
	case NAME_FADE_OUT:
		fade -= dt;
		if (fade < 0) { state = NAME_DONT_SHOW; fade = 0; }
		alpha = fade * 255 / 1000;
		break;
	case NAME_SWITCH:
		fade -= dt;
		if (fade < 0) { timer = 0; state = NAME_FADE_IN; fade = 0; show = req; }
		alpha = fade * 255 / 1000;
		break;
	default:
		alpha = 0;
	}
	timer += dt;
	return alpha;
}

// ---- elements (DrawClock/DrawMoney/DrawAmmo/DrawWanted/RenderXxxBar ports) --

static void drawClock() {
	char s[8];
	snprintf(s, sizeof s, "%02u:%02u", player::g_clockH, player::g_clockM);
	hudfont::print(hudfont::STYLE_PRICEDOWN, RCOL, CLOCK_Y, (const GxtChar*)s,
	               0.72f, 1.35f, c_lightGray, hudfont::RIGHT, 2, c_black);
}

static int s_barsX = RCOL - 108;   // left edge for the bar stack, set by drawMoney

static void drawMoney() {
	char s[16];
	const int m = player::g.money;
	const u16 c = m < 0 ? c_red : c_green;
	if (m < 0) snprintf(s, sizeof s, "-$%07d", -m);
	else snprintf(s, sizeof s, "$%08d", m);
	hudfont::print(hudfont::STYLE_PRICEDOWN, RCOL, MONEY_Y, (const GxtChar*)s,
	               MONEY_SW, MONEY_SH, c, hudfont::RIGHT, 2, c_black);
	s_barsX = RCOL - (int)hudfont::rwidth(hudfont::STYLE_PRICEDOWN,
	                                    (const GxtChar*)s, MONEY_SW);
}

// DrawWanted's level/flash bookkeeping, once per frame; returns the visual
// state (0 = no stars, 1 = steady, 2/3 = flash phases) for dirty checks.
static int updateWanted() {
	const int suspended = player::suspendedStars();
	if (suspended) {
		s_wantedShown = 0;
		s_wantedFlash = (s_wantedFlash + 1) % 12;
		return 4 + suspended * 2 + s_wantedFlash / 6;
	}
	const int lvl = player::g.wantedLevel;
	if (lvl == 0) { s_wantedShown = 0; return 0; } // PC: no stars at all at 0
	if (lvl != s_wantedShown) {
		if (lvl > s_wantedShown) s_wantedFlash = 0;
		s_wantedShown = lvl;
	}
	s_wantedFlash++;
	return s_wantedFlash < 60 ? 2 + (s_wantedFlash / 6) % 2 : 1;
}

static void drawWanted(int y) {
	const int suspended = player::suspendedStars();
	const int lvl = suspended ? suspended : player::g.wantedLevel;
	if (lvl == 0) return;
	// 6 stars under the bars, evenly spaced STAR_W apart with the last
	// quad's right edge pinned to RCOL; the newest star flashes ~5x like
	// the original DrawWanted. y tracks the bottom of the bar block, so
	// the row slides up when armour/breath aren't being drawn
	const int starQW = (int)(32 * STAR_SW);
	for (int i = 0; i < N_STARS; i++) {
		const int x = RCOL - starQW - (N_STARS - 1 - i) * STAR_W;
		u16 c = c_black;
		if (i < lvl) {
			c = c_gold;
			if ((suspended || i == lvl - 1) && s_wantedFlash < 60 && (s_wantedFlash / 6) % 2) c = c_darkGray;
		} else {
			c = c_darkGray;
		}
		hudfont::print(hudfont::STYLE_MENU, x, y, (const GxtChar*)"]",
		               STAR_SW, STAR_SH, c, hudfont::LEFT, 1, c_black);
	}
}

// Keep the shared icon buffer across switches, including time spent unarmed.
static const subfb::Sprite& updateWeaponSprite() {
	const player::Weapon& w = player::g.weapon;
	static int s_retry;
	if (w.txd != s_weaponTxd) {
		if (s_weapon.col != s_iconPixels) hudtex::freeSprite(s_weapon);
		s_weapon = {};
		s_weaponTxd = w.txd;
		s_retry = 0;
	}
	if (w.txd && w.icon && !s_weapon.col && s_retry-- <= 0) {
		s_retry = 30;
		ds::PackEntry e;
		if (streaming::g_models.find(w.txd, e)) {
			mem::Scratch scratch;
			void* blob = scratch.alloc(e.size);
			if (blob && streaming::g_models.read(e.offset, blob, e.size)) {
				const auto* h = hudtex::find(blob, w.icon);
				if (h && s_iconPixels && h->width <= 32 && h->height <= 32) {
					u8* alpha = (u8*)(s_iconPixels + ICON_PIXELS);
					if (hudtex::decodeInto(h, s_iconPixels, alpha))
						s_weapon = { (u8)h->width, (u8)h->height, s_iconPixels, alpha };
				} else {
					hudtex::decodeSprite(h, s_weapon);
				}
			}
		}
	}
	return w.icon ? s_weapon : s_fist;
}

static int fistStyle() {
	const int style = scm_host::rules().playerCombat.style;
	return style >= 5 && style <= 7 ? style : 4;
}

static void drawWeapon(const subfb::Sprite& s, bool stance) {
	const player::Weapon& w = player::g.weapon;
	if (s.col) subfb::blitScaled(s, ICON_X, ICON_Y, ICON_S, ICON_S);

	// ammo: "reserve-clip" (DrawAmmo: totalAmmo-clip - clip), gothic under the icon
	if (stance) {
		static const char* const styles[] = {"Street", "Boxing", "Kung Fu", "Kickboxing"};
		hudfont::print(hudfont::STYLE_GOTHIC, ICON_X, AMMO_Y, (const GxtChar*)styles[fistStyle()-4],
		               0.36f, 0.7f, c_lightBlue);
	} else if (w.txd && w.total >= 0) {
		char s2[24];
		snprintf(s2, sizeof s2, "%d-%d", w.total - w.clip, w.clip);
		hudfont::print(hudfont::STYLE_GOTHIC, ICON_X + ICON_S / 2, AMMO_Y, (const GxtChar*)s2,
		               0.4f, 0.8f, c_lightBlue, hudfont::CENTER, 1, c_black);
	}
}

// Stack the bars from HEALTH_Y skipping hidden slots, return where the
// wanted-stars row hangs (block bottom + a small gap). PC layout scaled to
// the money column: health is the wide bar — its width is proportional to
// maxHealth (109 units at max=100, so it reaches further left as max health
// grows); armour/breath are the small fixed 62-unit bars. All right-anchored.
using Flash=scm::HudVisibility;
static int drawBars(int hidden) {
	const player::State& p = player::g;
	const int W = RCOL - s_barsX;
	const int wSmall = W * 62 / 109;
	int y = HEALTH_Y;
	// Keep upgraded health inside the region cleared by drawStats.
	const int width = W * (int)(p.maxHealth > 1000.f ? 1000.f : p.maxHealth) / 100;
	const int wh = width < RCOL - 100 ? width : RCOL - 100;
	if (hidden!=Flash::Health) barChart(RCOL - wh, y, wh, BAR_H, p.health * 100.0f / p.maxHealth, c_red);
	y += BAR_PITCH;
	if (p.armour > 1.0f) {
		if (hidden!=Flash::Armour) barChart(RCOL - wSmall, y, wSmall, BAR_H, p.armour * 100.0f / p.maxArmour, c_lightGray);
		y += BAR_PITCH;
	}
	if (p.breath < p.maxBreath) {
		if (hidden!=Flash::Breath) barChart(RCOL - wSmall, y, wSmall, BAR_H, p.breath * 100.0f / p.maxBreath, c_lightBlue);
		y += BAR_PITCH;
	}
	return y + 4;
}

// Keep both NAME_* state machines ticking even when the framebuffer is reused.
static int s_zoneAlpha, s_vehAlpha;
static void updateNames() {
	static int s_lastMs;
	const int now = frameMs();
	const int dt = now - s_lastMs;
	s_lastMs = now;
	const auto& hud=scm_host::vm().visibility();
	const auto* zone=hud.areaMs ? TheText.get(hud.areaKey) : player::g.zoneName;
	s_zoneAlpha = nameFsm(s_zoneState, s_zoneTimer, s_zoneFade, zone,
	                      s_zoneLast, s_zoneShow, s_vehicleState, dt);
	s_vehAlpha = nameFsm(s_vehicleState, s_vehicleTimer, s_vehicleFade,
	                     scm_host::vm().visibility().cars ? player::g.vehicleName : nullptr,
	                     s_vehLast, s_vehShow, s_zoneState, dt);
}

// GXT strings are stable for the lifetime of the HUD. Cache the same left
// anchor as print(RIGHT), including the two-pixel outline in overlap tests.
struct Label {
	const GxtChar* text;
	int x, alpha;

	bool update(const GxtChar* value, int opacity, hudfont::Style style, float scale) {
		if (opacity <= 0) value = nullptr;
		if (!value) opacity = 0;
		if (text == value && alpha == opacity) return false;
		if (text != value && value) x = RCOL - (int)hudfont::rwidth(style, value, scale);
		text = value;
		alpha = opacity;
		return true;
	}
};
static Label s_zoneLabel, s_vehicleLabel;
static constexpr float ZONE_SW = 0.55f, VEHICLE_SW = 0.5f;

static void drawNames() {
	if (s_zoneLabel.text)
		hudfont::print(hudfont::STYLE_GOTHIC, s_zoneLabel.x, ZONE_Y, s_zoneLabel.text,
		               ZONE_SW, 0.9f, c_lightBlue, hudfont::LEFT, 2, c_black, (u8)s_zoneLabel.alpha);
	if (s_vehicleLabel.text)
		hudfont::print(hudfont::STYLE_MENU, s_vehicleLabel.x, VEHICLE_Y, s_vehicleLabel.text,
		               VEHICLE_SW, 0.75f, c_green, hudfont::LEFT, 2, c_black, (u8)s_vehicleLabel.alpha);
}

// ---- lifecycle ---------------------------------------------------------------

// Driven by the loading screen, one piece per call: fonts (2 atlas decodes),
// then radar + sprites. hud::draw only shows the game HUD once it is done,
// so none of this work can land in the middle of a frame anymore.
static int s_initStep;

bool initStep() {
	if (s_ok) return true;
	if (s_initStep == 0) {
		if (!hudfont::initStep()) return false;
		s_initStep = 1;
		return false;
	}
	c_bg = RGB15(10, 14, 22) | BIT(15);
	c_red = rgb(180, 25, 29);
	c_green = rgb(54, 104, 44);
	c_lightBlue = rgb(172, 203, 241);
	c_lightGray = rgb(225, 225, 225);
	c_darkGray = rgb(150, 150, 150);
	c_gold = rgb(144, 98, 16);
	c_cream = rgb(226, 192, 99);
	c_black = rgb(0, 0, 0);
	radar::init();
	// Reserve the active sprite before world streaming fragments the heap.
	s_iconPixels = (u16*)mem::alloc(ICON_PIXELS * 3, mem::TAG_HUD);
	TxdFile hud;
	if (hud.open("game:/models/hud.txd")) {
		mem::Scratch scratch;
		hudtex::decodeSprite(hud.load("fist", scratch), s_fist);
	}
	s_ok = true;
	return true;
}

bool ready() { return s_ok; }

// ---- dirty-region drawing ----------------------------------------------------
// The backbuffer persists between frames (it is only ever DMA'd out), so only
// what changed is repainted: the radar box every frame (it moves), the other
// blocks when a hash of what they show changes. Text was ~80% of the old
// full-redraw cost and changes about once per game minute.
struct Region { int x, y, w, h; u32 sig; bool valid; };
static const int RADAR_BOX_X1 = 120;                              // radar box: x < 120, y >= 76
static Region s_radarBox = { 0, 76, RADAR_BOX_X1, subfb::H - 76, 0, false };
// Pricedown clock ink ends at row 28. The money outline starts at 30.
static constexpr int MONEY_TOP = MONEY_Y - 2;
static Region s_clockBox = { 124, 0, subfb::W - 124, MONEY_TOP, 0, false };
static Region s_moneyBox = { 100, MONEY_TOP, subfb::W - 100, HEALTH_Y - MONEY_TOP, 0, false };
static Region s_statsBox = { 124, HEALTH_Y, subfb::W - 124, 128 - HEALTH_Y, 0, false };
static Region s_weaponBox = { 0, 0, 100, 76, 0, false };
static Region s_missionBox = { 120, 119, 136, 29, 0, false };
static Region s_namesBox = { RADAR_BOX_X1, 148, subfb::W - RADAR_BOX_X1, subfb::H - 148, 0, false };
static bool namesOverlapRadar() {
	return (s_zoneLabel.text && s_zoneLabel.x - 2 < RADAR_BOX_X1) ||
	       (s_vehicleLabel.text && s_vehicleLabel.x - 2 < RADAR_BOX_X1);
}

struct Repaint { bool radar, names; };
static Repaint planRepaint(u32 rsig, bool showZones = true) {
	const bool oldOverlap = namesOverlapRadar();
	const bool zoneChanged = s_zoneLabel.update(showZones ? s_zoneShow : nullptr, s_zoneAlpha, hudfont::STYLE_GOTHIC, ZONE_SW);
	const bool vehicleChanged = s_vehicleLabel.update(s_vehShow, s_vehAlpha, hudfont::STYLE_MENU, VEHICLE_SW);
	const bool changed = !s_namesBox.valid || zoneChanged || vehicleChanged;
	const bool overlap = namesOverlapRadar();
	// Restore the old background on fade or removal. Reapply overlapping
	// labels whenever the moving map erases them, even at constant alpha.
	const bool radar = !s_radarBox.valid || s_radarBox.sig != rsig || (changed && (oldOverlap || overlap));
	s_radarBox.sig = rsig;
	s_radarBox.valid = s_namesBox.valid = true;
	return {radar, changed || (radar && overlap)};
}

static BannerKind s_bannerKind;
static char s_bannerTitle[40];
static char s_bannerSub[40];
static int s_bannerCash, s_bannerRespect;
static uint32_t s_bannerUntil;
static bool s_bannerWasShown, s_scriptReward;

void showBanner(BannerKind kind, const char* title, const char* sub, int cash, int respect, uint32_t frames) {
	s_scriptReward = false;
	s_bannerKind = kind;
	snprintf(s_bannerTitle, sizeof s_bannerTitle, "%s", title ? title : "");
	snprintf(s_bannerSub, sizeof s_bannerSub, "%s", sub ? sub : "");
	s_bannerCash = cash;
	s_bannerRespect = respect;
	s_bannerUntil = timing::vblanks() + (frames ? frames : 180);
	invalidate();
}

void showScriptReward(int cash, uint32_t frames) {
	showBanner(BANNER_MISSION_PASSED, "MISSION PASSED!", nullptr, cash, 1, frames);
	s_scriptReward = true;
}

void clearScriptReward() {
	if (s_scriptReward) clearBanner();
}

void clearBanner() {
	s_scriptReward = false;
	if (s_bannerKind != BANNER_NONE) {
		s_bannerKind = BANNER_NONE;
		invalidate();
	}
}

bool bannerActive() {
	return s_bannerKind != BANNER_NONE && (int32_t)(s_bannerUntil - timing::vblanks()) > 0;
}

static u32 mix(u32 h, u32 v) { return (h ^ v) * 0x01000193u; }

// Clears the region when its content signature changed; true = repaint it.
static bool dirty(Region& r, u32 sig) {
	if (r.valid && r.sig == sig) return false;
	r.sig = sig;
	r.valid = true;
	subfb::rect(r.x, r.y, r.w, r.h, c_bg);
	return true;
}

void invalidate() {
	s_clockBox.valid = s_moneyBox.valid = false;
	s_radarBox.valid = s_statsBox.valid = s_weaponBox.valid = s_missionBox.valid = s_namesBox.valid = false;
	s_zoneLabel = s_vehicleLabel = {};
	if (s_ok) subfb::clear(c_bg);
}

#ifdef GTASADS_ASMTEST
u32 statsUs, missionUs;
#endif

static void drawStats(int hidden) {
	// stats column: clock, money, bars, wanted stars
	const player::State& p = player::g;
	const int flash = updateWanted();
	const bool clockDirty = dirty(s_clockBox, player::g_clockH * 60 + player::g_clockM);
	const bool moneyDirty = dirty(s_moneyBox, (u32)p.money);
	u32 sig = 0x811C9DC5u;
	sig = mix(sig, (u32)(p.health * 16.0f)); sig = mix(sig, (u32)p.maxHealth);
	sig = mix(sig, (u32)(p.armour * 16.0f)); sig = mix(sig, (u32)p.maxArmour);
	sig = mix(sig, (u32)(p.breath * 16.0f)); sig = mix(sig, (u32)p.maxBreath);
	sig = mix(sig, (u32)p.wantedLevel); sig = mix(sig, (u32)flash);
	// The width of the money string sets the bar width. Only the lower
	// region can erase mission text when all bars and stars are visible.
	if (moneyDirty) s_statsBox.valid = false;
	const bool statsDirty = dirty(s_statsBox, sig);
	if (statsDirty) {
		// A wide balance can push health left of the stats column. Only
		// clear the extension above the radar and to the right of ammo.
		subfb::rect(s_moneyBox.x, HEALTH_Y, s_statsBox.x - s_moneyBox.x, BAR_H, c_bg);
		s_missionBox.valid = false;
	}
	if (clockDirty || moneyDirty || statsDirty) {
#ifdef GTASADS_ASMTEST
		const u32 start = timing::ticks();
#endif
		if (clockDirty && hidden!=Flash::Clock) drawClock();
		if (moneyDirty && hidden!=Flash::Score) drawMoney();
		if (statsDirty) {
			const int y=drawBars(hidden);
			if (hidden!=Flash::Wanted) drawWanted(y);
		}
#ifdef GTASADS_ASMTEST
		statsUs = timing::usSince(start);
#endif
	}
}

// CHud::DrawOnscreenTimer and CMessages. Keep the stock HUD cache intact
// while an overlay is present. Repaint the covered regions when it shrinks.
static const char* labelText(const char* key) {
	if (!*key) return "";
	const char* s = (const char*)TheText.get(key);
	return s && strcmp(s, "MISSING") ? s : key;
}

static void formatMessage(const scm::HudMessage& message, char* out, unsigned size) {
	const char* insert=*message.replacement ? labelText(message.replacement) : nullptr;
	message.format(labelText(message.key),insert,out,size);
	// The stock vending prompts use the vehicle entry binding (pad button 15).
	static constexpr char enter[] = "~k~~VEHICLE_ENTER_EXIT~";
	for (char* p=out; (p=strstr(p,enter)); p+=3) {
		char* tail=p+sizeof enter-1;
		memmove(p+3,tail,strlen(tail)+1);
		memcpy(p,"[Y]",3);
	}
	for (char* c = out; *c; ++c) if (*c == '\n') *c = ' ';
}

static void hudLine(int x, int y, int width, const char* text, u16 colour, hudfont::Align align = hudfont::LEFT, int opacity=255) {
	const auto* glyphs = (const GxtChar*)text;
	float scale = .5f;
	const float w = hudfont::rwidth(hudfont::STYLE_GOTHIC, glyphs, scale);
	if (w > width) scale *= width / w;
	hudfont::print(hudfont::STYLE_GOTHIC, x, y, glyphs, scale, .64f, colour, align, 1, c_black, opacity);
}

static void drawDialogue(const scm::Conversation& chat,int opacity) {
	const bool question = chat.choosing();
	const char* answer = chat.choice ? "FEM_NO" : "FEM_YES";
	const char* src = labelText(chat.stage == scm::Conversation::Reply ? answer : chat.key());
	char line[160];
	unsigned n = 0;
	while (*src && n < sizeof line - 1) {
		if (*src == '~' && src[1] && src[2] == '~') {
			if (src[1] == 'n' || src[1] == 'N') line[n++] = ' ';
			src += 3;
		} else line[n++] = *src++;
	}
	line[n] = 0;
	subfb::rect(8, 72, 240, 69, c_black);
	int split = n;
	if (n > 35) {
		split = n / 2;
		while (split < (int)n && line[split] != ' ') ++split;
	}
	const int y = (question ? 85 : 99) - (split < (int)n ? 8 : 0);
	line[split] = 0;
	hudLine(128, y, 228, line, c_lightGray, hudfont::CENTER,opacity);
	if (split < (int)n) hudLine(128, y+16, 228, line+split+1, c_lightGray, hudfont::CENTER,opacity);
	if (!question) return;
	subfb::rect(10, 111, 115, 28, c_green);
	subfb::rect(131, 111, 115, 28, c_red);
	hudLine(67, 118, 109, labelText("FEM_YES"), c_lightGray, hudfont::CENTER);
	hudLine(188, 118, 109, labelText("FEM_NO"), c_lightGray, hudfont::CENTER);
}

static int overlayMask(const scm::MissionHud& h) {
	const bool big = h.big.active() && !s_scriptReward &&
	                 (!h.titleBeforeFade || scm_host::vm().fade().alpha < 31);
	int rows = h.timer.ref ? 1 : 0;
	for (const auto& c : h.counters) rows += c.ref != nullptr;
	if ((big || bannerActive()) && !h.force) rows = 0;
	bool longHelp=false;
	if (h.help.active()) {
		char text[128];
		formatMessage(h.help,text,sizeof text);
		longHelp=h.helpWidth>0 || strlen(text)>34;
	}
	return rows | (big ? 8 : 0) | (h.help.active() ? (longHelp ? 16|64 : 16) : h.statMs ? 32 : 0);
}

static void drawMissionHud(const scm::MissionHud& h, int mask) {
	char text[128];
	if (mask & 16) {
		formatMessage(h.help, text, sizeof text);
		const bool extended = mask & 64;
		const int x = extended ? 2 : 55, last = extended ? 56 : 17;
		const int width = h.helpWidth <= 0 ? 105 : h.helpWidth < 100 ? 40 :
		                  h.helpWidth > 630 ? 252 : h.helpWidth*2/5;
		const int chars = (width-8)*17/97;
		subfb::rect(x, 2, width, last+12, c_black);
		char* p = text;
		for (int y = 4; *p && y <= last; y += 13) {
			int n = (int)strlen(p);
			if (n > chars && y < last) {
				n = chars;
				while (n && p[n] != ' ') --n;
				if (!n) n = chars;
			}
			const char saved = p[n];
			p[n] = 0;
			hudLine(x + 4, y, width-8, p, c_lightGray);
			p[n] = saved;
			p += n;
			while (*p == ' ') ++p;
		}
	} else if (mask & 32) {
		// GXT uses STAT000 ... STAT255 in the selected language.
		static int lastId = -1;
		static float lastChange;
		static char key[20], value[24];
		if (lastId != h.statId || lastChange != h.change) {
			lastId = h.statId;
			lastChange = h.change;
			snprintf(key, sizeof key, "STAT%03d", h.statId);
			snprintf(value, sizeof value, "%+.1f", (double)h.change);
			char* dot = strchr(value, '.');
			if (dot && !strcmp(dot, ".0")) *dot = 0;
		}
		subfb::rect(55, 2, 105, 27, c_black);
		hudLine(107, 3, 97, labelText(key), c_lightGray, hudfont::CENTER);
		hudLine(107, 15, 97, value, h.change > 0 ? c_lightBlue : c_red, hudfont::CENTER);
	}
	if (mask & 8) {
		formatMessage(h.big, text, sizeof text);
		subfb::rect(10, 85, 236, 21, c_black);
		const int opacity = h.titleBeforeFade ? 31-scm_host::vm().fade().alpha : 31;
		hudLine(128, 89, 228, text, opacity==31 ? c_gold : rgb(144*opacity/31,98*opacity/31,16*opacity/31), hudfont::CENTER);
	}
	const int rows = mask & 7;
	if (!rows) return;
	int y = 191 - rows * 13;
	subfb::rect(120, y-1, 136, rows*13 + 2, c_black);
	auto row = [&](const scm::HudValue& v, bool clock) {
		if (!v.ref) return;
		const int value = v.value();
		if ((v.flashMs / 125) % 2 == 0) {
			const char* label = labelText(v.key);
			if (clock && (!*label || strstr(label, "~1~"))) label = "Time";
			hudLine(123, y, 72, label, c_lightGray);
			if (!clock && (h.timerBars || v.alternate)) barChart(199, y+3, 53, 7, value, c_green);
			else {
				if (clock) {
					const int sec = value > 0 ? value / 1000 : 0;
					snprintf(text, sizeof text, "%02d:%02d", sec/60, sec%60);
				} else snprintf(text, sizeof text, "%d", value);
				hudLine(252, y, 54, text, clock && !v.alternate && value < 10000 ? c_red : c_lightBlue, hudfont::RIGHT);
			}
		}
		y += 13;
	};
	row(h.timer, true);
	for (const auto& c : h.counters) row(c, false);
}

void draw(bool showRadar, bool showZones) {
	const auto& visibility=scm_host::vm().visibility();
	const int hidden=visibility.hidden();
	const int opacity=visibility.subtitlesBeforeFade ? 255*(31-scm_host::vm().fade().alpha)/31 : 255;
#ifdef GTASADS_ASMTEST
	statsUs = missionUs = 0;
#endif
	if (cutscene::active()) {
		subfb::clear(c_black);
		const char* text = cutscene::caption();
		if (text) {
			char lines[4][112];
			int rows = 0;
			while (rows < 4 && *text) {
				char* line = lines[rows];
				int n = 0, space = 0;
				while (text[n] && n < (int)sizeof lines[rows] - 1) {
					line[n] = text[n];
					line[++n] = '\0';
					if (line[n - 1] == ' ') space = n;
					if (hudfont::width(hudfont::STYLE_GOTHIC, (const GxtChar*)line, 0.5f) > 226.0f) {
						n = space ? space : n - 1;
						break;
					}
				}
				line[n] = '\0';
				while (n && line[n - 1] == ' ') line[--n] = '\0';
				text += n;
				while (*text == ' ') text++;
				rows++;
			}
			for (int row = 0; row < rows; row++)
				hudfont::print(hudfont::STYLE_GOTHIC, 128, 153 - (rows - 1 - row) * 19,
				               (const GxtChar*)lines[row], 0.5f, 0.85f, c_lightGray, hudfont::CENTER, 1, c_black, opacity);
		}
		hudfont::print(hudfont::STYLE_GOTHIC, 128, 178, (const GxtChar*)"A / B / START: SKIP",
		               0.46f, 0.66f, c_gold, hudfont::CENTER, 1, c_black);
		return;
	}
	const auto& touch = input::get();
	const bool vital = scm_host::rules().vitalStats && touch.touching && hidden != Flash::Clock &&
	                   touch.touchX >= s_clockBox.x && touch.touchY < MONEY_TOP && !bannerActive();
	static bool hadVital;
	if (hadVital && !vital) invalidate();
	hadVital = vital;
	const auto& mission = scm_host::vm().missionHud();
	const auto& chat = scm_host::vm().conversation();
	const bool showChat = chat.visible() && (chat.choosing() || (chat.captions && scm_host::host().subtitlesOn()));
	static bool hadChat;
	if (hadChat != showChat) invalidate();
	hadChat = showChat;
	static int lastHelpWidth;
	const int helpWidth = mission.help.active() ? mission.helpWidth : 0;
	if (lastHelpWidth != helpWidth) invalidate();
	lastHelpWidth = helpWidth;
	static int lastMask;
	const int mask = overlayMask(mission);
	if (lastMask && mask != lastMask) invalidate();
	lastMask = mask;
	// Repaint only the cached region whose flash phase changed.
	static int previous=Flash::None;
	if (previous!=hidden) {
		auto refresh=[](int item) {
			if (item==Flash::Clock) s_clockBox.valid=false;
			else if (item==Flash::Score) s_moneyBox.valid=false;
			else if (item==Flash::Weapon) s_weaponBox.valid=false;
			else if (item==Flash::Blip) s_radarBox.valid=false;
			else if (item==Flash::Health || item==Flash::Armour || item==Flash::Wanted || item==Flash::Breath)
				s_statsBox.valid=false;
		};
		refresh(previous); refresh(hidden);
		previous=hidden;
	}
	if (hidden==Flash::Radar) showRadar=false;
	static bool hadRadar = true;
	if (showRadar != hadRadar) {
		invalidate();
		hadRadar = showRadar;
	}
	if (showRadar) radar::update();
	updateNames();
	if (hidden==Flash::Car) s_vehAlpha=0;
	if (hidden==Flash::Zone) s_zoneAlpha=0;
	const u32 fps = timing::fps();
	const Repaint repaint = planRepaint(showRadar ? mix(radar::signature(), fps) : 0, showZones);
	if (repaint.radar) {
		subfb::rect(s_radarBox.x, s_radarBox.y, s_radarBox.w, s_radarBox.h, c_bg);
		if (showRadar) radar::draw(hidden!=Flash::Blip);
	}

	drawStats(hidden);
	const player::State& p = player::g;

	// weapon icon + ammo (tapping the icon box cycles owned weapons immediately)
	const input::State& in = input::get();
	if (scm_host::controlOn() && in.tapped && !p.inVehicle &&
	    in.touchX >= ICON_X - 4 && in.touchX <= ICON_X + ICON_S + 4 &&
	    in.touchY >= ICON_Y - 4 && in.touchY <= ICON_Y + ICON_S + 16) {
		if ((in.held & input::AIM) && p.weaponType == player::WEAPON_UNARMED)
			scm_host::vm().cycleFightingStyle();
		else player::cycleWeapon(1);
		sfx::highlight();
	}
	const subfb::Sprite& icon = updateWeaponSprite();
	u32 sig = mix(mix(mix(0x811C9DC5u, (u32)(uintptr_t)icon.col), (u32)p.weapon.total), (u32)p.weapon.clip);
	sig = mix(sig, (u32)(uintptr_t)p.weapon.txd);
	const bool stance = !p.inVehicle && p.weaponType == player::WEAPON_UNARMED && (in.held & input::AIM);
	sig = mix(sig, stance ? fistStyle() : 0);
	if (dirty(s_weaponBox, sig) && hidden!=Flash::Weapon) drawWeapon(icon, stance);

	if (repaint.names) {
		subfb::rect(s_namesBox.x, s_namesBox.y, s_namesBox.w, s_namesBox.h, c_bg);
		drawNames();
	}

	char subtitle[128];
	const char* scmLine = scm_host::activeText();
	if (mission.small.active()) {
		formatMessage(mission.small, subtitle, sizeof subtitle);
		scmLine = subtitle;
	}
	const bool cab = taxi::instruction() != nullptr;
	const char* side = scmLine ? nullptr : cab ? taxi::instruction() : vigilante::instruction();
	const char* sideTitle = side ? (cab ? taxi::title() : vigilante::title()) : nullptr;
	if (side && !showChat && !bannerActive() && scm_host::controlOn() && in.tapped &&
	    in.touchX >= s_missionBox.x && in.touchY >= s_missionBox.y &&
	    in.touchY < s_missionBox.y + s_missionBox.h) {
		if (cab) taxi::tap(); else vigilante::tap();
	}
	// Draw only after handling taps. A stunt readout is never an odd-job button.
	const auto& stunt=scm_host::vm().stunts;
	char result[36];
	if (!scmLine && !side && !missions::active() && stunt.shown!=scm::StuntStats::None) {
		const auto& a=stunt.last[stunt.shown];
		const int dm=int(a.distance*10);
		snprintf(result,sizeof result,"%ld.%ld s  %d.%d m",long(a.ms/1000),long(a.ms/100%10),dm/10,dm%10);
		sideTitle=stunt.shown==scm::StuntStats::Wheelie ? "WHEELIE" : "STOPPIE";
		side=result;
	}
	// Borrow the instruction box only while checking stats or giving orders.
	char gang[32];
	auto& groups = scm_host::vm().groups();
	if (!scmLine && !side && !showChat && !bannerActive() && !p.inVehicle &&
	    (vital || (in.held & input::AIM)) && scm_host::controlOn() && !scm_host::vm().activePanel()) {
		const int members = groups.entries[0].size();
		const int cap = groups.recruitLimit(scm_host::host().totalRespect());
		const bool manual = groups.order == scm::Groups::Manual;
		if (in.tapped && in.touchX >= s_missionBox.x && in.touchY >= s_missionBox.y &&
		    in.touchY < s_missionBox.y+s_missionBox.h && groups.toggleWait()) sfx::select_();
		snprintf(gang,sizeof gang,"GANG %d/%d%s",members,cap,
		         members ? (groups.waiting ? " WAIT" : " FOLLOW") : "");
		sideTitle = gang;
		side = members ? (manual ? (groups.waiting ? "Tap to follow" : "Tap to wait") : "Order locked") :
		       !groups.recruitment ? "Recruiting off" : !cap ? (groups.limit ? "Need respect" : "Group locked") : "R + Y Recruit";
	}
	const char* instrStr = scmLine ? scmLine : side ? side : missions::instruction();
	sig = mix(missions::completed() * 8 + missions::objective(), (u32)(uintptr_t)instrStr);
	if (side) {
		for (const char* c = sideTitle; *c; ++c) sig = mix(sig, (u8)*c);
		for (const char* c = side; *c; ++c) sig = mix(sig, (u8)*c);
	}
	// SCM reuses the same buffer for successive subtitles with the same prefix.
	if (scmLine) for (const char* c = scmLine; *c; ++c) sig = mix(sig, (u8)*c);
	if (scmLine) sig=mix(sig,opacity);
	const bool formatted = mission.customPosition && scmLine;
	static bool hadFormatted;
	if (hadFormatted || formatted) {
		s_missionBox.valid = false;
		s_radarBox.valid = false;
	}
	hadFormatted = formatted;
	const bool missionDirty = dirty(s_missionBox, sig);
	if (missionDirty && !showChat) {
#ifdef GTASADS_ASMTEST
		const u32 start = timing::ticks();
#endif
		const GxtChar* title = (const GxtChar*)(side ? sideTitle : missions::title());
		const GxtChar* instruction = (const GxtChar*)instrStr;
		float titleScale = 0.58f, instructionScale = 0.52f;
		const float titleWidth = hudfont::rwidth(hudfont::STYLE_GOTHIC, title, titleScale);
		const float instructionWidth = hudfont::rwidth(hudfont::STYLE_GOTHIC, instruction, instructionScale);
		if (titleWidth > 128.0f) titleScale *= 128.0f / titleWidth;
		const int width = formatted && mission.messageWidth > 0 ?
		                  (mission.messageWidth > 640 ? 256 : mission.messageWidth < 20 ? 8 : mission.messageWidth*2/5) : 128;
		const int center = !formatted ? 188 : mission.margin < 0 ? 0 : mission.margin > 640 ? 256 : mission.margin*2/5;
		const int x = center < width/2 ? 0 : center + width/2 > 256 ? 256-width : center-width/2;
		if (instructionWidth > width) instructionScale *= width / instructionWidth;
		hudfont::print(hudfont::STYLE_GOTHIC, 124, 119, title,
		               titleScale, 0.7f, c_gold, hudfont::LEFT, 1, c_black);
		hudfont::print(hudfont::STYLE_GOTHIC, x, 133, instruction,
		               instructionScale, 0.65f, c_lightGray, hudfont::LEFT, 1, c_black, scmLine ? opacity : 255);
#ifdef GTASADS_ASMTEST
		missionUs = timing::usSince(start);
#endif
	}

	// fps counter in the empty corner the round radar leaves (radar box,
	// left of the disc): only when it changes or the box was repainted
	if (showRadar && repaint.radar) {
		char fb[8];
		snprintf(fb, sizeof fb, "%lu", (unsigned long)fps);
		hudfont::print(hudfont::STYLE_GOTHIC, 5, 178, (const GxtChar*)fb,
		               0.5f, 0.8f, c_lightGray, hudfont::LEFT, 1, c_black);
	}
	if (!showChat && showRadar && FrontEndMenuManager.m_bMapLegend) {
		u8 types[radar::MAP_TYPE_COUNT];
		const int count = radar::legendRadarTypes(types, radar::MAP_TYPE_COUNT);
		const int page = count > 2 ? (timing::vblanks() / 240) % ((count + 1) / 2) : 0;
		static u32 s_legendSig;
		u32 lsig = mix(0x811C9DC5u, (u32)page * 32 + (u32)count);
		for (int k = 0; k < count; k++) lsig = mix(lsig, types[k]);
		// the panel overlaps the mission and names boxes: repainted with them
		if (repaint.names || missionDirty || lsig != s_legendSig) {
			s_legendSig = lsig;
			subfb::rect(120, 128, 136, 30, c_black);
			for (int row = 0; row < 2 && page * 2 + row < count; row++) {
				const int type = types[page * 2 + row], y = 128 + row * 15;
				radar::drawLegendIcon(type, 122, y, 13);
				const GxtChar* label = TheText.get(radar::typeLabelKey(type));
				float scale = 0.45f;
				const float width = hudfont::width(hudfont::STYLE_GOTHIC, label, scale);
				if (width > 117.0f) scale *= 117.0f / width;
				hudfont::print(hudfont::STYLE_GOTHIC, 138, y, label, scale, 0.7f, c_lightBlue);
			}
		}
	}
	// Hold the clock for the DS equivalent of CPad's vital stats action.
	if (vital) {
		subfb::rect(2, 82, 116, 94, c_black);
		const char* labels[] = {"RESPECT", "STAMINA", "MUSCLE", "FAT", "FULLNESS"};
		const float values[] = {scm_host::host().totalRespect(), p.fitness.stamina, p.muscle, p.fat,
		                        p.fitness.hoursHungry>=48 ? 0.f : (48-p.fitness.hoursHungry)*(1000.f/48)};
		for (int i = 0; i < 5; ++i) {
			const int y = 83 + i * 18;
			hudfont::print(hudfont::STYLE_GOTHIC, 9, y, (const GxtChar*)labels[i], .45f, .65f, c_lightGray);
			subfb::rect(9, y + 13, 100, 3, c_lightGray);
			const int width = values[i] >= 1000 ? 100 : values[i] > 0 ? (int)(values[i] / 10) : 0;
			if (width) subfb::rect(9, y + 13, width, 3, i==4 && width<=10 ? c_red : c_gold);
		}
	}
	// Big WASTED / BUSTED / MISSION PASSED! banner overlay on bottom screen
	if (bannerActive()) {
		s_bannerWasShown = true;
		const u16 titleCol = s_bannerKind == BANNER_WASTED ? c_red :
		                     s_bannerKind == BANNER_BUSTED ? c_lightBlue : c_gold;
		subfb::rect(14, 52, 228, 86, c_black);
		subfb::rect(16, 54, 224, 82, c_darkGray);
		subfb::rect(18, 56, 220, 78, c_black);
		float ts = 0.85f;
		const float tw = hudfont::rwidth(hudfont::STYLE_GOTHIC, (const GxtChar*)s_bannerTitle, ts);
		if (tw > 210.0f) ts *= 210.0f / tw;
		hudfont::print(hudfont::STYLE_GOTHIC, 128, 62, (const GxtChar*)s_bannerTitle,
		               ts, 1.15f, titleCol, hudfont::CENTER, 2, c_black);
		int y = 92;
		if (s_bannerSub[0]) {
			hudfont::print(hudfont::STYLE_GOTHIC, 128, y, (const GxtChar*)s_bannerSub,
			               0.55f, 0.8f, c_cream, hudfont::CENTER, 1, c_black);
			y += 16;
		}
		if (s_bannerCash > 0) {
			char cb[24];
			snprintf(cb, sizeof cb, "$%d", s_bannerCash);
			hudfont::print(hudfont::STYLE_GOTHIC, 128, y, (const GxtChar*)cb,
			               0.7f, 0.95f, c_green, hudfont::CENTER, 1, c_black);
			y += 16;
		}
		if (s_bannerRespect > 0) {
			hudfont::print(hudfont::STYLE_GOTHIC, 128, y, (const GxtChar*)"RESPECT +",
			               0.6f, 0.85f, c_lightGray, hudfont::CENTER, 1, c_black);
		}
	} else if (s_bannerWasShown) {
		s_scriptReward = false;
		s_bannerWasShown = false;
		s_bannerKind = BANNER_NONE;
		invalidate();
	}
	if (mask) drawMissionHud(mission, mask);
	if (showChat) drawDialogue(chat,chat.choosing() ? 255 : opacity);
}

void stats(char* buf, int n) {
	snprintf(buf, n, "hudok range=%d tiles=%d fist=%d weap=%s wicon=%d wanted=%d zone=%.16s",
	         (int)radar::range(), radar::tilesCached(), (int)!!s_fist.col,
	         s_weaponTxd ? s_weaponTxd : "fist", (int)!!s_weapon.col,
	         player::g.wantedLevel,
	         player::g.zoneName ? (const char*)player::g.zoneName : "-");
}

}
