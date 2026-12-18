#include "hud/hud.h"
#ifdef SANOPENDREAS_ASMTEST
void asmTest(int f);
#endif

#include <nds.h>
#include <new>
#include <initializer_list>
#include <stdarg.h>
#include <stdio.h>
#include <math.h>
#include <string.h>

#include "assets/texture.h"
#include "game/hud/chud.h"
#include "game/vehicledata.h"
#include "game/workshop.h"
#include "game/scm_host.h"
#include "game/player.h"
#include "game/missions.h"
#include "game/cutscene.h"
#include "game/hud/hudfont.h"
#include "game/hud/radar.h"
#include "game/menu/menu.h"
#include "game/hud/subfb.h"
#include "hud/debugui.h"
#include "mem/mem.h"
#include "platform/input.h"
#include "platform/timing.h"
#ifdef SANOPENDREAS_DEBUG
#include "audio/audiozones.h"
#include "audio/aehardware.h"
#include "audio/audioengine.h"
#include "game/cj.h"
#include "game/scriptanim.h"
#include "game/collision.h"
#include "game/road_props.h"
#include "game/timecycle.h"
#include "game/weather.h"
#include "game/debugopts.h"
#include "game/peddata.h"
#include "game/animstore.h"
#include "game/pedmodel.h"
#include "game/pedanim.h"
#include "game/peds.h"
#include "game/weaponmodel.h"
#include "game/world.h"
#include "game/entryexits.h"
#include "platform/save.h"
#include "game/vehicle.h"
#ifdef SANOPENDREAS_SCMSERVICETEST
namespace veh { void serviceTest(unsigned); }
#endif
#ifdef SANOPENDREAS_TRAFFICTEST
namespace veh { void trafficTest(unsigned); }
#endif
#ifdef SANOPENDREAS_SCMTURFTEST
namespace peds { int debugWave(); }
#endif
#include "game/vehiclemodel.h"
#include "platform/video.h"
#include "render/renderer.h"
#endif

#ifdef SANOPENDREAS_AUDTEST
namespace aebank { void logCache(FILE* out); }
#endif

#if defined(SANOPENDREAS_HYDRAULICTEST) || defined(SANOPENDREAS_STUNTTEST) || defined(SANOPENDREAS_SCMTRAINTEST)
#include "game/vehicleint.h"
#include "game/skidmarks.h"
#endif

namespace hud {

static void panelLabel(int x,int y,int width,int align,u16 colour,const char* key,
                       const scm::ScriptMenu::Cell* cell=nullptr) {
	if (!key[0] || width < 4) return;
	const char* text=(const char*)TheText.get(key);
	if (!text || !*text || !strcmp(text,"MISSING")) text=key;
	scm::TextDraw line{};
	if (cell) {
		line.count=cell->count;
		memcpy(line.numbers,cell->numbers,sizeof line.numbers);
	}
	char formatted[96];
	line.format(text,formatted,sizeof formatted);
	for (char* p=formatted; *p; ++p) if (*p=='\n') *p=' ';
	const auto* glyphs=(const GxtChar*)formatted;
	const float w=hudfont::rwidth(hudfont::STYLE_GOTHIC,glyphs,.5f);
	const float scale=w>width ? .5f*width/w : .5f;
	const int anchor=align==2 ? x+width : align==1 ? x+width/2 : x;
	hudfont::print(hudfont::STYLE_GOTHIC,anchor,y,glyphs,scale,.62f,colour,hudfont::Align(align));
}

static void shopLabel(int x,int y,int width,const char* text,u16 colour,bool right=false) {
	const auto* glyphs=(const GxtChar*)text;
	const float w=hudfont::rwidth(hudfont::STYLE_GOTHIC,glyphs,.52f);
	hudfont::print(hudfont::STYLE_GOTHIC,x,y,glyphs,w>width ? .52f*width/w : .52f,
	               .69f,colour,right ? hudfont::RIGHT : hudfont::LEFT);
}

static void drawWorkshop(const veh::Workshop& w) {
	using Shop=veh::Workshop;
	const u16 gold=subfb::rgb(255,201,92), white=subfb::rgb(239,243,249);
	const u16 muted=subfb::rgb(172,195,210), dark=subfb::rgb(14,23,34);
	char text[64];
	subfb::clear(dark);
	subfb::rect(0,0,256,20,subfb::rgb(29,61,83));
	subfb::rect(0,20,256,2,gold);
	shopLabel(6,3,168,w.branch==1 ? "TransFender" : w.branch==2 ? "Loco Low Co." : "Wheel Arch Angels",white);
	snprintf(text,sizeof text,"$%ld",long(player::g.money));
	shopLabel(250,3,76,text,gold,true);
	if (w.colour>=0) {
		for (int i=0;i<scm::ScriptMenu::Colours;++i) {
			const int x=(i%16)*16, y=22+(i/16)*16;
			uint8_t r,g,b;
			vehdata::colour(i,r,g,b);
			if (i==w.colour) subfb::rect(x,y,16,16,white);
			else if (i==(w.selected ? w.base.secondary : w.base.primary)) subfb::rect(x,y,16,16,gold);
			subfb::rect(x+2,y+2,12,12,subfb::rgb(r,g,b));
		}
		snprintf(text,sizeof text,"%s  %d    $%d",w.selected ? "Secondary" : "Primary",w.colour,w.price(w.selected));
	} else {
		for (int i=w.first;i<w.count && i<w.first+Shop::Rows;++i) {
			const int y=22+(i-w.first)*16;
			if (i==w.selected) {
				subfb::rect(0,y,256,16,subfb::rgb(48,81,114));
				subfb::rect(0,y,3,16,gold);
			}
			const auto colour=w.owned(i) ? gold : white;
			if (const auto* part=w.item(i)) {
				char key[9]{};
				memcpy(key,part->label,8);
				panelLabel(7,y+2,163,0,colour,key);
			} else {
				snprintf(text,sizeof text,"Paintjob %d",i-1);
				shopLabel(7,y+1,163,i==0 ? "Primary colour" : i==1 ? "Secondary colour" : text,colour);
			}
			snprintf(text,sizeof text,"$%d",w.price(i));
			shopLabel(249,y+1,72,w.owned(i) ? "Fitted" : text,colour,true);
		}
		snprintf(text,sizeof text,"<   Prev           %d / %d           Next   >",1+w.first/8,(w.count+7)/8);
	}
	shopLabel(9,150,236,text,muted);
	subfb::rect(0,167,127,25,subfb::rgb(41,51,68));
	subfb::rect(129,167,127,25,subfb::rgb(30,87,75));
	shopLabel(8,172,112,w.colour>=0 ? "B  Back" : "B  Leave",white);
	const char* action=w.feedback==Shop::Poor ? "Need cash" : w.feedback==Shop::Owned ? "Fitted" :
	                   w.feedback==Shop::Loading ? "Loading..." : w.feedback==Shop::Purchased ? "Purchased" :
	                   w.selected<2 && w.colour<0 ? "A  Colours" : "A  Buy";
	shopLabel(137,172,112,action,gold);
}

static void drawAmmuMenu(const scm::Vm& vm,const scm::ScriptMenu& p) {
	const auto& shop=vm.ammu();
	const auto& g=player::g;
	const u16 gold=subfb::rgb(255,201,92), white=subfb::rgb(239,239,226);
	const u16 muted=subfb::rgb(185,196,206), red=subfb::rgb(253,126,105);
	char buf[48];
	subfb::rect(5,3,246,186,subfb::rgb(22,26,31));
	subfb::rect(5,3,246,22,subfb::rgb(124,34,35));
	shopLabel(12,7,140,"Ammu-Nation",white);
	snprintf(buf,sizeof buf,"$%ld",long(g.money));
	shopLabel(244,7,85,buf,gold,true);
	shopLabel(12,26,120,shop.page ? "<  Stock  2/2  >" : "<  Stock  1/2  >",muted);
	shopLabel(179,26,45,"Qty",muted,true);
	shopLabel(244,26,60,"Price",muted,true);
	for (int i=0;i<8;++i) {
		const auto* item=vm.ammuItem(i);
		if (!item) continue;
		const int y=42+i*14, price=vm.ammuPrice(i);
		if (p.selected==i) {
			subfb::rect(6,y-1,244,14,subfb::rgb(71,55,40));
			subfb::rect(6,y-1,3,14,gold);
		}
		panelLabel(12,y,126,0,p.selected==i ? gold : white,p.columns[0].cells[i].key);
		snprintf(buf,sizeof buf,"%d",item->extra);
		shopLabel(179,y,38,buf,white,true);
		snprintf(buf,sizeof buf,"$%d",price);
		shopLabel(244,y,62,buf,g.money<price ? red : white,true);
	}
	using Shop=scm::Vm::AmmuShop;
	const auto* item=vm.ammuItem(p.selected);
	if (item && item->kind==scm::ShopItem::Armour)
		snprintf(buf,sizeof buf,"Armor  %d/%d",int(g.armour),int(g.maxArmour));
	else snprintf(buf,sizeof buf,"Owned  %d",item ? player::weaponAmmo(item->inventory) : 0);
	const char* messages[]={buf,"Purchased","Not enough money","Already full","Unavailable"};
	shopLabel(12,156,230,messages[shop.feedback],shop.feedback>=Shop::Poor ? red : white);
	shopLabel(12,173,230,"Left/Right  Page    A  Buy    B  Back",gold);
}

static void drawFoodMenu(const scm::Vm& vm,const scm::ScriptMenu& p) {
	const auto& visit=vm.dining();
	const auto& g=player::g;
	const u16 gold=subfb::rgb(247,192,79), white=subfb::rgb(235,243,255);
	const u16 muted=subfb::rgb(161,188,208), red=subfb::rgb(252,123,112);
	char buf[48];
	subfb::rect(6,6,244,180,subfb::rgb(17,29,40));
	subfb::rect(6,6,244,24,subfb::rgb(29,49,68));
	shopLabel(14,11,145,missions::title(),gold);
	snprintf(buf,sizeof buf,"$%ld",(long)g.money);
	shopLabel(242,11,76,buf,white,true);
	shopLabel(14,33,104,"Meal",muted);
	shopLabel(154,33,36,"HP",muted,true);
	shopLabel(199,33,37,"Fat",muted,true);
	shopLabel(242,33,38,"Price",muted,true);
	static const char* const fallback[]={"Small","Medium","Large","Healthy"};
	for (int i=0;i<4;++i) {
		const auto* item=vm.meal(visit.branch,i);
		if (!item) continue;
		const int price=vm.mealPrice(visit.branch,i);
		const int y=51+i*20;
		if (p.selected==i) {
			subfb::rect(7,y-3,242,19,subfb::rgb(44,73,96));
			subfb::rect(7,y-3,3,19,gold);
		}
		const char* name=(const char*)TheText.get(item->label);
		if (!name || !*name || !strcmp(name,"MISSING")) name=fallback[i];
		shopLabel(14,y,104,name,p.selected==i ? gold : white);
		snprintf(buf,sizeof buf,"+%d",item->extra);
		shopLabel(154,y,34,buf,white,true);
		shopLabel(199,y,37,item->kind==scm::ShopItem::Meal ? "0" : buf,muted,true);
		snprintf(buf,sizeof buf,"$%d",price);
		shopLabel(242,y,38,buf,g.money<price ? red : white,true);
	}
	subfb::rect(13,130,230,1,subfb::rgb(56,80,100));
	snprintf(buf,sizeof buf,"HP %d/%d   Fat %d%%",int(g.health),int(g.maxHealth),int(g.fat/10));
	shopLabel(14,134,228,buf,white);
	if (g.fitness.hoursHungry) snprintf(buf,sizeof buf,"Last meal %uh ago",unsigned(g.fitness.hoursHungry));
	else strcpy(buf,"Full");
	shopLabel(14,150,228,visit.broke ? "Not enough money" : visit.meals==10 ? "Too full to eat more" : buf,
	      visit.broke || visit.meals==10 || g.fitness.hoursHungry>48 ? red : muted);
	shopLabel(14,169,228,"D-pad  Select     A  Eat     B  Back",gold);
}

static void drawPanel(const scm::ScriptMenu& p) {
	const u16 gold=subfb::rgb(244,187,67),white=subfb::rgb(242,246,255),dark=subfb::rgb(14,23,34);
	const auto layout=p.layout();
	const int x=layout.x,w=layout.w,h=layout.h,rows=layout.rows,weights=layout.weights;
	int y=layout.y;
	const bool titles=layout.titles;
	if (p.background) subfb::rect(x,y,w,h,dark);
	subfb::rect(x,y,w,15,subfb::rgb(24,42,61));
	subfb::rect(x,y+15,w,1,gold);
	panelLabel(x+4,y+1,w-8,p.alignment,gold,p.header);
	y+=18;
	if (p.grid) {
		for (int i=0; i<p.Colours; ++i) {
			const int l=x+(i%p.Across)*w/p.Across, t=y+(i/p.Across)*16;
			const int width=x+(i%p.Across+1)*w/p.Across-l;
			uint8_t r,g,b;
			vehdata::colour(i,r,g,b);
			if (i==p.selected) subfb::rect(l,t,width,16,white);
			else if (p.marked(i)) subfb::rect(l,t,width,16,gold);
			subfb::rect(l+2,t+2,width-4,12,p.enabled(i) ? subfb::rgb(r,g,b) : dark);
		}
		return;
	}
	if (p.selected>=0) subfb::rect(x+1,y+(p.selected+titles)*12,w-2,12,subfb::rgb(48,81,114));
	int offset=0;
	for (int i=0; i<p.count; ++i) {
		const auto& c=p.columns[i];
		const int left=x+w*offset/weights;
		offset+=c.width ? c.width : p.width/p.count;
		const int width=x+w*offset/weights-left-8;
		if (titles) panelLabel(left+4,y,width,c.align,gold,c.title);
		for (int j=0; j<rows; ++j) {
			const auto& cell=c.cells[j];
			const u16 col=!p.enabled(j) ? subfb::rgb(125,135,149) :
			              p.marked(j) ? gold : white;
			panelLabel(left+4,y+(j+titles)*12,width,c.align,col,cell.key,&cell);
		}
	}
}

static void drawCredits(const scm::Credits& credits) {
	subfb::clear(subfb::rgb(0,0,0));
	const int offset=credits.elapsed/credits.pixelMs;
	const int first=offset>credits.height ? (offset-credits.height)/credits.spacing : 0;
	for (int row=first; row<credits.rows(); ++row) {
		const int y=credits.height+row*credits.spacing-offset;
		if (y>=credits.height) break;
		if (y<0) continue;
		const int id=credits.key(row);
		char key[]="CRED000";
		key[4]+=(id/100);
		key[5]+=(id/10)%10;
		key[6]+=id%10;
		const auto* label=TheText.get(key);
		if (!*label || !strcmp((const char*)label,"MISSING")) continue;
		const float width=hudfont::rwidth(hudfont::STYLE_GOTHIC,label,.5f);
		const float scale=width>242 ? .5f*242/width : .5f;
		const u16 colour=id==0 ? subfb::rgb(244,187,67) : subfb::rgb(242,246,255);
		hudfont::print(hudfont::STYLE_GOTHIC,128,y,label,scale,.68f,colour,hudfont::CENTER);
	}
}

// Intro title cards use the lower display while the 3D scene streams.
// Other script labels are overlays on the regular cached game HUD.
static void drawGameHud() {
	static bool restore;
	const auto& vm = scm_host::vm();
	if (veh::workshop().active() && !cutscene::active()) {
		drawWorkshop(veh::workshop());
		restore=true;
		return;
	}
	const auto& credits=vm.rules().presentation.credits;
	if (credits.running && !cutscene::active()) {
		drawCredits(credits);
		restore=true;
		return;
	}
	const auto& text = vm.textCommands();
	const auto& visible = vm.visibility();
	const bool title = text.count && !strcmp(text.lines[0].key, "LOAD_01");
	const auto* panel=vm.activePanel();
	const bool opaque=panel && panel->background;
	if ((title || !visible.hud || opaque) && !cutscene::active()) {
		subfb::clear(opaque ? subfb::rgb(7,13,22) : subfb::rgb(0,0,0));
		restore = true;
	} else {
		if (restore) chud::invalidate();
		chud::draw(visible.radar, visible.zones);
		restore = false;
	}
	for (int i=0; i<text.windowCount; ++i) {
		const auto& w=text.windows[i];
		auto pixel=[](float n,int limit) { return !(n>0) ? 0 : n>=limit ? limit*2/5 : int(n*.4f); };
		int x=pixel(w.x1,640), y=pixel(w.y1,480), r=pixel(w.x2,640), b=pixel(w.y2,480);
		if (r<x) { int t=x; x=r; r=t; }
		if (b<y) { int t=y; y=b; b=t; }
		if (r==x || b==y) continue;
		subfb::rect(x,y,r-x,b-y,subfb::rgb(0,0,0));
		restore=true;
		if (!w.key[0] || r-x<8 || b-y<10) continue;
		const auto* titleText=TheText.get(w.key);
		if (!titleText || !strcmp((const char*)titleText,"MISSING")) continue;
		const float width=hudfont::rwidth(hudfont::STYLE_GOTHIC,titleText,.5f);
		const float scale=width>r-x-6 ? .5f*(r-x-6)/width : .5f;
		hudfont::print(hudfont::STYLE_GOTHIC,x+3,y+1,titleText,scale,.5f,subfb::rgb(220,180,70));
	}
	for (int i = 0; i < text.count; ++i) {
		auto line = text.lines[i];
		const char* source = (const char*)TheText.get(line.key);
		if (!source || !*source || !strcmp(source, "MISSING")) continue;
		if (title && !strncmp(line.key, "LOAD_", 5)) {
			line.y = 220.f + (line.y - 200.f) * 2.f;
			line.style.setScale(line.style.width * 1.5f, line.style.height * 1.25f);
		}
		hudfont::printScript(line, source, vm.fade().alpha);
		restore = true;
	}
	if (!cutscene::active()) for (int slot=0; slot<2; ++slot) {
		if (const auto* p=vm.panel(slot)) {
			if (vm.ammu().panel==p->handle) drawAmmuMenu(vm,*p);
			else if (vm.dining().panel==p->handle) drawFoodMenu(vm,*p);
			else drawPanel(*p);
			restore=true;
		}
	}
}


static PrintConsole s_console;
static Screen s_screen = Screen::GAME;
static bool s_gameActive, s_cleared;

// log ring: survives screen switches, shown by the debug UI's LOG tab
static const int LOG_LINES = 32, LOG_LEN = 64;
static char s_log[LOG_LINES][LOG_LEN];
static int s_logHead;   // next slot to write
static int s_logCount;
static unsigned s_logSeq;

static void applyDebug() {
	videoSetModeSub(MODE_0_2D);
	consoleInit(&s_console, 0, BgType_Text4bpp, BgSize_T_256x256, 31, 0, false, true);
	consoleSelect(&s_console);
	consoleSetWindow(&s_console, 0, 0, 32, 24);
	dbgui::enter();
}

static void applyGame() {
	subfb::init();
}

void init() {
	applyGame();
}

void log(const char* fmt, ...) {
	char buf[LOG_LEN];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	memcpy(s_log[s_logHead], buf, LOG_LEN); // vsnprintf already NUL-terminated
	s_logHead = (s_logHead + 1) % LOG_LINES;
	if (s_logCount < LOG_LINES) s_logCount++;
	s_logSeq++;
}

int logCount() { return s_logCount; }
const char* logLine(int newest) {
	if (newest < 0 || newest >= s_logCount) return "";
	return s_log[(s_logHead - 1 - newest + LOG_LINES) % LOG_LINES];
}
unsigned logSeq() { return s_logSeq; }
void logClear() {
	s_logCount = 0;
	s_logSeq++;
}

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_COLTEST)
// Headless collision test (after the screenshot sequence): overlays on, run
// north then east from the spawn with a held d-pad (walls must stop CJ),
// drop him from 6 m (must land on the floor), log to sanopendreas_coltest.txt and
// capture shot6 / shot7 at the end of each run.
static void colTest(int f) {
	static FILE* out;
	auto pos = [&](const char* what) {
		if (!out) return;
		fprintf(out, "%4d %-6s pos=%.2f,%.2f,%.2f cam=%.2f near=%u miss=%u steps=%lu land=%lu\n", f, what, player::g.x,
		        player::g.y, player::g.z, player::camDist(), col::stats().nearCount, col::stats().missing,
		        (unsigned long)audio::stats().footsteps, (unsigned long)audio::stats().landings);
	};
	if (f == 1) dbg::opts.collision = dbg::opts.skeleton = true;
	if (f == 600) {
		player::respawn();
		player::debugSetView(0.0f, 0.42f);
		out = fopen("fat:/sanopendreas_coltest.txt", "w");
		pos("spawn");
	}
	if (f == 620 || f == 800) input::debugHold(KEY_UP);
	if (f == 790) {
		player::debugSetView(1.5708f, 0.42f);
		dbg::opts.collision = dbg::opts.skeleton = false;   // shot7: plain render (camera collision)
	}
	if (f > 620 && f <= 940 && f % 20 == 0) pos(f < 790 ? "north" : "east");
	if (f == 770 || f == 940) input::debugHold(0);
	if (f == 780) video::requestCapture("fat:/sanopendreas_shot6.dscr");
	if (f == 950) video::requestCapture("fat:/sanopendreas_shot7.dscr");
	if (f == 960) {
		pos("drop");
		player::g.z += 6.0f;
	}
	if (f > 960 && f <= 1040 && f % 8 == 0) pos("fall");
	if (f == 1041 && out) {
		char ab[320];
		audio::statsLine(ab, sizeof ab);
		fprintf(out, "%s\n", ab);
		fclose(out);
		out = nullptr;
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_AUDTEST)
// Headless audio test (after the screenshot sequence): run, jump, punch,
// rain + a lightning flash (thunder), M4 bursts, then a sandstorm (the
// ambience stream). Writes the audio stats line per phase to
// sanopendreas_audtest.txt and records the mixer output (both capture units) of
// each phase to sanopendreas_aud_<phase>.wav (tools/audwav.mjs prints levels).
static void audTest(int f) {
	static FILE* out;
	static char capPath[40];
	auto log = [&](const char* what) {
		if (!out) return;
		char ab[320];
		audio::statsLine(ab, sizeof ab);
		fprintf(out, "%4d %-8s %s\n", f, what, ab);
	};
	auto cap = [&](const char* what, float seconds) {
		if (capPath[0] || !aehw::captureStart((uint32_t)(seconds * 16384.0f), 16384)) return;
		snprintf(capPath, sizeof capPath, "fat:/sanopendreas_aud_%s.wav", what);
	};
	if (capPath[0] && !aehw::captureBusy()) {
		aehw::captureSave(capPath);
		capPath[0] = 0;
	}
	if (f == 1) cutscene::stop();
	if (f == 600) {
		player::respawn();
		player::debugSetView(0.0f, 0.42f);
		out = fopen("fat:/sanopendreas_audtest.txt", "w");
		log("spawn");
	}
	if (f == 605) cap("run", 2.5f);
	if (f == 610) input::debugHold(KEY_UP);
	if (f == 680) log("run");
	if (f == 690) input::debugHold(0);
	if (f == 700) input::debugHold(KEY_X);
	if (f == 704) input::debugHold(0);
	if (f == 770) log("jump");
	if (f == 780) input::debugHold(KEY_A);
	if (f == 784) input::debugHold(0);
	if (f == 820) log("punch");
	if (f == 830) weather::forceWeatherNow(weather::RAINY_SF);
	if (f == 940) cap("rain", 2.0f);
	if (f == 960) log("rain");
	if (f == 970) weather::debugFlash();
	if (f == 1005) cap("thunder", 3.0f);
	if (f == 1090) log("thunder");
	if (f == 1095) player::giveWeapon(player::WEAPON_M4, 500);
	if (f == 1110) input::debugHold(KEY_A);
	if (f == 1112) cap("m4", 2.0f);
	if (f == 1170) input::debugHold(0);
	if (f == 1172) log("m4");
	if (f == 1180) weather::forceWeatherNow(weather::SANDSTORM_DESERT);
	if (f == 1340) cap("sand", 2.0f);
	if (f == 1420) log("sand");
	if (f == 1421 && out) {
		aebank::logCache(out);
		audio::setEnabled(false);
		aebank::logCache(out);
		audio::setEnabled(true);
	}
	if (f == 1451 && out) {
		log("resumed");
		aebank::logCache(out);
		fclose(out);
		out = nullptr;
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_VEHTEST)
// Headless vehicle test (after the screenshot sequence): spawn a Greenwood
// north of CJ (driver door facing him), Y to get in (go to door, open, getin,
// close), drive west with a held d-pad up, brake, Y to get out, then set the
// health under 250 (engine fire) until it blows up. sanopendreas_vehtest.txt gets
// one line per 20 frames, shot6..shot10 the stages.
static void vehTest(int f) {
	static FILE* out;
	static int id = -1;
	auto log = [&](const char* what) {
		if (!out) return;
		const veh::Vehicle* v = veh::get(id);
		fprintf(out, "%4d %-7s cj=%.2f,%.2f,%.2f hp=%d task=%d", f, what, player::g.x, player::g.y, player::g.z,
		        (int)player::g.health, player::vehicleId());
		if (v)
			fprintf(out, " car=%.2f,%.2f,%.2f up=%.2f spd=%.1fkmh g=%u hp=%d st=%u susp=%.2f,%.2f,%.2f,%.2f contact=%u sleep=%d door=%.2f gas=%.2f brk=%.2f hb=%d skid=%.2f",
			        v->pos[0], v->pos[1], v->pos[2], v->up[2], v->speedFwd * 180.0f, v->gear, (int)v->health, v->status,
			        v->susp[0], v->susp[1], v->susp[2], v->susp[3], v->numContact, (int)v->asleep, v->door[0], v->gas, v->brake,
			        (int)v->handbrake, v->skid);
		const veh::Stats& vs = veh::stats();
		const vehmdl::Stats& ms = vehmdl::stats();
		fprintf(out, " | mdl=%u/%u tex=%u fail=%u vram=%luK lists=%luK tris=%u step=%luus(q%lu) draw=%luus fps=%lu polys=%d",
		        ms.ready, ms.models, ms.textures, ms.texFailed, (unsigned long)(ms.texVram >> 10),
		        (unsigned long)(ms.listBytes >> 10), vs.polys, (unsigned long)vs.stepUs, (unsigned long)vs.queryUs,
		        (unsigned long)vs.drawUs, timing::fps(), renderer::polyCount());
		const world::Stats& ws = world::stats();
		const col::Stats& cs = col::stats();
		fprintf(out, " | 3d=%lu sim=%lu hud=%lu wu=%lu wd=%lu cu=%u cq=%u\n", (unsigned long)timing::sectionUs(timing::SEC_3D),
		        (unsigned long)timing::sectionUs(timing::SEC_SIM), (unsigned long)timing::sectionUs(timing::SEC_HUD),
		        (unsigned long)ws.updateUs, (unsigned long)ws.drawUs, cs.updateUs, cs.queryUs);
	};
	if (f == 1) cutscene::stop();
	if (f == 600) {
		player::respawn();
		player::debugSetView(0.0f, 0.42f);
		out = fopen("fat:/sanopendreas_vehtest.txt", "w");
		id = veh::spawn(vehdata::findModel(492), player::g.x, player::g.y + 6.0f, player::g.z + 1.0f, 1.5708f, 0);
		log("spawn");
	}
	if (f > 600 && f < 1900 && f % 20 == 0) log(f < 700 ? "park" : f < 900 ? "enter" : f < 1160 ? "drive" : f < 1420 ? "exit" : "fire");
	if (f == 690) video::requestCapture("fat:/sanopendreas_shot6.dscr");
	if (f == 700) input::debugHold(KEY_Y);
	if (f == 703) input::debugHold(0);
	if (f == 760) video::requestCapture("fat:/sanopendreas_shot7.dscr");
	static int id2 = -1;
	if (f == 905) {   // a second car across the road 30 m ahead: rammed at ~70 km/h
		const veh::Vehicle* v = veh::get(id);
		if (v) id2 = veh::spawn(vehdata::findModel(492), v->pos[0] - 30.0f, v->pos[1], v->pos[2] + 0.5f, 0.0f, 1);
	}
	if (f > 905 && f < 1160 && f % 20 == 10 && out) {
		const veh::Vehicle* v = veh::get(id);
		const veh::Vehicle* w = veh::get(id2);
		if (v && w) {
			fprintf(out, "%4d crash   car1 hp=%d dmg=", f, (int)v->health);
			for (int k = vehmdl::COMP_DOOR_LF; k < vehmdl::COMP_COUNT; k++) fputc("o~x"[v->dmg[k]], out);
			fprintf(out, " car2 pos=%.2f,%.2f hp=%d spd=%.1f sleep=%d dmg=", w->pos[0], w->pos[1], (int)w->health,
			        w->speedFwd * 180.0f, (int)w->asleep);
			for (int k = vehmdl::COMP_DOOR_LF; k < vehmdl::COMP_COUNT; k++) fputc("o~x"[w->dmg[k]], out);
			fputc('\n', out);
		}
	}
	if (f == 910) input::debugHold(KEY_UP);
	if (f == 990) video::requestCapture("fat:/sanopendreas_shot8.dscr");
	if (f == 1100) input::debugHold(KEY_DOWN);
	if (f == 1160) input::debugHold(0);
	if (f == 1180) input::debugHold(KEY_Y);
	if (f == 1183) input::debugHold(0);
	if (f == 1300) video::requestCapture("fat:/sanopendreas_shot9.dscr");
	if (f == 1420) veh::setHealth(id, 249.0f);
	if (f == 1585) video::requestCapture("fat:/sanopendreas_shot10.dscr");
	if (f == 1910 && out) {
		log("end");
		for (int i = 0; i < LOG_LINES; i++) {
			const char* l = s_log[(s_logHead + i) % LOG_LINES];
			if (*l) fprintf(out, "log: %s\n", l);
		}
		char ab[320];
		audio::statsLine(ab, sizeof ab);
		fprintf(out, "%s\n", ab);
		fclose(out);
		out = nullptr;
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_VEHSPAWNTEST)
// Headless spawn regression: the debug-UI spawn in front of CJ for a car and
// a bike, CJ facing 4 directions at the Grove spawn. Each run logs where it
// was placed, then CJ gets in and drives 100 frames: `moved` must be > 0
// (a vehicle wedged in a wall / kerb / shelter stays at ~0).
static void vehSpawnTest(int f) {
	static FILE* out;
	static int id = -1;
	static float sx, sy;
	if (f == 1) cutscene::stop();
	if (f < 600) return;
	const int run = (f - 600) / 480, t = (f - 600) % 480;
	if (run >= 8) {
		if (out) {
			for (int i = 0; i < LOG_LINES; i++) {
				const char* l = s_log[(s_logHead + i) % LOG_LINES];
				if (*l) fprintf(out, "log: %s\n", l);
			}
			fclose(out);
			out = nullptr;
		}
		return;
	}
	const int model = run & 1 ? 522 : 492;
	const veh::Vehicle* v = veh::get(id);
	if (t == 0) {
		if (!out) out = fopen("fat:/sanopendreas_vehspawn.txt", "w");
		veh::removeAll();
		player::respawn();
		player::g.heading = (run >> 1) * 1.5708f;
		player::debugSetView(player::g.heading, 0.3f);
		id = veh::spawnInFront(vehdata::findModel(model));
	}
	if (t == 100 && out) {
		fprintf(out, "run %d model %d id %d hdg %.2f cj=%.1f,%.1f,%.2f ", run, model, id, player::g.heading, player::g.x, player::g.y, player::g.z);
		if (v) fprintf(out, "car=%.1f,%.1f,%.2f up=%.2f contact=%u sleep=%d ", v->pos[0], v->pos[1], v->pos[2], v->up[2], v->numContact, (int)v->asleep);
		else fprintf(out, "car=none ");
	}
	if (t == 110) input::debugHold(KEY_Y);
	if (t == 113) input::debugHold(0);
	if (t == 330 && v) { sx = v->pos[0]; sy = v->pos[1]; }
	if (t == 330) input::debugHold(KEY_UP);
	if (t == 430) {
		input::debugHold(0);
		if (out) {
			if (v) fprintf(out, "in=%d moved=%.1f spd=%.1fkmh up=%.2f\n", player::vehicleId() == id,
			               sqrtf((v->pos[0] - sx) * (v->pos[0] - sx) + (v->pos[1] - sy) * (v->pos[1] - sy)),
			               v->speedFwd * 180.0f, v->up[2]);
			else fprintf(out, "lost\n");
			fflush(out);
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_PERFMENUTEST)
static void performanceMenuTest(int frame) {
	static FILE* out;
	if (frame == 18) {
		out = fopen("fat:/perfmenu.txt", "w");
		if (out) fprintf(out, "active=%d ready=%d area=%d\n", cutscene::active(), cutscene::originalReady(), world::area());
	}
	// Pause, wrap to Options, wrap past Back, open Performancesettings.
	constexpr u32 keys[] = { KEY_START, KEY_UP, KEY_A, KEY_UP, KEY_UP, KEY_A, KEY_A,
	                         KEY_DOWN, KEY_A, KEY_DOWN, KEY_DOWN, KEY_DOWN,
	                         KEY_A, KEY_RIGHT, KEY_B, KEY_START };
	const int t = frame - (frame >= 90 ? 90 : 20);
	if (t >= 0 && t < 4 * (int)(sizeof keys / sizeof keys[0])) input::debugHold(t % 4 ? 0 : keys[t / 4]);
	if (!out) return;
	if (frame == 18 || t == 22 || t == 26 || t == 34 || t == 50 || t == 54 || t == 58 || t == 60) {
		char line[320];
		audio::statsLine(line, sizeof line);
		const auto& m = FrontEndMenuManager;
		fprintf(out, "%d screen=%d row=%d enabled=%d scenes=%d skip=%d bytes=%lu heap=%d %s\n", frame,
		        m.m_nCurrentScreen, m.m_nCurrentScreenItem, audio::enabled(), cutscene::enabled(), m.m_frameSkip,
		        (unsigned long)mem::tagBytes(mem::TAG_AUDIO), mem::check(), line);
	}
	if (frame>=84 && frame<90)
		fprintf(out,"game frame=%d 3d=%lu sim=%lu heap=%d\n",frame,
		        (unsigned long)timing::sectionUs(timing::SEC_3D),
		        (unsigned long)timing::sectionUs(timing::SEC_SIM),mem::check());
	if (frame == 150) { fclose(out); out = nullptr; }
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_MENUAUDTEST)
// Headless pause-menu test: opens the pause menu, scrolls the items (menu
// beeps), records the mixer (sanopendreas_menu.wav) and the frame cost per 30
// frames into sanopendreas_menutest.txt, closes it and walks on.
static void menuAudTest(int f) {
	static FILE* out;
	if (f == 1) cutscene::stop();
	if (f == 600) out = fopen("fat:/sanopendreas_menutest.txt", "w");
	if (f == 610 || f == 1100) input::debugHold(KEY_START);
	if (f == 612 || f == 1102) input::debugHold(0);
	if (f == 660) aehw::captureStart(16384 * 3 / 2, 16384);
	for (int k = 0; k < 10; k++) {
		if (f == 670 + k * 14) input::debugHold(k & 4 ? KEY_UP : KEY_DOWN);
		if (f == 672 + k * 14) input::debugHold(0);
	}
	if (f >= 860 && f < 1000 && !aehw::captureBusy()) aehw::captureSave("fat:/sanopendreas_menu.wav");
	if (out && f >= 600 && f <= 1300 && f % 30 == 0) {
		char ab[320];
		audio::statsLine(ab, sizeof ab);
		fprintf(out, "%d menu=%d scr=%d tl=%lu ready=%u evict=%lu drawn=%u wu=%lu fps=%lu cpu=%lu (3d %lu sim %lu hud %lu) %s\n", f,
		        (int)FrontEndMenuManager.m_bMenuActive, (int)FrontEndMenuManager.m_nCurrentScreen, (unsigned long)radar::tileLoads(), world::stats().modelsReady, (unsigned long)world::stats().evictions,
		        world::stats().drawn, (unsigned long)world::stats().updateUs,
		        (unsigned long)timing::fps(), (unsigned long)timing::frameUs(), (unsigned long)timing::sectionUs(timing::SEC_3D),
		        (unsigned long)timing::sectionUs(timing::SEC_SIM), (unsigned long)timing::sectionUs(timing::SEC_HUD), ab);
	}
	if (f == 1301 && out) { fclose(out); out = nullptr; }
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_DBGUITEST)
// Headless debug-console layout: every tab and CHTS category is shown for a
// few frames and the console text is dumped to sanopendreas_dbgui.txt.
static void dbguiTest(int f) {
	static FILE* out;
	if (f == 500) {
		out = fopen("fat:/sanopendreas_dbgui.txt", "w");
		setScreen(Screen::DEBUG);
	}
	if (f < 500 || !out) return;
	const int k = (f - 500) / 20, t = (f - 500) % 20;   // 7 tabs + 5 more CHTS categories
	if (k >= 12) {
		fclose(out);
		out = nullptr;
		setScreen(Screen::GAME);
		return;
	}
	if (t == 0) dbgui::debugShow(k < 7 ? k : 6, k < 7 ? 0 : k - 6);
	if (t == 19) {
		fprintf(out, "== view %d hud %luus\n", k, (unsigned long)timing::sectionUs(timing::SEC_HUD));
		dbgui::debugDump(out);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_BIKESTUNTTEST)
static void bikeStuntTest(int f) {
	static int id=-1;
	static FILE* out;
	static int bmx=-1,moto=-1;
	static unsigned passed;
	if (f==1) {
		cutscene::stop();
		veh::removeAll();
		bmx=vehmdl::request(vehdata::findModel(481));
		moto=vehmdl::request(vehdata::findModel(522));
	}
	if (f==449) { vehmdl::release(bmx); vehmdl::release(moto); }
	if (f<50 || f>=450) return;
	const int t=(f-50)%100, run=(f-50)/100;
	const int model=run<2 ? 522 : 481;
	const bool back=!(run&1);
	if (!t) {
		if (!run) out=fopen("fat:/bike-stunts.txt","w");
		player::leaveVehicleNow();
		veh::removeAll();
		scm_host::vm().stunts={};
		player::respawn();
		id=veh::spawn(vehdata::findModel(model),player::g.x,player::g.y+6,player::g.z+1,1.5708f,0);
		if (id>=0) veh::setDriver(id,true);
	}
	if (t>=20 && t<45 && id>=0 && player::vehicleId()!=id) player::enterVehicleNow(id);
	if (t==45 && id>=0 && player::vehicleId()==id) {
		veh::setForwardSpeed(id,back ? 7 : 12);
		input::debugHold(back ? KEY_A|KEY_DOWN : KEY_B|KEY_UP);
	}
	if (t==70) input::debugHold(0);
	if (!out) return;
	const auto* v=veh::get(id);
	const auto& stats=scm_host::vm().stunts;
	if (v && t>=44 && t%2==0)
		fprintf(out,"%d %d in=%d speed=%.2f pitch=%.3f pad=%.1f susp=%.2f/%.2f kind=%d\n",
		        run,t,player::vehicleId()==id,v->speedFwd*50,v->fwd[2],v->pitchIn,v->susp[0],v->susp[1],stats.active);
	if (t==99) {
		const auto& a=stats.last[back ? scm::StuntStats::Wheelie : scm::StuntStats::Stoppie];
		fprintf(out,"bikeRun=%d model=%d ms=%ld dist=%.2f heap=%d\n",run,model,(long)a.ms,a.distance,mem::check());
		if (a.ms>=200 && a.distance>0 && stats.active==scm::StuntStats::None &&
		    v && player::vehicleId()==id && v->up[2]>.8f && mem::check()) ++passed;
		if (run==3) {
			fprintf(out,"bikePassed=%u\n",passed);
			fclose(out);
			out=nullptr;
		}
	}
}
#endif

#ifdef SANOPENDREAS_STUNTTEST
static void stuntTest(int f) {
	static int id=-1,other=-1,checks;
	static float z,peak;
	static FILE* out;
	if (f==1) cutscene::stop();
	if (f==90) player::teleport(2495.f,-1664.f,13.f,0.f);
	if (f==180) {
		out=fopen("fat:/stunt.txt","w");
		const int model=vehdata::findModel(412);
		id=veh::spawn(model,player::g.x,player::g.y+4,player::g.z+1,0.f,0);
		if (auto* car=veh::get(id)) car->scriptOwned=true;
	}
	if (f>=220 && f<270 && id>=0 && player::vehicleId()!=id) player::enterVehicleNow(id);
	if (f==330) {
		other=veh::spawn(vehdata::findModel(412),player::g.x+6,player::g.y,player::g.z+1,0.f,0);
		if (auto* car=veh::get(other)) car->scriptOwned=true;
	}
	auto* v=veh::get(id);
	if (v && f>=300 && f<540) {
		auto& c=veh::g_cars[id];
		const float zero[3]={};
		if (f==300) {
			z=peak=v->pos[2];
			if (!veh::airborne(id) && v->numContact) checks|=1;
			const float force[]={0,0,c.h.mass*.18f};
			veh::applyScriptForce(id,force,zero);
			if (c.move.z>fx::F(.16) && !v->asleep) checks|=2;
		}
		if (f<400) {
			peak=fmaxf(peak,v->pos[2]);
			if (veh::airborne(id) && v->pos[2]>z+.6f) checks|=4;
		}
		if (f==400) {
			if (!veh::airborne(id) && v->numContact && fabsf(v->pos[2]-z)<.15f) checks|=8;
			const float spin[]={0,4,0};
			veh::setTurnSpeed(id,spin,false);
			veh::setTurnSpeed(id,spin,true);
			if (fx::abs(c.turn.y-fx::F(.16))<50) checks|=16;
			veh::setTurnSpeed(id,zero,false);
			const float force[]={0,0,c.h.mass*.12f},arm[]={1,0,0};
			veh::applyScriptForce(id,force,arm);
			if (c.turn.y<0) checks|=32;
		}
		if (f==460 && veh::get(other) && veh::g_cars[other].placed) {
			auto& b=veh::g_cars[other];
			veh::teleportExact(other,v->pos[0]+1.45f,v->pos[1],v->pos[2]);
			c.move={fx::F(.25),fx::F(.15),0};
			c.turn=b.turn=b.move={};
			v->asleep=false;
			veh::physPair(c,b);
			if (b.move.x>0 && b.move.y>0 && c.move.y<fx::F(.15)) checks|=64;
			if (out) fprintf(out,"impact %.4f %.4f\n",fx::toFloat(b.move.x),fx::toFloat(b.move.y));
		}
		if (f==490) {
			veh::teleportExact(id,2495.f,-1660.f,z+2.f);
			const float spin[]={0,12,0};
			veh::setTurnSpeed(id,spin,false);
		}
		if (f>490 && f<505 && v->up[2]<.8f && veh::airborne(id)) checks|=128;
		if (f==505) {
			veh::setTurnSpeed(id,zero,false);
			for (int j=0;j<3;++j) {
				v->moveSpeed[j]=0;
				v->right[j]=j==0 ? -1.f : 0;
				v->fwd[j]=j==1 ? 1.f : 0;
				v->up[j]=j==2 ? -1.f : 0;
			}
			veh::teleportExact(id,2495.f,-1660.f,z+.9f);
		}
		if (f>515 && v->up[2]<-.8f && v->bodySupported && !veh::airborne(id)) checks|=256;
		if (out && f%10==0) fprintf(out,"%d z=%.3f up=%.3f contact=%d air=%d checks=%d\n",
			f,v->pos[2],v->up[2],v->numContact,veh::airborne(id),checks);
	}
	if (f==540 && out) {
		fprintf(out,"stunt3 checks=%d jump=%.3f heap=%d\n",checks,peak-z,mem::check());
		fclose(out);
		out=nullptr;
	}
}
#endif

#ifdef SANOPENDREAS_HYDRAULICTEST
static void hydraulicTest(int f) {
	static int id=-1,checks;
	static float z,peak;
	static FILE* out;
	if (f==1) cutscene::stop();
	if (f==90) player::teleport(2495.f,-1664.f,13.f,0.f);
	if (f==180) {
		out=fopen("fat:/hydro.txt","w");
		id=veh::spawn(vehdata::findModel(412),player::g.x,player::g.y+4,player::g.z+1,0.f,0);
	}
	if (f>=220 && f<270 && id>=0 && player::vehicleId()!=id) player::enterVehicleNow(id);
	auto* v=veh::get(id);
	if (v && f>=300 && f<600) {
		auto& c=veh::g_cars[id];
		if (player::vehicleId()==id && v->mods.hydraulics()) checks|=1;
		const int phase=(f-300)/30;
		static constexpr unsigned buttons[]={KEY_UP,KEY_DOWN,KEY_LEFT,KEY_RIGHT,KEY_UP|KEY_LEFT,0,KEY_R,0,0,0};
		static constexpr int expected[]={5,10,3,12,1,0,15,0};
		if (f%30==0) input::debugHold(buttons[phase] ? KEY_L|buttons[phase] : 0);
		if (f==480) z=peak=v->pos[2];
		if (phase==6) peak=fmaxf(peak,v->pos[2]);
		if (f%30==24 && phase<8) {
			if ((c.hydraulicState&15)==expected[phase] && !v->horn && !v->handbrake && !c.pad.steer &&
			    !c.pad.accel && !c.pad.brake) checks|=2<<phase;
			if (out) fprintf(out,"%d mask=%d up=%.3f front=%.3f right=%.3f z=%.3f horn=%d\n",
			    f,c.hydraulicState&15,v->up[2],v->fwd[2],v->right[2],v->pos[2],v->horn);
		}
		if (f==540) {
			if (peak-z>.08f) checks|=512;
			skid::clear();
			v->mods.forceSkids=true;
			input::debugHold(KEY_A);
		}
		if (f==566) {
			for (int i=0;i<skid::MAX_MARKS;++i) {
				const auto& m=skid::marks()[i];
				if (m.state!=skid::INACTIVE && int(m.id/4)==id && m.numParts) checks|=1024;
			}
			v->mods.forceSkids=false;
			input::debugHold(0);
		}
	}
	if (f==600 && out) {
		fprintf(out,"hydro1 checks=%d hop=%.3f heap=%d\n",checks,peak-z,mem::check());
		fclose(out);
		out=nullptr;
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SKIDTEST)
static void skidTest(int f) {
	static int id = -1;
	static float turnSkid, turnSpeed;
	static bool driving;
	if (f == 600) {
		player::respawn();
		id = veh::spawn(vehdata::findModel(492), player::g.x, player::g.y + 6.0f, player::g.z + 1.0f, 1.5708f, 0);
		veh::setDriver(id, true);
	}
	if (f == 625) player::enterVehicleNow(id);
	if (f == 700) input::debugHold(KEY_UP);
	if (f == 710) input::debugHold(KEY_UP | KEY_LEFT);
	if (f == 720) {
		const veh::Vehicle* v = veh::get(id);
		driving = player::vehicleId() == id;
		turnSkid = v ? v->skid : -1.0f;
		turnSpeed = v ? v->speedFwd * 180.0f : 0.0f;
	}
	if (f == 730) input::debugHold(KEY_UP);
	if (f == 740) {
		const veh::Vehicle* v = veh::get(id);
		FILE* out = fopen("fat:/sanopendreas_skidtest.txt", "w");
		if (out) {
			fprintf(out, "turn driving=%d speed=%.1f skid=%.2f\n", driving, turnSpeed, turnSkid);
			fprintf(out, "straight driving=%d speed=%.1f skid=%.2f\n", player::vehicleId() == id,
			        v ? v->speedFwd * 180.0f : 0.0f, v ? v->skid : -1.0f);
			fclose(out);
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_WORLDTEST)
static void worldTest(int f) {
	static FILE* out;
	static void* pressure;
	if (f == 1) cutscene::stop();
	if (f == 600) {
		out = fopen("fat:/sanopendreas_worldtest.txt", "w");
		player::g.x = -2150.0f; player::g.y = 550.0f; player::g.z = 34.5f;
	}
	if (f == 760) {
		player::g.x = 1942.0f; player::g.y = 1073.0f; player::g.z = 10.0f;
	}
	if (f == 880) {
		player::g.x = 2515.0f; player::g.y = 1975.0f; player::g.z = 10.0f;
	}
	if (f == 1018) pressure = mem::alloc(24 * 1024, mem::TAG_TEMP);
	if (f == 1022) player::g.x += 50.0f;
	if (f == 1026 && out) {
		const world::Stats& s = world::stats();
		fprintf(out, "boundary: ready=%u drawn=%u sectors=%u kept=%d pressure=%d\n",
		        s.modelsReady, s.drawn, s.sectors, s.modelsReady >= 30, pressure != nullptr);
	}
	if (f == 1034) { mem::free(pressure); pressure = nullptr; }
	if (f == 1040) {
		player::g.x = -68.5f; player::g.y = 1020.75f; player::g.z = 19.2f;
	}
	if ((f == 700 || (f >= 780 && f <= 1180 && f % 20 == 0)) && out) {
		const world::Stats& s = world::stats();
		char memLine[128];
		mem::summary(memLine, sizeof memLine);
		fprintf(out, "%d %s: sectors=%u inst=%u cand=%u drawn=%u ready=%u loading=%u loads=%lu tex=%u fail=%u lists=%luK %s\n",
		        f, f == 700 ? "SF" : f < 880 ? "LV" : f < 1040 ? "LV north" : "countryside",
		        s.sectors, s.instances, s.candidates, s.drawn,
		        s.modelsReady, s.modelsLoading, (unsigned long)s.loads, s.textures, s.texFailed,
		        (unsigned long)(s.listBytes >> 10), memLine);
		int paths = 0, roads = 0;
		peddata::forNodesNear(player::g.x, player::g.y, 40.0f, [&](int) { paths++; return true; });
		peddata::forRoadNodesNear(player::g.x, player::g.y, 40.0f, [&](int) { roads++; return true; });
		fprintf(out, "  pos=%.1f,%.1f,%.1f path=%d road=%d nearest=%d peds=%u traffic=%u pathUs=%u peak=%u pathLoads=%lu\n",
		        player::g.x, player::g.y, player::g.z, paths, roads,
		        peddata::nearestNode(player::g.x, player::g.y, player::g.z, 40.0f),
		        peds::stats().live, veh::stats().traffic, peddata::stats().pathUs, peddata::stats().pathPeakUs,
		        (unsigned long)peddata::stats().pathLoads);
		if (f == 700 || f == 860 || f == 1020 || f == 1180)
			video::requestCapture(f == 700 ? "fat:/sanopendreas_world_sf.dscr" : f == 860 ? "fat:/sanopendreas_world_lv.dscr" :
			                      f == 1020 ? "fat:/sanopendreas_world_north.dscr" : "fat:/sanopendreas_world_country.dscr");
		if (f == 1180) { fprintf(out, "heapok=%d\n", mem::check()); fclose(out); out = nullptr; }
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_FLICKERTEST)
static void flickerTest(int f) {
	static FILE* out;
	if (f == 1) {
		cutscene::stop();
		if (world::area() != 0) world::setArea(0);
		player::respawn();
	}
	if (f == 100) {
		out = fopen("fat:/sanopendreas_flickertest.txt", "w");
		player::debugSetView(1.5708f, 0.15f);
		input::debugHold(KEY_UP);
	}
	if (f == 800) input::debugHold(0);
#ifdef SANOPENDREAS_GROVESHOT
	if (f == 100) {
		input::debugHold(0);
		player::teleport(2495.0f, -1664.0f, 12.35f, 1.5708f);
		player::debugSetView(1.5708f, 0.15f);
	}
	if (f == 180) video::requestCapture("fat:/sanopendreas_grove_west.dscr");
	if (f == 210) {
		player::teleport(2495.0f, -1664.0f, 12.35f, -1.5708f);
		player::debugSetView(-1.5708f, 0.15f);
	}
	if (f > 210 && f <= 300) player::debugSetView(-1.5708f, 0.15f);
	if (f == 290) video::requestCapture("fat:/sanopendreas_grove_east.dscr");
	if (f == 300 && out) fflush(out);
#endif
	if (out) {
		const world::Stats& s = world::stats();
		fprintf(out, "%d pos=%.1f,%.1f,%.1f sec=%u inst=%u cand=%u drawn=%u budget=%u pops=%lu ready=%u loading=%u lists=%luK free=%luK largest=%luK loads=%lu reloads=%lu evict=%lu polys=%u>%u upd=%lu sector=%lu mdlread=%lu mseek=%lu mdata=%lu parse=%lu texread=%lu tseek=%lu tdata=%lu compile=%lu start=%lu upload=%lu fail=%u:%u:%lu veh=%u:%u:%u:%u peds=%u:%u trafficTry=%lu:%u:%lu:%lu:%lu player=%lu pedus=%lu audio=%lu\n",
		        f, player::g.x, player::g.y, player::g.z, s.sectors, s.instances, s.candidates, s.drawn, s.culledBudget,
		        (unsigned long)s.budgetPops,
		        s.modelsReady, s.modelsLoading, (unsigned long)(s.listBytes >> 10),
		        (unsigned long)((mem::stats(mem::REGION_STREAM).capacity - mem::stats(mem::REGION_STREAM).used) >> 10),
		        (unsigned long)(mem::stats(mem::REGION_STREAM).largestFree >> 10),
		        (unsigned long)s.loads, (unsigned long)s.reloads, (unsigned long)s.evictions,
		        s.polysBefore, s.polysAfter, (unsigned long)s.updateUs, (unsigned long)s.sectorUs,
		        (unsigned long)s.modelReadUs, (unsigned long)s.modelSeekUs, (unsigned long)s.modelDataUs,
		        (unsigned long)s.modelParseUs,
		        (unsigned long)s.texReadUs, (unsigned long)s.texSeekUs, (unsigned long)s.texDataUs,
		        (unsigned long)s.compileUs,
		        (unsigned long)s.startUs, (unsigned long)s.uploadUs,
		        s.compileFailModel, s.compileFailReason, (unsigned long)s.compileFailBytes,
		        veh::stats().active, veh::stats().traffic, veh::stats().spawned, veh::stats().drawn,
		        peds::stats().live, peds::stats().drawn,
		        (unsigned long)veh::stats().trafficAttempts, veh::stats().trafficCandidates,
		        (unsigned long)veh::stats().trafficSpots, (unsigned long)veh::stats().trafficModelMiss,
		        (unsigned long)veh::stats().trafficSpawnFail,
		        timing::sectionUs(timing::SEC_PLAYER), (unsigned long)peds::stats().updateUs,
		        timing::sectionUs(timing::SEC_AUDIO));
		if (f == 850) {
			fclose(out);
			out = nullptr;
			video::requestCapture("fat:/sanopendreas_flickershot.dscr");
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_DETAILTEST)
static void detailTest(int f) {
	static FILE* out;
	struct Sample {
		uint32_t n;
		uint64_t cpu, render, world, scan, fps, polys, drawn;
		uint64_t wires, clutter, poles;
	};
	static Sample sum;
	static const char* const phases[] = { "all", "no-wires", "no-clutter", "no-both", "no-poles", "restored" };
	if (f == 1) {
		cutscene::stop();
#ifdef SANOPENDREAS_DETAILTEST_SF
		player::teleport(-2730.0f, 85.0f, 24.0f, 0.0f);
		player::debugSetView(0.0f, 0.15f);
#else
		player::respawn();
		player::debugSetView(-1.5708f, 0.15f);
#endif
		dbg::opts.clockRate = 0;
	}
	if (f == 120) {
		dbg::opts.worldWires = dbg::opts.worldClutter = dbg::opts.worldPoles = true;
#ifdef SANOPENDREAS_DETAILTEST_SF
		out = fopen("fat:/sanopendreas_detail_sf.txt", "w");
#else
		out = fopen("fat:/sanopendreas_detailtest.txt", "w");
#endif
	}
	if (f == 270) dbg::opts.worldWires = false;
	if (f == 420) { dbg::opts.worldWires = true; dbg::opts.worldClutter = false; }
	if (f == 570) dbg::opts.worldWires = false;
	if (f == 720) dbg::opts.worldPoles = false;
	if (f == 870) dbg::opts.worldWires = dbg::opts.worldClutter = dbg::opts.worldPoles = true;
	if (!out || f < 180 || f > 1010) return;
	const int phase = f < 270 ? 0 : f < 420 ? 1 : f < 570 ? 2 : f < 720 ? 3 : f < 870 ? 4 : 5;
	const int end = 260 + phase * 150;
	if (f >= end - 80 && f <= end) {
		const world::Stats& s = world::stats();
		sum.n++;
		sum.cpu += timing::frameUs();
		sum.render += timing::sectionUs(timing::SEC_3D);
		sum.world += s.drawUs;
		sum.scan += s.scanUs;
		sum.fps += timing::fps();
		sum.polys += s.polysAfter - s.polysBefore;
		sum.drawn += s.drawn;
		sum.wires += s.hiddenWires;
		sum.clutter += s.hiddenClutter;
		sum.poles += s.hiddenPoles;
	}
	if (f == end && sum.n) {
		const world::Stats& s = world::stats();
		fprintf(out, "%s fps=%.1f cpu=%.1f render=%.1f world=%.1f scan=%.1f "
		        "polys=%.1f drawn=%.1f hidden=%.1f/%.1f/%.1f ready=%u lists=%luK tex=%luK "
		        "peds=%u cars=%u pos=%.1f,%.1f heapok=%d\n", phases[phase],
		        (double)sum.fps / sum.n, (double)sum.cpu / sum.n, (double)sum.render / sum.n,
		        (double)sum.world / sum.n, (double)sum.scan / sum.n,
		        (double)sum.polys / sum.n, (double)sum.drawn / sum.n,
		        (double)sum.wires / sum.n, (double)sum.clutter / sum.n, (double)sum.poles / sum.n,
		        s.modelsReady, (unsigned long)(s.listBytes >> 10), (unsigned long)(s.texVram >> 10),
		        peds::stats().live, veh::stats().active, player::g.x, player::g.y, (int)mem::check());
		fflush(out);
		sum = {};
		if (phase == 5) { fclose(out); out = nullptr; }
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_COMBATTEST)
static void combatTest(int f) {
	static FILE* out;
	if (f == 1) cutscene::stop();
	if (f == 110) {
		out = fopen("fat:/sanopendreas_combattest.txt", "w");
		player::giveAllWeapons();
		// 1. Crouch & Combat Roll
		player::giveWeapon(player::WEAPON_M4, 100);
		input::debugHold(KEY_R | KEY_X);
	}
	if (f == 114) {
		if (out) fprintf(out, "crouch: active=%d anim=%s\n", player::isCrouching() ? 1 : 0, cj::animName());
		input::debugHold(0);
	}
	if (f == 118) input::debugHold(KEY_R | KEY_RIGHT | KEY_X);
	if (f == 124) {
		if (out) fprintf(out, "roll: anim=%s spd=%.2f\n", cj::animName(), player::g.speed);
		input::debugHold(0);
		// 2. Sniper Zoom
		player::giveWeapon(player::WEAPON_SNIPERRIFLE, 20);
		player::debugSetView(1.57f, 0.05f);
		input::debugHold(KEY_R);
	}
	if (f == 130) {
		if (out) fprintf(out, "sniper: zoom=%d\n", player::isSniperZoom() ? 1 : 0);
		video::requestCapture("fat:/sanopendreas_combat_sniper.dscr");
	}
	if (f == 134) {
		input::debugHold(0);
		// 3. Fire RPG Rocket downward at the street -> flies & explodes!
		player::giveWeapon(player::WEAPON_RLAUNCHER, 10);
		player::debugSetView(1.57f, 0.55f);
		input::debugHold(KEY_R | KEY_A);
	}
	if (f == 138) {
		if (out) fprintf(out, "rpgLaunch: proj=%d\n", weaponmodel::activeProjectiles());
		input::debugHold(0);
	}
	if (f == 150) {
		if (out) fprintf(out, "rpgImpact: proj=%d blasts=%d\n", weaponmodel::activeProjectiles(), weaponmodel::activeExplosions());
		video::requestCapture("fat:/sanopendreas_combat_rpg.dscr");
	}
	if (f == 156) {
		// 4. Parachute drop from +40m above Grove Street (direct Z lift so fall begins immediately)
		player::giveWeapon(player::WEAPON_PARACHUTE, 1);
		player::g.z += 40.0f;
	}
	if (f == 168) input::debugHold(KEY_A);
	if (f == 178) {
		if (out) fprintf(out, "parachute: active=%d z=%.1f anim=%s spd=%.1f\n",
		                 player::isParachuting() ? 1 : 0, player::g.z, cj::animName(), player::g.speed);
		video::requestCapture("fat:/sanopendreas_combat_para.dscr");
		input::debugHold(0);
	}
	if (f == 184) {
		// 5. Underwater diving + oxygen drain in ocean
		player::teleport(500.0f, -2100.0f, -2.0f, 0.0f);
	}
	if (f == 196) input::debugHold(KEY_A);
	if (f == 228) {
		if (out) {
			fprintf(out, "dive: swim=%d diving=%d z=%.2f breath=%.1f anim=%s heapok=%d\n",
			        player::isSwimming() ? 1 : 0, player::isDiving() ? 1 : 0,
			        player::g.z, player::g.breath, cj::animName(), (int)mem::check());
			fclose(out);
			out = nullptr;
		}
		input::debugHold(0);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_COREGAMEPLAYTEST)
static void coreGameplayTest(int f) {
	static FILE* out;
	if (f == 1) cutscene::stop();
	if (f == 115) {
		out = fopen("fat:/sanopendreas_coretest.txt", "w");
		// 1. Test giveAllWeapons + clean cycling across all slots
		player::giveAllWeapons();
		if (out) fprintf(out, "giveAll: initType=%d loaded=%d\n", player::g.weaponType, weaponmodel::loadedWeapon());
		for (int i = 0; i < 11; i++) {
			player::cycleWeapon(1);
			if (out) fprintf(out, "  slot[%d]: type=%d txd=%s icon=%s total=%d\n",
			                 i, player::g.weaponType,
			                 player::g.weapon.txd ? player::g.weapon.txd : "fist",
			                 player::g.weapon.icon ? player::g.weapon.icon : "fist",
			                 player::g.weapon.total);
		}
		// Equip M4 and fire toward street
		player::giveWeapon(player::WEAPON_M4, 200);
		player::debugSetView(1.57f, 0.15f);
	}
	if (f == 130) input::debugHold(KEY_R | KEY_A);
	if (f == 134) {
		// Orbit camera slightly to the side so both the 3D M4 in CJ's hand and the bullet tracer are clearly visible
		player::debugSetView(0.45f, 0.15f);
	}
	if (f == 135) {
		if (out) fprintf(out, "fire: type=%d loaded=%d tracers=%d\n",
		                 player::g.weaponType, weaponmodel::loadedWeapon(), weaponmodel::activeTracers());
		video::requestCapture("fat:/sanopendreas_core_gun.dscr");
	}
	if (f == 138) {
		input::debugHold(0);
		// 2. Test MISSION PASSED! banner + jingle via SCM VM opcodes
		static const uint8_t k_pass[] = {
			0xE3, 0x01, 0x09, 'M','_','P','A','S','S',0,0, 0x05, 0xF4, 0x01, 0x05, 0x88, 0x13, 0x04, 1, // PRINT_WITH_NUMBER_BIG "M_PASS" 500 5000 1
			0x94, 0x03, 0x04, 1,                                                                       // PLAY_MISSION_PASSED_TUNE 1
			0x4E, 0x00                                                                                 // TERMINATE_THIS_SCRIPT
		};
		scm::Vm vm;
		vm.setHost(&scm_host::host());
		if (vm.openBuffer(k_pass, sizeof k_pass, 128, false) && vm.startThread(0, 0, "pass") >= 0) vm.update(16, 32);
		vm.shutdown();
		if (out) fprintf(out, "missionPassed: banner=%d\n", chud::bannerActive() ? 1 : 0);
	}
	if (f == 150) {
		// 3. Test BUSTED -> nearest police station (Pershing Square LSPD 1553, -1675)
		player::g.money = 1000;
		player::setWantedLevel(2);
		player::bust();
		if (out) fprintf(out, "bustedStart: busted=%d anim=%s banner=%d stars=%d\n",
		                 player::isBusted() ? 1 : 0, cj::animName(), chud::bannerActive() ? 1 : 0, player::g.wantedLevel);
	}
	if (f == 255) {
		if (out) fprintf(out, "bustedEnd: pos=%.1f,%.1f,%.1f money=%d stars=%d wep=%d\n",
		                 player::g.x, player::g.y, player::g.z, player::g.money,
		                 player::g.wantedLevel, player::g.weaponType);
		// 4. Test WASTED -> nearest hospital (All Saints General 1178, -1324)
		player::g.health = 0.0f;
	}
	if (f == 265) {
		if (out) fprintf(out, "wastedStart: hp=%.0f anim=%s banner=%d\n",
		                 player::g.health, cj::animName(), chud::bannerActive() ? 1 : 0);
	}
	if (f == 365) {
		if (out) {
			fprintf(out, "wastedEnd: pos=%.1f,%.1f,%.1f hp=%.0f money=%d heapok=%d\n",
			        player::g.x, player::g.y, player::g.z, player::g.health, player::g.money, (int)mem::check());
			fclose(out);
			out = nullptr;
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SWIMSAVETEST)
static void swimSaveTest(int f) {
	static FILE* out;
	if (f == 1) cutscene::stop();
	if (f == 130) {
		out = fopen("fat:/sanopendreas_swimsavetest.txt", "w");
		// 1. Test Save/Load v3 round-trip
		player::g.money = 12345;
		player::g.armour = 75.0f;
		player::setClock(15, 42);
		player::giveWeapon(player::WEAPON_PISTOL, 34);
		const bool wrote = missions::saveNow();
		save::Progress p{};
		const save::ReadStatus st = save::read(p);
		if (out) {
			fprintf(out, "save: wrote=%d read=%d hasState=%d pos=%.2f,%.2f,%.2f clock=%u:%02u hp=%u arm=%u wep=%d/%d money=%ld\n",
			        wrote ? 1 : 0, (int)st, p.hasState ? 1 : 0, p.x, p.y, p.z,
			        p.clockH, p.clockM, p.health, p.armour, p.weaponType, p.weaponAmmo, (long)p.money);
		}
		// 2. Teleport CJ into the ocean off Santa Maria Beach (500, -2100, water z=0) to test swimming!
		player::teleport(500.0f, -2100.0f, -2.0f, 0.0f);
		player::debugSetView(0.0f, 0.35f);
	}
	if (f == 180) input::debugHold(KEY_UP);
	if (f == 195 || f == 225) {
		if (out)
			fprintf(out, "swim f=%d pos=%.2f,%.2f,%.2f anim=%s spd=%.2f breath=%.1f heapok=%d\n",
			        f, player::g.x, player::g.y, player::g.z, cj::animName(),
			        player::g.speed, player::g.breath, (int)mem::check());
	}
	if (f == 230) {
		input::debugHold(0);
		if (out) { fclose(out); out = nullptr; }
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_AMMUTEST)
// Post-Ryder save. Enter Market through its exterior trigger and use the DS menu.
static void ammuTest(int f) {
	if (f==1) cutscene::stop();
	if (f<110 || f>800) return;
	static int inside;
	const auto& vm=scm_host::vm();
	const auto& r=vm.ammu();
	if (f==110) {
		player::teleport(1368.35f,-1279.06f,12.55f,0);
		player::g.money=500;
	}
	if (world::area() && !entryexits::busy()) {
		++inside;
		if (inside==35 && r.model) player::teleport(r.counter[0],r.counter[1],r.counter[2],3.14159f);
		if (inside==105 || inside==145) input::debugHold(KEY_Y);
		if (inside==165) input::debugHold(KEY_RIGHT);
		if (inside==180) input::debugHold(KEY_LEFT);
		if (inside==195) input::debugHold(KEY_A);
		if (inside==225) input::debugHold(KEY_B);
		if (inside==108 || inside==148 || inside==168 || inside==183 || inside==198 || inside==228)
			input::debugHold(0);
		if (inside==245) player::teleport(286.149f,-41.5444f,1000.57f,0);
	}
	if (f%10==0) {
		if (FILE* out=fopen("fat:/sanopendreas_ammu.txt",f==110 ? "w" : "a")) {
			float x=0,y=0,z=0;
			if (r.actor) scm_host::host().getCharPos(r.actor,x,y,z);
			fprintf(out,"%d room=%d age=%d model=%d actor=%d menu=%d page=%d cash=%ld count=%d heap=%d pos=%.2f,%.2f,%.2f cam=%.2f,%.2f clerk=%.2f,%.2f,%.2f\n",
			        f,world::area(),inside,r.model,r.actor,r.panel,r.page,long(player::g.money),
			        player::weaponAmmo(player::WEAPON_PISTOL),mem::check(),player::g.x,player::g.y,player::g.z,
			        player::camYaw(),player::camDist(),x,y,z);
			fclose(out);
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_DININGTEST)
// Post-Ryder QUICKTEST profile. Exercise exterior doors and normal menu controls.
static void diningTest(int f) {
	if (f==1) cutscene::stop();
	if (f<110 || f>1800) return;
	static constexpr float doors[][3]={{2105.32f,-1806.49f,12.694f},{2419.95f,-1509.8f,23.16f},{811.98f,-1616.02f,12.62f}};
	static constexpr float exits[][3]={{372.35f,-133.55f,1000.45f},{365.67f,-11.61f,1000.87f},{363.11f,-74.88f,1000.55f}};
	static int branch,inside,launch=110;
	if (branch>=3) return;
	const auto& r=scm_host::vm().dining();
	if (f==launch) {
		const auto& d=doors[branch];
		player::teleport(d[0],d[1],d[2],0);
		player::g.health=40;
		player::g.fitness.hoursHungry=40;
	}
	if (world::area() && !entryexits::busy()) {
		++inside;
		if (inside==35 && r.model) player::teleport(r.counter[0],r.counter[1],r.counter[2],0);
		if (inside==105 || inside==145) input::debugHold(KEY_Y);
		if (inside==160) input::debugHold(KEY_DOWN);
		if (inside==175) input::debugHold(KEY_A);
		if (inside==210) input::debugHold(KEY_B);
		if (inside==108 || inside==148 || inside==163 || inside==178 || inside==213) input::debugHold(0);
		if (inside==235) {
			const auto& d=exits[branch];
			player::teleport(d[0],d[1],d[2],0);
		}
	}
	if (f%20==10) {
		if (FILE* out=fopen("fat:/sanopendreas_dining.txt",f==110 ? "w" : "a")) {
			const auto& g=player::g;
			fprintf(out,"%d room=%d age=%d x=%.1f y=%.1f z=%.1f model=%d actor=%d menu=%d meals=%u cash=%ld hp=%d fat=%d hunger=%d heap=%d\n",
			        f,world::area(),inside,g.x,g.y,g.z,r.model,r.actor,r.panel,unsigned(r.meals),long(g.money),
			        int(g.health),int(g.fat),g.fitness.hoursHungry,mem::check());
			fclose(out);
		}
	}
	if (inside && !world::area() && !entryexits::busy()) { ++branch; launch=f+60; inside=0; }
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_GYMTEST)
// Isolated post-Ryder profile. Use the normal exterior door and Y input.
static void gymTest(int f) {
	if (f==1) cutscene::stop();
	if (f==110) player::teleport(2229.63f,-1721.63f,12.65f,0.f);
	static int inside;
	if (world::area()==5 && !entryexits::busy()) {
		++inside;
		if (inside==25) player::teleport(767.15f,4.83f,999.72f,0.f);
		if (inside>45 && inside<1100) input::debugHold(inside%12<2 ? KEY_Y : 0);
		else input::debugHold(0);
	}
	if (f<100 || f>1500 || f%25) return;
	if (FILE* out=fopen("fat:/sanopendreas_gym.txt",f==100 ? "w" : "a")) {
		const auto& g=player::g;
		fprintf(out,"%d area=%d pos=%.1f,%.1f,%.1f %s %s muscle=%.1f stamina=%.1f learned=%u heap=%d models=%d,%d,%d,%d\n",
		        f,world::area(),g.x,g.y,g.z,missions::title(),missions::instruction(),g.muscle,g.fitness.stamina,
		        unsigned(scm_host::vm().learnedStyles()),mem::check(),world::scriptModel(-26),
		        world::scriptModel(-27),world::scriptModel(-28),world::scriptModel(-29));
		fclose(out);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_HOUSETEST)
static void houseTest(int frame) {
	static int entered,press,arrival;
	static bool waited;
	if (frame==1) { cutscene::stop(); cutscene::setEnabled(false); }
	if (frame==65) player::teleport(2495.33f,-1686.f,13.78f,3.14f);
	if (frame==115) player::teleport(2495.33f,-1690.75f,13.78f,3.14f);
	if (frame<116 || arrival) return;
	if (!entered && !entryexits::busy() && world::area()==3 && player::canStartMission()) entered=frame;
	if (!press && ((entered && frame>=entered+60) || frame==600)) {
		waited=entered && world::area()==3 && !missions::active();
		press=frame;
		input::debugHold(KEY_Y);
	}
	if (press && frame==press+2) input::debugHold(0);
	if (frame%60==0 || frame==entered || frame==press) {
		if (auto* f=fopen("fat:/house.txt",frame==120 ? "w" : "a")) {
			fprintf(f,"%d area=%d xyz=%.1f,%.1f,%.1f busy=%d entry=%d %s\n",frame,world::area(),
			        player::g.x,player::g.y,player::g.z,missions::busy(),entryexits::busy(),missions::instruction());
			fclose(f);
		}
	}
	if (frame<950 && (!press || !missions::active() || missions::busy())) return;
	arrival=frame;
	int bikes=0;
	for (int i=0;i<veh::MAX;++i) {
		const auto* v=veh::get(i);
		if (v && v->modelId==481 && v->scriptOwned && veh::placed(i)) ++bikes;
	}
	if (auto* f=fopen("fat:/house.txt","a")) {
		fprintf(f,"entered=%d Y=%d arrival=%d area=%d bikes=%d hp=%.1f heap=%d houseOK=%d\n",
		        entered,press,arrival,world::area(),bikes,player::g.health,mem::check(),
		        waited && !world::area() && entryexits::playerEntry()<0 && bikes==1 &&
		        fabsf(player::g.x-970.f)<3.f && missions::active() && !missions::busy());
		fclose(f);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_CAMPAIGNTEST)
// Isolated post-Smoke autosave. Exercise the normal marker, never force an IP.
static void campaignTest(int f) {
	if (f < 60 || f > 2200) return;
	if (cutscene::active() && cutscene::elapsed() >= 45) cutscene::stop();
	static int last = -1, since, attempts, reloads;
	const int stage = missions::objective();
	const int state = missions::completed() * 10 + stage;
	auto& vm = scm_host::vm();
	auto& host = scm_host::host();
	const int car = vm.globalInt(0x224);
	if (last != state || f % 90 == 0) {
		if (FILE* out = fopen("fat:/sanopendreas_campaign.txt", f == 60 ? "w" : "a")) {
			fprintf(out, "f=%d state=%d control=%d cash=%d respect=%u car=%d rider=%d threads=%u heap=%d unknown=%lu reloads=%d area=%d fade=%d xyz=%.1f,%.1f,%.1f %s\n",
			        f, state, scm_host::controlOn(), player::g.money, player::g.missionRespect,
			        host.doesCarExist(1), host.doesCharExist(100), vm.stats().activeThreads,
			        (int)mem::check(), (unsigned long)vm.stats().unknownOpcodes, reloads, world::area(),
			        player::g.highFade, player::g.x, player::g.y, player::g.z, missions::instruction());
			fclose(out);
		}
	}
	if (state != last) { last = state; since = f; }
	const int age = f - since;
	if (state == 20 && age % 30 == 0) player::teleport(2459.55f, -1687.75f, 13.5f, 0);
	if (state == 22 && age == 45) {
		++attempts;
		if (attempts == 1) { host.deleteCar(car); return; }
		if (attempts == 2) { missions::loadSlot(0); return; }
	}
	if ((state == 22 || state == 26) && age >= 50) host.warpPlayerIntoCar(car);
	if ((state == 23 && age == 120) || (state == 27 && age == 10)) {
		const int id = player::vehicleId();
		if (const auto* v = veh::get(id))
			veh::positionCutscene(id, state == 23 ? 2077.84f : 2473.88f, state == 23 ? -1792.59f : -1692.81f,
			                      13.4f, v->right, v->fwd, v->up);
	}
	// Revisit the same chair in free roam after two reloads.
	const bool revisit = state == 30 && reloads == 2 && age >= 90;
	if (state == 24 || state == 25 || revisit) {
		static int insideFrames;
		const bool hair = state == 24 || revisit;
		if (age == (revisit ? 90 : 12)) {
			insideFrames = 0;
			if (hair) player::teleport(2070.86f, -1793.84f, 12.66f, 0);
			else player::teleport(2105.32f, -1806.49f, 12.69f, 0);
		}
		if (world::area() == (hair ? 2 : 5) && !entryexits::busy()) {
			++insideFrames;
			const float x = hair ? 411.63f : 372.35f, z = hair ? 1000.8f : 1000.45f;
			if (insideFrames == 20) player::teleport(hair ? 413.64f : 372.f, hair ? -19.94f : -120.1f, z, 0);
			if (hair && (insideFrames==45 || insideFrames==60)) {
				if (FILE* out=fopen("fat:/sanopendreas_campaign.txt","a")) {
					const auto& visit=vm.barber();
					fprintf(out,"BARB state=%d frame=%d actor=%d served=%d cash=%d fade=%d control=%d heap=%d\n",
					        state,insideFrames,visit.actor,visit.served,player::g.money,player::g.highFade,
					        scm_host::controlOn(),(int)mem::check());
					fclose(out);
				}
			}
			if (insideFrames == 50) input::debugHold(KEY_Y);
			if (insideFrames == 53) input::debugHold(0);
			if (insideFrames == 75) player::teleport(x, hair ? -23.33f : -133.55f, z, 0);
		}
	}
	if (state == 30 && reloads < 2 && age % 30 == 15 && missions::loadSlot(0)) ++reloads;
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_RYDERTEST)
// Isolate mission startup from campaign progression in a clean QUICKTEST profile.
static void ryderTest(int f) {
	if (f == 1) cutscene::stop();
	static int tid = -1;
	const bool skip = f > 100 && cutscene::active() && cutscene::elapsed() >= 45;
	if (!skip && (f < 100 || f > 600 || (f > 108 && f % 5))) return;
	scm::Vm& vm = scm_host::vm();
	if (f == 100) {
		tid = vm.startMission(12);
		// INITIAL sets these globals before INTRO2 in a new campaign.
		// Keep this fixture out of release gameplay and saved slots.
		if (tid >= 0) {
			vm.setGlobalInt(0x0c, 1);
			vm.setGlobalFloat(0x238, 2473.53f);
			vm.setGlobalFloat(0x23c, -1690.21f);
			vm.setGlobalFloat(0x240, 13.f);
		}
	}
	const scm::Thread* t = tid >= 0 ? vm.thread(tid) : nullptr;
	const int car = vm.globalInt(0x224), ped = vm.globalInt(0x210);
	FILE* out = fopen("fat:/sanopendreas_ryder.txt", f == 100 ? "w" : "a");
	if (!out) return;
	// Observe the passenger side before putting CJ in the driver seat.
	if (f == 140) player::teleport(2475.8f, -1693.0f, 13.5f, 0.55f);
	if (f == 320) scm_host::host().warpPlayerIntoCar(car);
	if (f == 440) scm_host::host().taskLeaveCar(ped, car);
	// Expire a second entry during opening, then reuse the released seat.
	if (f == 510) scm_host::host().taskEnterPassenger(ped, car, 700, 0);
	if (f == 560) scm_host::host().warpPassenger(ped, car, 0);
	char trace[112];
	scm_host::passengerTrace(ped, trace, sizeof trace);
	fputs(trace, out);
	fprintf(out, "passengersDrawn=%u cj=%d rider=%d scene=%lu area=%d ", peds::stats().passengers,
	        scm_host::host().isPlayerInCar(car),
	        scm_host::host().charInCar(ped, car), (unsigned long)cutscene::total(), world::area());
	if (skip) cutscene::stop();
	fprintf(out, "frame=%d tid=%d active=%d fault=%d offset=%lu locals=%lu slot90=%.2f "
	             "car=%d dead=%d ped=%d dead=%d ops=%lu unknown=%lu heap=%d\n",
	        f, tid, t && t->active, t && t->faulted, t ? (unsigned long)(t->ip - t->baseIp) : 0ul,
	        t ? (unsigned long)t->localCount : 0ul, t && t->localCount > 90 ? t->locals[90].f : 0.f,
	        car, scm_host::host().isCarDead(car), ped, scm_host::host().isCharDead(ped),
	        (unsigned long)vm.stats().commandsExecuted, (unsigned long)vm.stats().unknownOpcodes,
	        (int)mem::check());
	fclose(out);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMLOADTEST)
// Read-only fixtures in an isolated SD profile. Slot 8 duplicates the
// autosave. Slot 7 has a different set of globals and house access.
static void scmLoadTest(int f) {
	if (f != 30 && f != 60 && f != 90 && f != 120) return;
	const int slot = f == 30 ? 0 : f == 60 ? 7 : 8;
	const bool loaded = !slot || missions::loadSlot(slot);
	const scm::Vm& vm = scm_host::vm();
	FILE* out = fopen("fat:/sanopendreas_scmload.txt", f == 30 ? "w" : "a");
	if (!out) return;
	fprintf(out, "slot=%d ok=%d passed=%u house=%d cash=%d pos=%.2f,%.2f,%.2f clock=%u:%02u "
	             "globals=%ld,%ld,%ld threads=%u heap=%d\n",
	        slot, loaded, missions::completed(), missions::entryAllowed("carls", 0, 0),
	        player::g.money, player::g.x, player::g.y, player::g.z, player::g_clockH, player::g_clockM,
	        (long)vm.globalInt(0x664), (long)vm.globalInt(0x720), (long)vm.globalInt(0x724),
	        vm.stats().activeThreads, (int)mem::check());
	fclose(out);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMCAUSETEST)
static void scmCauseTest(int frame) {
	if (frame == 1) cutscene::stop();
	auto& h = scm_host::host();
	auto& damage = scm_host::vm().damage;
	using scm::Parent;
	static int car;
	if (frame == 35) car = h.createCar(492, player::g.x + 3.f, player::g.y, player::g.z + 1.f);
	if (frame != 85) return;
	auto* f = fopen("fat:/scmcause.txt", "w");
	if (!f) return;
	float x, y, z;
	if (h.getCarPos(car, x, y, z)) {
		const float a[] = {x - 2, y, z}, b[] = {x + 2, y, z};
		using R = scm::EntityRules;
		h.setCarRules(car, R::Proofs, R::Bullet | R::Melee | R::Explosion | R::Fire);
		const int hp = h.getCarHealth(car);
		veh::bulletHit(a, b, 20, player::WEAPON_PISTOL);
		veh::bulletHit(a, b, 20, player::WEAPON_UNARMED);
		veh::explosion(x, y, z, 2.f, 1.f);
		fprintf(f, "protected=%d ", hp == h.getCarHealth(car));
		h.setCarHealth(car, 200);
		fprintf(f, "fireproof=%d ", !h.carInfo(car).burning);
		h.setCarRules(car, R::Proofs, R::Bullet);
		fprintf(f, "burning=%d ", h.carInfo(car).burning);
		h.setCarHealth(car, hp);
		veh::bulletHit(a, b, 20, player::WEAPON_UNARMED);
		fprintf(f, "melee=%d\n", h.getCarHealth(car) < hp);
		h.fixCar(car);
		h.setCarHeading(car,0);
		h.setCarLock(car,scm::CarAccess::Unlocked);
		h.setCarRules(car,R::Proofs,0);
		auto punch=[&]() {
			return peds::meleeHit(x-1.6f,y,z-.85f,-1.5707963f,1.35f,player::WEAPON_UNARMED,0,0);
		};
		damage.remove(Parent::Car,car);
		h.setCarRules(car,R::Invulnerable,R::Invulnerable);
		const bool contact=punch();
		const bool denied=h.getCarHealth(car)==1000 && !damage.matchesCause(Parent::Car,car,0);
		h.setCarRules(car,R::Invulnerable|R::OnlyPlayer|R::HideDamage,R::OnlyPlayer|R::HideDamage);
		veh::explosion(x,y,z,2.f,1.f,false);
		const bool playerOnly=h.getCarHealth(car)==1000 && !damage.matchesCause(Parent::Car,car,scm::Blast);
		for (int i=0;i<5;++i) punch();
		const bool hidden=h.getCarHealth(car)<1000 && !h.carVisiblyDamaged(car);
		const bool fist=damage.matchesCause(Parent::Car,car,0) && damage.matchesCause(Parent::Car,car,scm::AnyMelee) &&
		                damage.matchesCause(Parent::Car,car,scm::AnyWeapon) && damage.matches(Parent::Car,car,Parent::Char,1);
		h.setCarRules(car,R::HideDamage,0);
		punch();
		const bool fresh=!h.carVisiblyDamaged(car);
		for (int i=0;i<4;++i) punch();
		const bool panel=h.carVisiblyDamaged(car);
		h.setCarRules(car,R::HideDamage,R::HideDamage);
		const bool preserved=h.carVisiblyDamaged(car);
		h.fixCar(car);
		h.changeCarPart(car,false,2,scm::PartAction::Remove,false);
		const bool noDebris=!h.carVisiblyDamaged(car);
		fprintf(f,"contact=%d denied=%d only=%d hidden=%d fist=%d fresh=%d panel=%d preserved=%d parts=%d\n",
		        contact,denied,playerOnly,hidden,fist,fresh,panel,preserved,noDebris);
		h.setCarRules(car,R::OnlyPlayer|R::HideDamage,0);
		veh::bulletHit(a, b, 20, player::WEAPON_PISTOL);
		player::takeDamage(1.f, -1, player::WEAPON_UNARMED);
		fprintf(f, "hp=%d type=%d source=%d unarmed=%d\n", h.getCarHealth(car),
		        damage.matchesCause(Parent::Car, car, player::WEAPON_PISTOL),
		        damage.matches(Parent::Car, car, Parent::Char, 1),
		        damage.matchesCause(Parent::Char, 1, player::WEAPON_UNARMED));
		veh::explosion(x, y, z, 2.f, 1.f);
		fprintf(f, "previous=%d blast=%d\n", damage.matchesCause(Parent::Car, car, player::WEAPON_PISTOL),
		        damage.matchesCause(Parent::Car, car, scm::Blast));
		h.deleteCar(car);
		fprintf(f, "deleted=%d heap=%d\n", damage.matchesCause(Parent::Car, car, scm::Blast), mem::check());
	}
	fclose(f);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMSEATSTEST)
static void scmSeatsTest(int frame) {
	auto& h=scm_host::host();
	const auto& g=player::g;
	static int car,actor,capacity,reserved,seated,moved,exiting,freeAfter;
	static int other,driver;
	static bool sliding,locked,swapped,bailout,recovered,flee,ran;
	static float sx,sy;
	if (frame==1) cutscene::stop();
	if (frame==25) car=h.createCar(492,g.x+4,g.y,g.z+1);
	if (frame==60) {
		capacity=h.passengerCapacity(car);
		actor=h.createChar(4,0,g.x+1,g.y,g.z); // use a resident model to exercise the exit clips
		h.taskEnterPassenger(actor,car,-1,1);
		reserved=actor>0 && h.carUsing(actor)==car && !h.seatFree(car,1) &&
		         !h.seatOccupant(car,1) && !h.passengerCount(car);
		h.warpPassenger(actor,car,1);
		seated=h.seatOccupant(car,1)==actor && h.passengerCount(car)==1;
		h.shuffleSeat(actor,car);
		sliding=h.shuffling(actor) && !h.seatFree(car,1) && !h.seatFree(car,2);
		other=h.createChar(4,-1,g.x+2,g.y,g.z);
		h.warpPassenger(other,car,2);
		locked=!h.carUsing(other);
	}
	if (frame==90) {
		moved=h.seatFree(car,1) && h.seatOccupant(car,2)==actor && h.passengerCount(car)==1;
		h.warpPassenger(other,car,1);
		h.everyoneLeave(car);
		exiting=h.passengerBusy(actor) && h.passengerBusy(other) && !h.seatFree(car,2);
	}
	if (frame==180) {
		freeAfter=h.seatFree(car,2) && !h.passengerCount(car) && !h.carUsing(actor) && !h.carUsing(other);
		h.taskEnterDriver(other,car,-1,true);
		float x,y,z;
		h.getCarPos(car,x,y,z);
		h.setCharPos(actor,x-2,y,g.z);
		h.boardCar(actor,car,9000,-2,6);
	}
	if (frame==300) {
		driver=h.driverOf(car);
		swapped=driver==actor && !h.carUsing(other);
		const int id=h.occupiedVehicleSlot(actor);
		if (auto* v=veh::get(id)) {
			v->speedFwd=.2f;
			v->moveSpeed[1]=.2f;
			h.taskBailout(actor,car);
			bailout=!h.carUsing(actor) && h.recoveryTask(actor)==0x0622;
		}
	}
	// The left rollout and get-up alone span 180 animation ticks. Poll the
	// actual task so the next warp cannot interrupt a successful recovery.
	static int recoveryFrame;
	if (frame>300 && !recoveryFrame && bailout && !h.recoveryTask(actor)) recoveryFrame=frame;
	if (frame==535) {
		recovered=recoveryFrame>300 && h.doesCharExist(actor) && !h.isCharDead(actor);
		h.warpPassenger(actor,car,0);
		float z;
		h.getCarPos(car,sx,sy,z);
		h.leaveAndFlee(actor,car,sx,sy+12,g.z);
		flee=h.walkActive(actor,0x05CF) && h.passengerBusy(actor);
	}
	if (frame!=680) return;
	float px,py,pz;
	ran=h.getCharPos(actor,px,py,pz) && !h.carUsing(actor) && py>sy+2;
	auto* f=fopen("fat:/scmseats.txt","w");
	if (!f) return;
	fprintf(f,"car=%d actor=%d capacity=%d reserved=%d seated=%d moved=%d exiting=%d free=%d heap=%d\n",
	        car,actor,capacity,reserved,seated,moved,exiting,freeAfter,mem::check());
	fprintf(f,"slide=%d locked=%d swapped=%d driver=%d bailout=%d recovered=%d flee=%d ran=%d recoveryFrame=%d\n",
	        sliding,locked,swapped,driver,bailout,recovered,flee,ran,recoveryFrame);
	fclose(f);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMRCFXTEST)
static void scmRcFxTest(int frame) {
	auto& h=scm_host::host();
	const auto& g=player::g;
	static int car,pending,active,removed,returned;
	static float x,y;
	if (frame==1) cutscene::stop();
	if (frame==20) {
		x=g.x; y=g.y;
		car=h.createCar(441,x+4,y,g.z+1);
		h.takeRemote(car,true);
		pending=car>0 && h.remoteCar()==car;
	}
	if (frame==80) {
		active=h.playerRemote() && h.remoteCar()==car;
		h.endRemote();
		removed=!h.doesCarExist(car) && !h.remoteCar();
		returned=fabsf(g.x-x)<0.1f && fabsf(g.y-y)<0.1f;
	}
	if (frame!=120) return;
	auto* f=fopen("fat:/scmrcfx.txt","w");
	if (!f) return;
	fprintf(f,"car=%d pending=%d active=%d removed=%d returned=%d heap=%d\n",
	        car,pending,active,removed,returned,mem::check());
	fclose(f);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMCOMBATTEST)
static void scmCombatTest(int frame) {
	auto& h=scm_host::host();
	static int actor, aimed, shots, expired, cleared, reused;
	const auto& g=player::g;
	if (frame==1) cutscene::stop();
	if (frame==20) {
		actor=h.createChar(4,7,g.x+3,g.y,g.z);
		h.giveCharWeapon(actor,22,10);
		if (auto* c=h.actorCombat(actor)) c->rate=scm::Combat::percent(100);
		h.taskAim(actor,1,-1);
	}
	if (frame==40) {
		aimed=h.walkActive(actor,0x0635) && !h.shooting(actor) && h.getCharWeaponAmmo(actor,22)==10;
		h.taskShootPoint(actor,g.x+5,g.y+3,g.z+1,600);
	}
	if (frame==100) {
		shots=10-h.getCharWeaponAmmo(actor,22);
		expired=!h.walkActive(actor,0x0668);
		h.taskAim(actor,1,-1);
		h.taskClear(actor);
		cleared=!h.walkActive(actor,0x0635);
		const int target=h.createChar(4,7,g.x-3,g.y,g.z);
		h.taskAim(actor,target,-1);
		h.deleteChar(target);
		reused=target>0 && h.createChar(4,7,g.x-4,g.y,g.z)==target;
	}
	if (frame!=120) return;
	auto* f=fopen("fat:/scmcombat.txt","w");
	if (!f) return;
	fprintf(f,"actor=%d aimed=%d shots=%d expired=%d cleared=%d reuseSafe=%d heap=%d\n",actor,aimed,shots,expired,
	        cleared,reused && !h.walkActive(actor,0x0635),mem::check());
	fclose(f);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMSWIMTEST)
static void scmWaterTest(int f) {
	using R=scm::EntityRules;
	if (f==1) cutscene::stop();
	if (f<20 || f>375) return;
	auto& h=scm_host::host();
	static int boat,car,ped,checks;
	static float x,y,z,move,held,depth;
	if (f==20) {
		boat=h.createCar(430,500,-2600,0);
		h.boatCruise(boat,14);
		h.boatGoto(boat,520,-2510,0);
		h.boatAnchor(boat,true);
		h.requestAnimation("swim");
	}
	if (f==70) h.getCarPos(boat,x,y,z);
	if (f==100) {
		float a,b,c;
		if (h.getCarPos(boat,a,b,c)) {
			held=hypotf(a-x,b-y);
			if (held<.01f) checks|=1;
		}
		h.boatAnchor(boat,false);
	}
	if (f==155) {
		float a,b,c;
		if (h.getCarPos(boat,a,b,c)) {
			move=hypotf(a-x,b-y);
			if (a>x && b>y && move>1) checks|=2;
		}
		h.boatStop(boat);
		h.deleteCar(boat);
		player::teleport(500,-2600,-1.25f,0,true);
	}
	if (f==200) {
		car=h.createCar(492,503,-2600,1);
		ped=h.createChar(4,7,505,-2600,-.3f);
		h.setCharPos(ped,505,-2600,-.3f);
		if (h.charInWater(ped) && !h.charSwimming(ped)) checks|=4;
		h.setCharPos(ped,505,-2600,-2.f);
		if (h.charSwimming(ped) && h.swimState(ped)==4) checks|=8;
		h.setCharPos(ped,505,-2600,-1.15f);
		h.setCarRules(car,R::Watertight,R::Watertight);
	}
	if (f==250) {
		if (h.charSwimming(1)) checks|=16;
		if (h.animationLoaded("swim")) checks|=32;
		h.setCarExact(car,503,-2600,-2.f);
		h.warpPassenger(ped,car,0);
	}
	if (f==280) {
		if (h.carInWater(car)) checks|=64;
		if (h.passengerCar(ped)==car && car && !h.charInWater(ped)) checks|=128;
		h.setCarRules(car,R::Watertight,0);
		if (h.charInWater(ped)) checks|=256;
	}
	if (f==375) {
		if (!h.passengerCar(ped) && h.charSwimming(ped) && (checks&128)) checks|=512;
		h.getCharPos(ped,x,y,depth);
		if (h.animationCommand(ped,0x062E,nullptr,0x07E1)==1) checks|=1024;
		if (auto* out=fopen("fat:/scmswim.txt","w")) {
			fprintf(out,"water2 checks=%d held=%d moved=%d ped=%d car=%d seat=%d z=%d heap=%d\n",
			        checks,int(held*100),int(move*100),ped,car,h.passengerCar(ped),int(depth*100),mem::check());
			fclose(out);
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMRAILBOATTEST)
static void scmRailBoatTest(int frame) {
	auto& h=scm_host::host();
	static int t,b,coach,last,allowed,locked;
	static float x,y,z,tx,ty,tz,held;
	if (frame==1) cutscene::stop();
	if (frame==20) {
		t=h.createTrain(13,2864.79f,1275.23f,10,true);
		coach=h.carriage(t,1);
		last=h.caboose(t);
		h.trainStops(t,true);
		allowed=h.trainStation(t,false);
		h.trainStation(t,true);
		h.getCarPos(t,tx,ty,tz);
		h.trainStation(t,true);
		locked=!h.trainStation(t,false);
		b=h.createCar(430,500,-2600,0);
		h.boatCruise(b,6);
		h.boatGoto(b,500,-2490,0);
		h.boatAnchor(b,true);
	}
	if (frame==55) h.getCarPos(b,x,y,z);
	if (frame==75) {
		float a=0,d=0,c=0;
		h.getCarPos(b,a,d,c);
		held=hypotf(a-x,d-y);
		h.boatAnchor(b,false);
	}
	if (frame!=120) return;
	float a=0,d=0,c=0;
	h.getCarPos(b,a,d,c);
	h.boatStop(b);
	const bool cw=h.trainClockwise(t);
	h.finishTrains(t,true);
	auto* f=fopen("fat:/scmrailboat.txt","w");
	if (!f) return;
	fprintf(f,"train=%d coach=%d last=%d cw=%d allowed=%d station=%d,%d locked=%d gone=%d boat=%d heldCm=%d movedCm=%d heap=%d\n",
		t,coach,last,cw,allowed,(int)tx,(int)ty,locked,!h.doesCarExist(t)&&!h.doesCarExist(coach),
		b,(int)(100*held),(int)(100*hypotf(a-x,d-y)),mem::check());
	fclose(f);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMPRESENTTEST)
static void scmPresentationTest(int frame) {
	auto& vm=scm_host::vm();
	static int thermal,finish;
	if (frame==1) cutscene::stop();
	if (frame==30) {
		static uint8_t code[192];
		unsigned n=0;
		auto word=[&](unsigned v){ code[n++]=v; code[n++]=v>>8; };
		auto num=[&](int v){ code[n++]=scm::PARAM_INT8; code[n++]=v; };
		auto real=[&](float v){ code[n++]=scm::PARAM_FLOAT; memcpy(code+n,&v,4); n+=4; };
		auto zone=[&](int state) {
			word(0x0917); code[n++]=scm::PARAM_SHORT_STR; memcpy(code+n,"OTB",3); n+=8; num(state);
		};
		word(0x015D); real(.5f);
		word(0x08B1); num(1);
		word(0x032A); num(1);
		word(0x099C); num(1); real(400); real(2);
		zone(0); word(0x004E);
		thermal=n;
		word(0x08B2); num(1);
		word(0x015D); real(1);
		word(0x032A); num(3);
		zone(1); word(0x004E);
		finish=n;
		word(0x08B2); num(0);
		word(0x032A); num(2); word(0x004E);
		if (vm.openBuffer(code,n,1024,false)) vm.startThread(0);
	}
	if (frame==65) vm.startThread(thermal);
	if (frame==95) vm.startThread(finish);
	if (frame==55) video::requestCapture("fat:/night.dscr");
	if (frame==85) video::requestCapture("fat:/thermal.dscr");
	if (frame!=35 && frame!=55 && frame!=85 && frame!=115) return;
	const auto& fx=vm.rules().presentation;
	audiozones::update(true,825,5,1005);
	const int zone=audiozones::activeZone();
	audiozones::update(true,player::g.x,player::g.y,player::g.z);
	if (auto* f=fopen("fat:/scmpresent.txt",frame==35 ? "w" : "a")) {
		fprintf(f,"%d vision=%d scale=%d phase=%d shake=%d zoomCm=%d zone=%d heap=%d\n",
		        frame,int(fx.vision),fx.scale,int(fx.phase),int(fx.shakeMs),int(player::camDist()*100),zone,mem::check());
		fclose(f);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMPURCHASETEST)
static void scmPurchaseTest(int frame) {
	auto& vm=scm_host::vm();
	auto& h=scm_host::host();
	if (frame==1) cutscene::stop();
	if (frame==30) {
		static uint8_t code[128];
		unsigned n=0;
		auto word=[&](unsigned v){ code[n++]=v; code[n++]=v>>8; };
		auto var=[&](int offset){ code[n++]=scm::PARAM_GLOBAL_VAR; word(offset); };
		auto purchase=[&](const char* shop,int row,int offset) {
			word(0x075E); code[n++]=scm::PARAM_SHORT_STR; memcpy(code+n,shop,strlen(shop)); n+=8;
			word(0x0760); code[n++]=scm::PARAM_INT8; code[n++]=row; var(0);
			word(0x0761); var(0); var(offset);
			word(0x078C); var(0); code[n++]=scm::PARAM_GLOBAL_SHORT_STR; word(offset+4);
			word(0x0790); var(0);
		};
		purchase("barbers",11,4);
		purchase("FDpiza",0,16);
		word(0x0790); var(0); // insufficient cash
		word(0x004E);
		player::g.money=152;
		player::g.health=35;
		if (vm.openBuffer(code,n,1024,false)) vm.startThread(0);
	}
	if (frame==45) {
		if (auto* f=fopen("fat:/scmpurchase.txt","w")) {
			int32_t hair[]={vm.globalInt(8),vm.globalInt(12)}, food[]={vm.globalInt(20),vm.globalInt(24)};
			fprintf(f,"%.8s=%d %.8s=%d cash=%d hp=%d fade=%d foodSpent=%d hairSpent=%d heap=%d\n",
			        (const char*)hair,int(vm.globalInt(4)),(const char*)food,int(vm.globalInt(16)),
			        h.getMoney(),h.getPlayerHealth(),h.highFade(),int(h.getFloatStat(20)),int(h.getFloatStat(31)),mem::check());
			fclose(f);
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMPANELTEST)
static void scmPanelTest(int frame) {
	auto& vm=scm_host::vm();
	if (frame==1) cutscene::stop();
	static int grid,finish;
	if (frame==30) {
		static uint8_t code[512];
		unsigned n=0;
		auto word=[&](unsigned v){ code[n++]=v; code[n++]=v>>8; };
		auto num=[&](int v){ code[n++]=scm::PARAM_INT8; code[n++]=v; };
		auto real=[&](float v){ code[n++]=scm::PARAM_FLOAT; memcpy(code+n,&v,4); n+=4; };
		auto key=[&](const char* s){ code[n++]=scm::PARAM_SHORT_STR; memcpy(code+n,s,strlen(s)); n+=8; };
		auto handle=[&]{ code[n++]=scm::PARAM_GLOBAL_VAR; word(0); };
		auto create=[&](int op,const char* title) {
			word(op); key(title); real(42); real(40); real(400);
			num(1); num(1); num(1); num(0); handle();
		};
		word(0x075E); key("FDpiza");
		word(0x075F); code[n++]=scm::PARAM_GLOBAL_VAR; word(4);
		create(0x08D4,"FDpiza");
		word(0x08DB); handle(); num(0); key("");
		key("PIZLOW"); key("PIZMED"); key("PIZHIG"); key("PIZHEAL");
		for (int i=4; i<12; ++i) key("");
		word(0x08D9); handle(); num(1); num(0);
		word(0x0A23); handle(); num(3); num(1);
		word(0x004E);
		grid=n;
		word(0x08DA); handle();
		create(0x0964,"COLOUR");
		word(0x004E);
		finish=n;
		word(0x08DA); handle(); word(0x004E);
		if (vm.openBuffer(code,n,1024,false)) vm.startThread(0);
	}
	if (frame==40 || frame==75) input::debugHold(KEY_DOWN);
	if (frame==45 || frame==80) input::debugHold(KEY_A);
	if (frame==49 || frame==85) input::debugHold(0);
	if (frame==65) vm.startThread(grid);
	if (frame==95) vm.startThread(finish);
	if (frame<31 || frame>100) return;
	const auto* p=vm.activePanel();
	if (frame==35 || frame==55 || frame==90 || frame==100 || (p && p->accepted>=0)) {
		if (auto* f=fopen("fat:/scmpanel.txt",frame==35 ? "w" : "a")) {
			fprintf(f,"%d items=%d menu=%d selected=%d accepted=%d heap=%d\n",frame,
			        int(vm.globalInt(4)),p ? p->handle : 0,p ? p->selected : -1,p ? p->accepted : -1,mem::check());
			fclose(f);
		}
	}
	if (frame==55 || frame==90) {
		if (auto* f=fopen(frame==55 ? "fat:/list.dscr" : "fat:/grid.dscr","wb")) {
			fwrite("DSCR\x00\x01\xc0\x00",1,8,f);
			fwrite(subfb::frame(),2,256*192,f);
			fclose(f);
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMCARRYTEST)
static void scmCarryTest(int frame) {
	auto& vm = scm_host::vm();
	auto& h = scm_host::host();
	static int release, remove;
	if (frame == 1) cutscene::stop();
	if (frame == 30) {
		static uint8_t code[128];
		unsigned n = 0;
		auto word = [&](unsigned v) { code[n++] = v; code[n++] = v >> 8; };
		auto number = [&](int v) { code[n++] = scm::PARAM_INT16; word(v); };
		auto real = [&](float v) { code[n++] = scm::PARAM_FLOAT; memcpy(code+n,&v,4); n+=4; };
		auto prop = [&] { code[n++] = scm::PARAM_GLOBAL_VAR; word(0); };
		word(0x029B); number(-264);
		real(player::g.x+.5f); real(player::g.y); real(player::g.z); prop();
		word(0x07C9); number(1); prop();
		word(0x004E);
		release = n;
		word(0x070B); number(1); number(1);
		word(0x05A2); prop(); real(90); real(45); real(0);
		word(0x004E);
		remove = n;
		word(0x09A2); prop(); word(0x004E);
		if (vm.openBuffer(code,n,1024,false)) vm.startThread(0);
	}
	if (frame == 50) vm.startThread(release);
	if (frame == 75) vm.startThread(remove);
	if (frame != 40 && frame != 52 && frame != 77 && frame != 110) return;
	const auto* o = h.objects.get(vm.globalInt(0));
	if (auto* f = fopen("fat:/scmcarry.txt",frame == 40 ? "w" : "a")) {
		fprintf(f,"%d exists=%d hand=%d moving=%d turn=%d removing=%d heap=%d\n",frame,
		        !!o,o ? o->hand : 0,o && o->dynamic,o && o->angular[0] && o->angular[1],
		        o && o->removal,mem::check());
		fclose(f);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMHOISTTEST)
static void scmHoistTest(int frame) {
	if (frame==1) cutscene::stop();
	if (frame<30 || frame>600) return;
	auto& h=scm_host::host();
	static int heli,car,checks,tow=-1,target=-1;
	static float z;
	if (frame==30) {
		const float x=player::g.x+3, y=player::g.y+7;
		z=player::g.z;
		heli=h.createCar(487,x,y,z+8);
		h.heliGoto(heli,x,y,z+8,0,0);
		car=h.createCar(492,x,y,z+1);
		h.hoist(scm::Parent::Car,heli,true);
		h.setLiftable(scm::Parent::Car,car,true);
	}
	auto* r=h.hoist(scm::Parent::Car,heli);
	if (r && frame==50) r->length=3;
	if (r && frame==60) h.heliGoto(heli,r->x+4,r->y,z+8,0,0);
	if (r && frame<90 && h.hasLoad(*r)) {
		float x,y,height;
		if (h.getCarPos(car,x,y,height) && height>z+2) checks|=1;
		if (frame>60 && (r->swing[0] || r->swing[1])) checks|=2;
	}
	if (r && frame==90) {
		h.drop(*r);
		h.setLiftable(scm::Parent::Car,car,false);
		if (!h.hasLoad(*r)) checks|=4;
	}
	if (frame==110) {
		h.deleteCar(heli);
		h.deleteCar(car);
		heli=0;
	}
	if (frame==150) {
		veh::removeAll();
		tow=veh::spawn(vehdata::findModel(525),player::g.x,player::g.y+4,player::g.z+1,0,0);
		target=veh::spawn(vehdata::findModel(492),player::g.x,player::g.y-3,player::g.z+1,0,0);
		if (auto* v=veh::get(tow)) v->playerOwned=true;
		if (auto* v=veh::get(target)) v->playerOwned=true;
	}
	auto* v=veh::get(tow);
	auto* c=veh::get(target);
	if (frame==220 && v) player::enterVehicleNow(tow);
	if (frame==340 && v && c && vehmdl::ready(v->model) && vehmdl::ready(c->model)) {
		float p[3],local[]={0,vehmdl::get(v->model)->bmin[1]-vehmdl::get(c->model)->bmax[1]-.15f,0};
		veh::toWorld(*v,local,p);
		veh::teleportExact(target,p[0],p[1],p[2]);
		veh::holdPosition(target);
		input::debugHold(KEY_L|KEY_X);
	}
	if (frame==344 || frame==384 || frame==394) input::debugHold(0);
	if (frame==350) {
		if (c && c->linked && v && !v->horn) checks|=8;
		input::debugHold(KEY_L|KEY_UP);
	}
	if (frame==383 && c && c->linked && v && v->componentOffset>.1f && c->fwd[2]>0) checks|=16;
	if (frame==390) input::debugHold(KEY_L|KEY_X);
	if (frame==405) {
		if (c && !c->linked && (checks&8)) checks|=32;
		player::leaveVehicleNow();
		veh::removeAll();
	}
	static int fork=-1,prop;
	if (frame==420) {
		fork=veh::spawn(vehdata::findModel(530),player::g.x,player::g.y+4,player::g.z+1,0,0);
		if (auto* lift=veh::get(fork)) lift->playerOwned=true;
	}
	auto* lift=veh::get(fork);
	if (frame==510 && lift) player::enterVehicleNow(fork);
	if (frame==540 && lift) {
		float tip[3],local[]={0,2,0};
		veh::toWorld(*lift,local,tip);
		prop=h.createObject(1230,tip[0],tip[1],tip[2]);
		h.setLiftable(scm::Parent::Object,prop,true);
		input::debugHold(KEY_L|KEY_X);
	}
	if (frame==544 || frame==580 || frame==590) input::debugHold(0);
	auto* box=h.objects.get(prop);
	if (frame==550) {
		if (box && box->parent==scm::Parent::Car) checks|=64;
		input::debugHold(KEY_L|KEY_UP);
	}
	if (frame==579 && box && lift && box->parent==scm::Parent::Car && box->pos[2]>lift->pos[2]+.3f) checks|=128;
	if (frame==585) input::debugHold(KEY_L|KEY_X);
	if (frame==600) {
		if (box && box->parent==scm::Parent::None && (checks&64)) checks|=256;
		if (auto* f=fopen("fat:/scmhoist.txt","w")) {
			fprintf(f,"rig4 checks=%d fork=%d prop=%d offset=%d heap=%d\n",
			        checks,fork,prop,lift ? int(100*lift->componentOffset) : -1,mem::check());
			fclose(f);
		}
		if (prop) h.deleteObject(prop);
		player::leaveVehicleNow();
		veh::removeAll();
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMPLANETEST)
static void scmPlaneTest(int f) {
	using Order=scm::PlaneOrder;
	if (f==1) cutscene::stop();
	if (f<40 || f>400) return;
	static int plane,id=-1,checks;
	static float x,y,z,bank,slow,fast,mid,hp;
	auto& h=scm_host::host();
	if (f==40) player::teleport(2495,-1664,13,0);
	if (f==85) {
		x=player::g.x; y=player::g.y; z=player::g.z;
		veh::removeAll();
		plane=h.createCar(520,x,y+4,z+35);
		for (int i=0;i<veh::MAX;++i)
			if (const auto* p=veh::get(i); p && p->modelId==520 && p->scriptOwned) id=i;
	}
	auto* v=veh::get(id);
	if (f==150 && v) {
		h.setCarExact(plane,x,y,z+35);
		h.planeStart(plane);
		if (v->engineOn && h.getCarSpeed(plane)>=24.9f && h.gearPosition(plane)==1 && !v->numContact) checks|=1;
		h.landingGear(plane,false);
		h.planeThrottle(plane,0);
		h.planeOrder(plane,{Order::Heading,90,0,0,20,45,0,0});
	}
	if (f>150 && f<215 && v) {
		if (v->scriptFlight && fabsf(v->right[2])>bank) bank=fabsf(v->right[2]);
		const float travel=h.gearPosition(plane);
		if (travel>0 && travel<1 && fabsf(travel-.5f)<fabsf(mid-.5f)) { mid=travel; checks|=2; }
		if (f==152 && h.getCarSpeed(plane)>15 && h.getCarSpeed(plane)<25) checks|=4;
	}
	if (f==215 && v) {
		if (h.gearPosition(plane)==0) checks|=8;
		slow=h.getCarSpeed(plane);
		if (bank>.15f && v->pos[0]<x-1 && slow<18) checks|=16;
		h.planeThrottle(plane,1);
		h.planeOrder(plane,{Order::Point,x-200,y,z+65,10,80,0,0});
	}
	if (f==260 && v) {
		fast=h.getCarSpeed(plane);
		if (fast>slow+2 && v->pos[2]>z+35) checks|=32;
		h.planeOrder(plane,{Order::Follow,0,0,0,20,0,1,0});
	}
	if (f==290 && v) {
		if (v->scriptFlight && v->moveSpeed[2]<0) checks|=64;
		player::enterVehicleNow(id);
		input::debugHold(KEY_L|KEY_X);
	}
	if (f==295) input::debugHold(0);
	if (f==310 && v && player::vehicleId()==id && v->gearUp && h.gearPosition(plane)>0) checks|=128;
	if (f==330 && v) {
		h.setCarExact(plane,x,y,z+30);
		h.planeStart(plane);
		veh::setForwardSpeed(id,4);
	}
	if (f==344 && v && v->moveSpeed[2]<0 && v->fwd[2]<0) checks|=256;
	if (f==350 && v) {
		h.setCarExact(plane,x,y,z+1.5f);
		h.planeStart(plane);
		hp=v->health;
	}
	if (f>=351 && v && v->bellyCooldown && v->health<hp) checks|=512;
	if (f==400) {
		int gearParts=0;
		if (v && vehmdl::ready(v->model)) {
			const auto* m=vehmdl::get(v->model);
			for (int i=0;i<m->numParts;++i) if (m->parts[i].vis==vehmdl::VIS_GEAR) ++gearParts;
		}
		if (auto* out=fopen("fat:/scmplane.txt","w")) {
			fprintf(out,"flight checks=%d id=%d ready=%d retries=%d wheel=%d seat=%d bank=%d mid=%d slow=%d fast=%d hp=%d z=%d gearParts=%d heap=%d\n",
			        checks,id,v && vehmdl::ready(v->model),v ? vehmdl::get(v->model)->retries : -1,
			        v ? vehmdl::get(v->model)->wheelPart : -1,player::vehicleId(),int(100*bank),int(100*mid),int(100*slow),int(100*fast),v ? int(v->health) : -1,
			        v ? int(100*(v->pos[2]-z)) : -1,gearParts,mem::check());
			fclose(out);
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_POLICEFLIGHTTEST)
static void policeFlightTest(int frame) {
	// Keep the observation window relative to air support eligibility.
	static int delay;
	frame -= delay;
	if (frame==151 && !veh::helicopterReady() && delay<800) {
		player::setWantedLevel(3);
		++delay;
		return;
	}
	static FILE* out;
	static int checks,ride=-1,heli;
	static float x,y,z,range;
	auto& h=scm_host::host();
	if (frame==1) cutscene::stop();
	if (frame==90) player::teleport(2495,-1664,13,0);
	if (frame==120) {
		out=fopen("fat:/heli.txt","w");
		player::setClock(23,0);
		player::setWantedLevel(2);
	}
	bool light=false;
	const int id=scm_host::debugPoliceFlight(light);
	auto* v=veh::get(id);
	if (frame==150) {
		if (!v) checks|=1;
		player::setWantedLevel(3);
	}
	if (frame>=150 && frame<300) player::setWantedLevel(3);
	if (v && frame<300) {
		if (v->modelId==497 && v->scriptFlight && v->rotor>0) checks|=2;
		if (light) checks|=4;
		const float d=hypotf(v->pos[0]-player::g.x,v->pos[1]-player::g.y);
		if (d<17 && !player::driving()) checks|=8;
		if (player::driving() && d<range-3) checks|=16;
		if (frame>270 && !light) checks|=32;
	}
	if (frame==205) ride=veh::spawn(vehdata::findModel(412),player::g.x-15,player::g.y,player::g.z+1,0,0);
	if (frame==235 && v && veh::get(ride)) {
		player::enterVehicleNow(ride);
		range=hypotf(v->pos[0]-veh::get(ride)->pos[0],v->pos[1]-veh::get(ride)->pos[1]);
	}
	if (frame==265) player::setClock(12,0);
	if (frame==300) {
		player::setWantedLevel(0);
		if (v) z=v->pos[2];
	}
	if (frame>300 && frame<380 && v && v->pos[2]>z+2 && !light) checks|=64;
	if (frame==465) {
		if (!v) checks|=128;
		if (player::driving()) player::leaveVehicleNow();
		if (veh::get(ride)) veh::remove(ride);
		x=player::g.x; y=player::g.y; z=player::g.z;
		heli=h.createCar(497,x+2,y,z+10);
		h.heliControl(heli,0x04D0,90);
		h.heliControl(heli,0x04DF,1);
		h.heliControl(heli,0x07BB,50);
		h.heliControl(heli,0x0853,2);
		h.heliGoto(heli,x+2,y+10,z+10,0,100);
	}
	if (frame==515) {
		float a,b,c;
		if (h.getCarPos(heli,a,b,c) && fabsf(b-y-8)<.2f && fabsf(h.getCarHeading(heli)-90)<.5f) checks|=256;
		h.heliControl(heli,0x04D1,0);
		h.heliControl(heli,0x04DF,0);
		h.heliView(heli,1,-1,10,14);
	}
	if (frame==560) {
		if (fabsf(h.getCarHeading(heli)-90)>5) checks|=512;
		h.heliFollow(heli,1,-1,4);
	}
	if (frame==590) h.heliChase(heli,1,-1,6);
	if (frame==635) {
		float a,b,c;
		if (h.getCarPos(heli,a,b,c) && c>z+13) checks|=1024;
		h.heliControl(heli,0x0853,0);
		h.heliLand(heli,x+2,y,z,3,6);
	}
	if (frame==840) {
		float a,b,c;
		if (h.getCarPos(heli,a,b,c) && fabsf(c-z)<3 && !h.carAirborne(heli)) checks|=2048;
		h.heliGoto(heli,x+2,y,z+10,0,100);
	}
	if (frame==900) h.heliControl(heli,0x0564,0);
	if (out && frame%40==0) {
		float a=0,b=0,c=0;
		if (v) { a=v->pos[0]; b=v->pos[1]; c=v->pos[2]; }
		else if (heli) h.getCarPos(heli,a,b,c);
		fprintf(out,"%d id=%d ride=%d stars=%d light=%d pos=%.1f %.1f %.1f checks=%d\n",frame,id,ride,player::g.wantedLevel,light,a,b,c,checks);
	}
	static int wallHeli;
	if (frame==960) {
		if (heli>0 && h.doesCarExist(heli) && h.isCarDead(heli)) checks|=4096;
		if (heli>0) h.deleteCar(heli);
		const float from[]={player::g.x,player::g.y,player::g.z+2.f};
		for (int i=0;i<16 && !wallHeli;++i) {
			const float dx=cosf(i*.39269908f),dy=sinf(i*.39269908f);
			const float to[]={from[0]+dx*30,from[1]+dy*30,from[2]};
			col::Hit wall{};
			if (!col::castSegment(from,to,wall,true,false) || fabsf(wall.nz)>.2f || wall.t<.12f) continue;
			x=wall.x-3*dx; y=wall.y-3*dy; z=from[2];
			wallHeli=h.createCar(497,x,y,z);
			if (wallHeli) h.heliGoto(wallHeli,x+10*dx,y+10*dy,z,0,100);
		}
	}
	if (frame>960 && frame<980 && wallHeli) {
		float a,b,c;
		if (h.getCarPos(wallHeli,a,b,c) && c>z+.1f && hypotf(a-x,b-y)<.08f) checks|=8192;
	}
	if (frame==980 && out) {
		if (wallHeli) h.deleteCar(wallHeli);
		fprintf(out,"heli2 checks=%d wall=%d heap=%d\n",checks,wallHeli,mem::check());
		fclose(out);
		out=nullptr;
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMBEAMSTEST)
static void scmBeamsTest(int frame) {
	if (frame==1) cutscene::stop();
	if (frame<30 || frame>160) return;
	auto& h=scm_host::host();
	auto& lights=scm_host::vm().searchlights;
	static int heli,beam;
	static float x,y,z;
	if (frame==30) {
		x=player::g.x+2; y=player::g.y+6; z=player::g.z;
		beam=lights.create(h,0,{x,y,z+8},{x,y,z-3},.35f,2.5f);
		if (auto* l=lights.get(beam)) l->clip=l->ground=true;
		heli=h.createCar(487,x+6,y,z+5);
		h.heliControl(heli,0x04D0,90);
		h.heliControl(heli,0x0853,1);
		h.heliLand(heli,x+6,y+4,z,4,7);
	}
	if (frame%20) return;
	auto* l=lights.get(beam);
	float a=0,b=0,c=0;
	h.getCarPos(heli,a,b,c);
	if (auto* f=fopen("fat:/scmbeams.txt",frame==40 ? "w" : "a")) {
		fprintf(f,"%d hit=%d pct=%d air=%d yaw=%d travelCm=%d heightCm=%d heap=%d\n",frame,
		        l && l->surface,l ? int(100*l->fraction) : 0,h.carAirborne(heli),int(h.getCarHeading(heli)),
		        int(100*(b-y)),int(100*(c-z)),mem::check());
		fclose(f);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMLINKSTEST)
static void scmLinksTest(int frame) {
	if (frame==1) cutscene::stop();
	if (frame<30 || frame>120) return;
	auto& h=scm_host::host();
	auto& lights=scm_host::vm().searchlights;
	static int cab,child,beam;
	if (frame==30) {
		const float x=player::g.x+4,y=player::g.y+8,z=player::g.z+1;
		cab=h.createCar(492,x,y,z);
		child=h.createCar(492,x,y-6,z);
		h.linkCar(child,scm::Parent::Car,cab,{},true);
	}
	if (frame==60) {
		float x,y,z;
		if (h.getCarPos(cab,x,y,z)) {
			beam=lights.create(h,cab,{0,0,7},{x,y,z},.35f,2.5f);
			h.setCarForwardSpeed(cab,4);
		}
	}
	if (frame==100) h.deleteCar(cab);
	if (frame%20) return;
	float x=0,y=0,z=0,a=0,b=0,c=0;
	h.getCarPos(cab,x,y,z);
	h.getCarPos(child,a,b,c);
	auto* l=lights.get(beam);
	if (auto* f=fopen("fat:/scmlinks.txt",frame==40 ? "w" : "a")) {
		fprintf(f,"%d tow=%d gapCm=%d live=%d beam=%d sourceCm=%d heap=%d\n",frame,
		        h.towing(child,cab),h.doesCarExist(cab) ? (int)(100*hypotf(x-a,y-b)) : 0,h.doesCarExist(child),
		        l!=nullptr,l ? (int)(100*(l->origin.z-z)) : 0,mem::check());
		fclose(f);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMWORKSHOPTEST)
static void workshopTest(int frame) {
	if (frame==1) { cutscene::stop(); dbg::opts.peds=false; }
	if (frame<30) return;
	auto& host=scm_host::host();
	const auto& w=veh::workshop();
	static int car,start,checks;
	if (frame==30) car=host.createCar(492,player::g.x+2,player::g.y,player::g.z+1);
	if (!start && car && !player::driving()) {
		host.warpPlayerIntoCar(car);
		if (player::driving()) {
			host.freezeCar(car,true);
			host.setCarPos(car,1804,-2146,13.5f);
			host.changeCarColour(car,7,12);
			player::g.money=100;
		}
	}
	if (!start && w.active()) start=frame;
	const int n=frame-start;
	const auto* v=veh::get(player::vehicleId());
	if (start && n<=82 && v) {
		static int spent;
		if (n==1 && w.branch==1 && w.count>2 && !scm_host::controlOn()) ++checks;
		if (n==10 && v->colPrim==8 && player::g.money==100) ++checks;
		if (n==15) {
			if (w.feedback==veh::Workshop::Poor && player::g.money==100) ++checks;
			player::g.money=10000;
		}
		if (n==21 && player::g.money==9850 && w.base.primary==8) ++checks;
		if (n==29 && v->colPrim==8 && w.colour<0) ++checks;
		if (n==41 && w.selected==2 && w.item(2)) ++checks;
		if (n==47 && w.item(2)) spent=w.price(2);
		if (n==56 && w.feedback==veh::Workshop::Purchased && w.owned(2) && player::g.money==9850-spent) ++checks;
		if (n==61 && w.feedback==veh::Workshop::Owned && player::g.money==9850-spent) ++checks;
		if (n==72 && !w.active() && v->colPrim==8 && player::g.money==9850-spent && scm_host::controlOn()) ++checks;
		if (n==73) host.setCarPos(car,1790,-2146,13.5f);
		if (n==76) host.setCarPos(car,1804,-2146,13.5f);
		if (n==81 && w.active() && w.owned(2)) ++checks;
		input::debugHold(n==3 || n==12 || n==17 || n==51 || n==58 ? KEY_A : n==7 || n==23 ? KEY_RIGHT :
		                 n==26 || n==67 ? KEY_B : n==31 || n==35 || n==63 ? KEY_DOWN : 0);
	}
	if ((start && n==82) || (!start && frame==240)) {
		if (auto* f=fopen("fat:/workshop.txt","a")) {
			fprintf(f,"ws2 checks=%d start=%d count=%d selected=%d cash=%ld paint=%d heap=%d\n",
			        checks,start,w.count,w.selected,long(player::g.money),v?v->colPrim:-1,mem::check());
			fclose(f);
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMTUNINGTEST)
static void scmTuningTest(int frame) {
	if (frame==1) { cutscene::stop(); dbg::opts.peds=false; }
	if (frame<30 || frame>155) return;
	static int car,checks;
	auto& host=scm_host::host();
	if (frame==30) {
		car=host.createCar(562,player::g.x+2,player::g.y,player::g.z+1);
		if (auto* mods=host.carMods(car)) {
			mods->fitted[2]=148;
			mods->fitted[3]=37;
			mods->fitted[12]=80;
			host.paintjob(car,1);
			if (!host.upgradeReady(148)) ++checks;
		}
	}
	const auto* v=veh::get(scm_host::garageVehicle(car));
	auto* m=v ? vehmdl::get(v->model) : nullptr;
	if (frame==85 && m) {
		if (host.upgradeReady(148) && host.upgradeReady(80)) ++checks;
		if (host.upgradeReady(37) && host.upgradeReady(41)) ++checks;
		if (m->hasRemap && host.currentPaint(car)==1) ++checks;
		vehmdl::applyPaint(*m,1);
		if (m->currentRemap) ++checks;
		host.snapshotPaint(car,false);
		host.carMods(car)->snapshot(false);
		host.paintjob(car,3);
		vehmdl::applyPaint(*m,-1);
		if (!m->currentRemap && host.currentPaint(car)==-1) ++checks;
		host.carMods(car)->fitted[2]=0;
	}
	if (frame==95 && m) {
		if (!host.upgradeReady(148) && !m->remaps[1]) ++checks;
		host.snapshotPaint(car,true);
		host.carMods(car)->snapshot(true);
	}
	if (frame==125 && m) {
		vehmdl::applyPaint(*m,host.currentPaint(car));
		if (m->currentRemap && host.upgradeReady(148)) ++checks;
		host.deleteCar(car);
	}
	if (frame==155) {
		if (!host.upgradeReady(80) && !host.upgradeReady(37) && !host.upgradeReady(148)) ++checks;
		if (auto* f=fopen("fat:/scmtuning.txt","a")) {
			fprintf(f,"mod4 checks=%d heap=%d\n",checks,mem::check());
			fclose(f);
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMTRAFFICMODSTEST)
static void scmTrafficModsTest(int frame) {
	if (frame==1) cutscene::stop();
	if (frame<30 || frame>120) return;
	auto& h=scm_host::host();
	static int car,lead,actor;
	static float x,y,z;
	if (frame==30) {
		x=player::g.x; y=player::g.y+6; z=player::g.z+1;
		car=h.createCar(492,x,y,z);
		lead=h.createCar(492,x-22,y,z);
		h.setCarHeading(car,90);
		h.setCarHeading(lead,90);
		actor=h.createChar(4,7,x,y-2,z);
		h.taskEnterDriver(actor,car,-1,true);
	}
	if (frame==50) {
		scm_host::vm().roadblocks().add(x+10,y,z-1,x+20,y,z-1,1);
		h.convoy(lead,true);
		h.convoy(car,true);
		h.carMission(actor,car,lead,31,6,1);
	}
	if (frame==100) {
		h.carMission(0,car,0,11,0,-1);
		scm_host::vm().roadblocks().clear();
	}
	if (frame%20) return;
	float a=0,b=0,c=0;
	h.getCarPos(car,a,b,c);
	int blocks=0;
	for (int i=0; i<veh::MAX; ++i) {
		const auto* v=veh::get(i);
		if (v && v->modelId==596 && fabsf(v->pos[0]-x-15)<3 && fabsf(v->pos[1]-y)<3) ++blocks;
	}
	if (auto* f=fopen("fat:/scmtrafficmods.txt",frame==40 ? "w" : "a")) {
		fprintf(f,"%d driver=%d active=%d movedCm=%d speedCm=%d mods=%d blocks=%d heap=%d\n",
		        frame,h.driverOf(car),h.walkActive(actor,0x06E1),(int)(100*hypotf(x-a,y-b)),
		        (int)(100*h.getCarSpeed(car)),h.carMods(car)!=nullptr,blocks,mem::check());
		fclose(f);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMWORLDOPSTEST)
static void scmWorldOpsTest(int frame) {
	auto& h=scm_host::host();
	static int train, coach, heli;
	static float start;
	if (frame==1) cutscene::stop();
	if (frame==20) {
		train=h.createTrain(13,2120.26f,2694.06f,9.8359f,false);
		h.trainSpeed(train,5,true);
		coach=h.carriage(train,1);
		start=player::g.x+3;
		heli=h.createCar(487,start,player::g.y,player::g.z+10);
		h.heliGoto(heli,start+30,player::g.y,player::g.z+15,0,0);
	}
	if (frame!=120) return;
	float a=0,b=0,c=0,x=0,y=0,z=0;
	bool live=h.getCarPos(train,a,b,c) && h.getCarPos(coach,x,y,z);
	int gap=(int)(100*hypotf(a-x,b-y));
	bool same=coach>0 && coach==h.carriage(train,1);
	h.deleteCar(train);
	bool gone=!h.doesCarExist(coach);
	bool flew=h.getCarPos(heli,x,y,z);
	auto* f=fopen("fat:/scmworldops.txt","w");
	if (!f) return;
	fprintf(f,"train=%d coach=%d live=%d gapCm=%d same=%d gone=%d heli=%d movedCm=%d heap=%d\n",
	        train,coach,live,gap,same,gone,heli,flew?(int)(100*(x-start)):0,mem::check());
	fclose(f);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMTRAINTEST)
static void scmTrainTest(int frame) {
	auto& h=scm_host::host();
	static int train,coach,last,checks;
	static float before;
	static FILE* out;
	if (frame==1) cutscene::stop();
	if (frame==20) {
		out=fopen("fat:/scmtrain.txt","w");
		train=h.createTrain(13,2864.79f,1275.23f,9.82f,true);
		coach=h.carriage(train,1);
		last=h.caboose(train);
		if (train>0 && coach>0 && h.carInfo(train).model==537 && h.carInfo(coach).model==569 &&
		    h.carriage(train,6)<0 && h.carriage(coach,0)==train && h.carriage(train,1)==coach) checks|=1;
		if (last>0 && last!=train && h.caboose(coach)==last) checks|=2;
		if (h.trainStation(train,false) && h.trainStation(train,true) && h.trainStation(train,true) &&
		    !h.trainStation(train,false)) checks|=4;
		h.setTrainPos(coach,1740,-1953.81f,12.55f);
		float x,y,z;
		if (h.getCarPos(train,x,y,z) && fabsf(x-1740)<.6f) checks|=8;
		h.trainStops(train,true);
		h.trainSpeed(coach,12,false);
		if (fabsf(h.getCarSpeed(train)-12)<.01f) checks|=16;
		h.trainSpeed(train,12,true);
	}
	if (frame>20 && frame<300) {
		const float speed=h.getCarSpeed(train);
		if (speed>1 && speed<9) checks|=32;
		if ((checks&32) && speed==0) checks|=64;
		if ((checks&64) && speed>1) checks|=128;
	}
	if (frame==225) {
		h.trainStops(train,false);
		h.setTrainPos(train,2768.24f,1038.42f,10.25f);
		h.trainSpeed(train,14,false);
		h.trainSpeed(train,14,true);
	}
	if (frame==300) {
		float x,y,z;
		if (!h.trainDerailed(train) && h.getCarPos(train,x,y,z) && y<1023.f) checks|=4096;
		h.trainStops(train,false);
		h.setTrainPos(train,2768.24f,1038.42f,10.25f);
		h.trainSpeed(train,30,false);
		h.trainSpeed(train,30,true);
	}
	if (frame==345) {
		if (h.trainDerailed(train) && h.trainDerailed(coach)) checks|=256;
		before=h.getCarSpeed(train);
	}
	if (frame==410) {
		if (h.trainDerailed(train) && h.getCarSpeed(train)<before) checks|=512;
		h.setTrainPos(last,1740,-1953.81f,12.55f);
		h.trainSpeed(train,-5,false);
		h.trainSpeed(train,-5,true);
	}
	if (out && frame%25==0) {
		float x=0,y=0,z=0;
		h.getCarPos(train,x,y,z);
		fprintf(out,"%d x=%.2f y=%.2f speed=%.2f off=%d bits=%d\n",frame,x,y,h.getCarSpeed(train),h.trainDerailed(train),checks);
	}
	if (frame==450) {
		float x,y,z,a,b,c;
		if (h.getCarPos(train,x,y,z) && h.getCarPos(coach,a,b,c) && !h.trainDerailed(train) &&
		    !h.trainClockwise(train) && x>1740 && hypotf(x-a,y-b)>8 && hypotf(x-a,y-b)<35) checks|=1024;
		h.finishTrains(coach,true);
		if (!h.doesCarExist(train) && !h.doesCarExist(last)) checks|=2048;
		int fillers[veh::MAX]={},count=0;
		while (veh::count()<veh::MAX-2 && count<veh::MAX) {
			const int car=h.createCar(537,1740,-1953.81f,12.55f);
			if (!car) break;
			fillers[count++]=car;
		}
		const int limited=h.createTrain(13,1740,-1953.81f,12.55f,false);
		const bool shortTrain=limited>0 && h.caboose(limited)==limited;
		const int requested=h.carriage(limited,1);
		if (shortTrain && requested>0 && h.caboose(limited)==requested && h.carriage(limited,2)<0) checks|=8192;
		h.finishTrains(limited,true);
		for (int i=0;i<count;++i) h.deleteCar(fillers[i]);
		if (out) {
			fprintf(out,"rail2 checks=%d train=%d coach=%d last=%d heap=%d\n",checks,train,coach,last,mem::check());
			fclose(out);
			out=nullptr;
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMFXTEST)
static void scmFxTest(int frame) {
	auto& fx = scm_host::vm().effects;
	static int fire, smoke, drawn, out;
	if (frame == 1) cutscene::stop();
	if (frame == 30) {
		const auto& g = player::g;
		fire = fx.start(g.x+3,g.y,g.z,world::area(),false,1);
		char name[] = "SMOKE";
		smoke = fx.create(name,g.x+3,g.y,g.z+1,world::area(),false);
		if (auto* s = fx.find(smoke,false)) s->playing = true;
	}
	if (frame == 85) {
		drawn = fx.drawn;
		if (auto* s = fx.find(fire,true)) {
			fx.extinguish(s->x,s->y,s->z,1,world::area());
			out = !s->playing;
		}
	}
	if (frame != 120) return;
	auto* f = fopen("fat:/scmfx.txt","w");
	if (!f) return;
	fprintf(f,"fire=%d smoke=%d drawn=%d out=%d after=%d heap=%d\n",fire,smoke,drawn,out,fx.drawn,mem::check());
	fclose(f);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMIPLTEST)
static void scmIplTest(int frame) {
	static int initial, added, deferred, removed;
	auto& h = scm_host::host();
	if (frame == 1) cutscene::stop();
	if (frame == 15) player::teleport(2533,-1290,39,0);
	if (frame == 55) {
		initial = world::debugIplCount(16);
		h.setIpl("CARTER",true,false);
	}
	if (frame == 90) {
		added = world::debugIplCount(16);
		h.setIpl("carter",false,true);
	}
	if (frame == 110) {
		deferred = world::debugIplCount(16);
		h.setIpl("carter",false,false);
	}
	if (frame == 145) {
		removed = world::debugIplCount(16);
		player::teleport(-2186,-264,39,0);
	}
	if (frame != 205) return;
	auto* file = fopen("fat:/scmipl.txt","w");
	if (!file) return;
	fprintf(file,"initial=%d added=%d deferred=%d removed=%d crack=%d heap=%d\n",
	        initial,added,deferred,removed,world::debugIplCount(1),mem::check());
	fclose(file);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMEVENTTEST)
static void scmEventTest(int frame) {
	if (frame == 1) cutscene::stop();
	auto& e = scm_host::vm().events;
	using P=scm::WorldEvents::Piece;
	static int patrols,assigned;
	static float start[veh::MAX][2];
	static bool quiet,pair,foot;
	static unsigned crime,detention;
	if (frame==72) crime=peds::debugCrime();
	if (frame==75) detention=scm_host::debugDetention();
	auto& h=scm_host::host();
	const auto& g=player::g;
	if (frame==80) {
		P p{};
		p.type=P::AlleyMedium;
		for (int i=0;i<2;++i) {
			float road[4];
			if (!veh::closestRoad(g.x+(i ? 25 : -25),g.y,g.z,1,road)) continue;
			auto* a=p.xy+4+4*i;
			a[0]=scm::WorldEvents::fixed(road[0]); a[1]=scm::WorldEvents::fixed(road[1]);
			a[2]=scm::WorldEvents::fixed(g.x); a[3]=scm::WorldEvents::fixed(g.y);
		}
		player::setWantedLevel(0);
		quiet=!h.setPiece(p);
		player::setWantedLevel(2);
		pair=h.setPiece(p);
		for (int i=0;i<veh::MAX;++i) {
			const auto* v=veh::get(i);
			if (!v || !v->policePursuit) continue;
			++patrols;
			assigned|=1<<i;
			start[i][0]=v->pos[0]; start[i][1]=v->pos[1];
		}
	}
	if (frame>=90 && frame<145 && !foot && !(frame%6)) {
		P p{};
		p.type=P::Officers;
		for (int i=0;i<2;++i) {
			auto* a=p.xy+4+4*i;
			a[0]=scm::WorldEvents::fixed(g.x+(i ? 18 : -18)); a[1]=scm::WorldEvents::fixed(g.y);
			a[2]=scm::WorldEvents::fixed(g.x); a[3]=scm::WorldEvents::fixed(g.y);
		}
		foot=h.setPiece(p);
	}
	if (frame!=150) return;
	auto* f = fopen("fat:/scmevent.txt", "w");
	if (!f) return;
	int moved=0;
	for (int i=0;i<veh::MAX;++i) {
		const auto* v=veh::get(i);
		if (!(assigned&(1<<i)) || !v || !v->policePursuit) continue;
		const float dx=v->pos[0]-start[i][0],dy=v->pos[1]-start[i][1];
		if (dx*dx+dy*dy>1.f) ++moved;
	}
	fprintf(f,"crime=%u detention=%u\n",crime,detention);
	fprintf(f,"quiet=%d pair=%d patrols=%d moved=%d foot=%d stars=%d\n",quiet,pair,patrols,moved,foot,g.wantedLevel);
	const auto& jump = e.jumps[0];
	int pos[3] = {jump.xyz[0],jump.xyz[1],jump.xyz[2]};
	e.updateJump(1,true,pos,10);
	for (int k = 0; k < 3; ++k) pos[k] = jump.xyz[6+k];
	const int reward = e.updateJump(1,false,pos,1000);
	fprintf(f,"index=%d pieces=%d jumps=%d brains=%d names=%d house=%d dancer=%d reward=%d heap=%d\n",
	        e.indexed,e.pieceCount,e.jumpCount,e.brainCount,e.nameCount,e.named("HOUSE",false),
	        e.named("DANCER",true),reward,mem::check());
	fclose(f);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_GATETEST)
static void gateTest(int frame) {
	auto& vm=scm_host::vm();
	const auto& e=vm.events;
	const auto& p=player::g;
	if (frame==1) {
		cutscene::stop();
		player::teleport(2508.f,2773.1f,10.f,1.570796f);
	}
	static int ready;
	if (!ready && e.pairThread>=0) ready=frame;
	if (frame>900) return;
	const int elapsed=ready ? frame-ready : 0;
	static int returning;
	if (!returning && p.x<2469.f && elapsed>155) {
		returning=frame;
		player::debugSetView(-1.570796f,player::camPitch());
	}
	const bool walk=returning ? frame>returning+40 : elapsed>40 && (p.x>2502.f || elapsed>155);
	input::debugHold(walk && frame<880 ? uint32_t(input::UP) : 0u);
	if (frame!=1 && frame%20) return;
	auto* f=fopen("fat:/gates.txt",frame==1 ? "w" : "a");
	if (!f) return;
	const auto* left=scm_host::host().objects.get(e.owner);
	const auto* right=scm_host::host().objects.get(e.pairOwner);
	const float a[]={2498.4f,2772.5f,11.f}, b[]={2496.4f,2772.5f,11.f};
	col::Hit hit{};
	const bool blocked=col::castSegment(a,b,hit);
	fprintf(f,"%d xyz=%.2f,%.2f,%.2f script=%d pair=%d y=%.2f,%.2f blocked=%d object=%d heap=%d\n",
	        frame,p.x,p.y,p.z,e.script,e.pairThread,left?left->pos[1]:0.f,right?right->pos[1]:0.f,
	        blocked,int(hit.object),mem::check());
	fclose(f);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_FOODTEST)
static void foodTest(int frame) {
	auto& vm=scm_host::vm();
	auto& host=scm_host::host();
	const auto& e=vm.events;
	auto& p=player::g;
	if (frame==1) {
		cutscene::stop();
		player::teleport(1589.7f,-1295.f,16.6f,3.14f);
		p.health=40;
		p.money=10;
	}
	const auto* t=vm.thread(e.brainThread);
	static int actor, arrival;
	if (!arrival && t && t->mapScript==scm::Thread::FoodVendor && t->locals[2].i) {
		actor=t->locals[2].i;
		arrival=frame;
		player::debugSetView(0,player::camPitch());
	}
	if (arrival && frame<=arrival+150)
		input::debugHold(p.y< -1288.65f && frame<arrival+130 ? uint32_t(input::UP) : 0u);
	if (arrival && frame==arrival+400) player::teleport(1589.7f,-1380.f,16.f,0);
	if (frame>550 || (frame!=1 && frame!=arrival && frame%20)) return;
	if (auto* f=fopen("fat:/food.txt",frame==1 ? "w" : "a")) {
		float x=0,y=0,z=0;
		const bool live=actor && host.getCharPos(actor,x,y,z);
		fprintf(f,"%d pos=%.2f,%.2f,%.2f script=%d owner=%d stage=%d vendor=%d live=%d xyz=%.2f,%.2f,%.2f cash=%d hp=%.0f heap=%d\n",
		        frame,p.x,p.y,p.z,e.script,e.owner,t?int(t->locals[1].i):-1,actor,live,x,y,z,p.money,p.health,mem::check());
		fclose(f);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_VENDINGTEST)
static void vendingTest(int frame) {
	auto& vm=scm_host::vm();
	const auto& e=vm.events;
	auto& p=player::g;
	if (frame==1) {
		cutscene::stop();
		player::teleport(2353.18f,-1357.156f,23.40f,1.57f,true);
		p.health=50;
		p.money=10;
	}
	static bool pressed;
	const bool buy=!pressed && !vm.rules().controls.enterExit && vm.missionHud().help.active();
	input::debugHold(buy ? uint32_t(input::INTERACT) : 0u);
	pressed|=buy;
	if (frame==180) player::teleport(2359.5f,-1357.156f,23.40f,1.57f);
	if (frame>220 || (frame!=1 && !buy && frame%20)) return;
	if (auto* f=fopen("fat:/vending.txt",frame==1 ? "w" : "a")) {
		const auto* t=vm.thread(e.brainThread);
		fprintf(f,"%d pos=%.2f,%.2f,%.2f script=%d owner=%d stage=%d help=%s enter=%d cash=%d hp=%.0f heap=%d\n",
		        frame,p.x,p.y,p.z,e.script,e.owner,t?int(t->locals[1].i):-1,vm.missionHud().help.key,
		        vm.rules().controls.enterExit,p.money,p.health,mem::check());
		fclose(f);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMPICKTEST)
static void scmPickTest(int frame) {
	if (frame == 1) cutscene::stop();
	auto& pool = scm_host::host().pickups;
	static int money;
	if (frame == 35) {
		auto& p = pool.points[0];
		p.x = player::g.x; p.y = player::g.y; p.z = player::g.z;
		money = player::g.money;
		++pool.revision;
	}
	if (frame != 120) return;
	auto* f = fopen("fat:/scmpick.txt", "w");
	if (!f) return;
	int n = 0, sales = 0, balance = 29999;
	for (const auto& p : pool.points) {
		if (p.kind != scm::Pickups::Empty) ++n;
		if (p.kind == scm::Pickups::Sale) ++sales;
	}
	const bool denied = !pool.buy(153, balance);
	++balance;
	const bool bought = pool.buy(153, balance);
	fprintf(f, "indexed=%d points=%d sales=%d collected=%d gain=%d denied=%d bought=%d balance=%d heap=%d\n",
	        pool.indexed,n,sales,pool.points[0].collected,player::g.money-money,denied,bought,balance,mem::check());
	fclose(f);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMRADTEST)
static void scmRadarTest(int frame) {
	if (frame == 1) cutscene::stop();
	auto& h = scm_host::host();
	auto& r = radar::script();
	static int count, first, pickup, marker;
	if (frame == 35) {
		r.reset();
		r.zoom = 100;
		const auto& p = player::g;
		for (int i = 0; i < 44; ++i) {
			const int id = h.addBlipForCoord(p.x + (i%11-5)*12, p.y + (i/11-2)*18, p.z, 0);
			if (i == 0) first = id;
			if (id) ++count;
			r.scale(id, i == 0 ? 9 : 1 + i % 4);
			r.appearance(id, 2);
		}
		pickup = h.createPickup(1240, 1, p.x + 12, p.y + 35, p.z, 0);
		marker = h.addBlipForPickup(pickup);
	}
	if (frame != 120) return;
	auto* f = fopen("fat:/scmrad.txt", "w");
	if (!f) return;
	const auto* b = r.get(first);
	const bool live = h.doesBlipExist(marker);
	h.removePickup(pickup);
	fprintf(f, "markers=%d radius=%d red=%d pickup=%d,%d range=%.1f heap=%d\n", count, b ? b->radius : 0,
	        b ? b->tint().r : 0, live, h.doesBlipExist(marker), radar::range(), mem::check());
	fclose(f);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMMDLTEST)
static void scmModelTest(int frame) {
	if (frame == 1) cutscene::stop();
	if (frame != 35 && frame != 110) return;
	auto& h = scm_host::host();
	auto* f = fopen("fat:/scmmdl.txt", frame == 35 ? "w" : "a");
	if (!f) return;
	if (frame == 35) {
		int files = 0;
		for (int id = 400; id <= 611; ++id) files += h.modelInArchive(id);
		fprintf(f, "files=%d car=%d ped=%d invalid=%d before=%d\n", files,
		        h.modelInArchive(492), h.modelInArchive(280), h.modelInArchive(99999), h.modelResident(492));
		fprintf(f, "types=%d,%d,%d,%d\n", h.vehicleType(492), h.vehicleType(430), h.vehicleType(460), h.vehicleType(425));
		h.createCar(492, player::g.x + 3, player::g.y + 4, player::g.z + 1);
	} else {
		bool picked = false;
		int cls = -1;
		scm::LoadedCarChoices choices(true);
		h.loadedCars(choices);
		for (unsigned i = 0; i < choices.total; ++i) {
			const auto draw = [i,&choices] { return ((i << 15) + choices.total - 1) / choices.total; };
			if (choices.pick(scm_host::rules().traffic, draw, cls) == 492) { picked = true; break; }
		}
		fprintf(f, "after=%d picked=%d class=%d heap=%d\n", h.modelResident(492), picked, cls, mem::check());
	}
	fclose(f);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMBATCHTEST)
static void scmBatchTest(int frame) {
	if (frame == 1) cutscene::stop();
	auto& h = scm_host::host();
	const auto& p = player::g;
	static int handle, car;
	if (frame == 35) {
		scm::CarGenerator g{};
		g.x = p.x + 9; g.y = p.y; g.z = p.z;
		g.modelId = 492; g.forceSpawn = true;
		g.prim = 11; g.sec = 21;
		handle = h.createCarGenerator(g);
		h.setGeneratorOwned(handle, true);
		h.switchCarGenerator(handle, 1);
		car = h.createCar(596, p.x, p.y + 5, p.z + 1);
	}
	static int cop = -1;
	if (frame >= 36 && frame < 110 && cop < 0)
		cop = peds::spawnScriptPed(280, p.x + 6, p.y, p.z);
	if (frame != 110) return;
	auto* f = fopen("fat:/scmbatch.txt", "w");
	if (!f) return;
	h.switchCarSiren(car, true);
	const bool shown = h.carOnScreen(car);
	h.setCarVisible(car, false);
	const bool hidden = h.carOnScreen(car);
	h.setCarVisible(car, true);
	fprintf(f, "visibility=%d,%d,%d\n", shown, hidden, h.carOnScreen(car));
	for (int i = 0; i < veh::MAX; ++i) {
		auto* v = veh::get(i);
		if (!v) continue;
		if (v->modelId == 596 && v->scriptOwned) {
			const bool on = v->siren;
			h.switchCarSiren(car, false);
			fprintf(f, "siren=%d,%d\n", on, v->siren);
		}
		if (v->modelId != 492 || v->colPrim != 11 || v->colSec != 21 || v->npcDriver) continue;
		if (cop >= 0) peds::setScriptPedPos(cop, v->pos[0] + 2, v->pos[1], v->pos[2]);
		player::setWantedLevel(0);
		veh::setDriver(i, true);
		const int owned = p.wantedLevel;
		veh::setDriver(i, false);
		v->playerOwned = false; // repeat the same entry with the generator flag cleared
		h.setGeneratorOwned(handle, false);
		veh::setDriver(i, true);
		fprintf(f, "cop=%d owned=%d unowned=%d\n", peds::copNear(v->pos[0], v->pos[1], 18.f), owned, p.wantedLevel);
		veh::setDriver(i, false);
		if (cop >= 0) peds::removeScriptPed(cop);
	}
	player::setWantedLevel(2);
	h.suspendWanted();
	const int paused = p.wantedLevel;
	player::registerCrime(player::CRIME_AIM_GUN);
	fprintf(f, "suspended=%d restored=%d heap=%d\n", paused, p.wantedLevel, mem::check());
	player::setWantedLevel(0);
	fclose(f);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMGENTEST)
static void scmGenTest(int frame) {
	if (frame == 1) cutscene::stop();
	if (frame < 35 || frame > 180) return;
	auto& h = scm_host::host();
	static int seen;
	if (frame == 35) {
		scm::CarGenerator g{};
		g.x = player::g.x + 9; g.y = player::g.y; g.z = player::g.z;
		g.modelId = 492; g.prim = 11; g.sec = 21;
		g.lockChance = 100; g.forceSpawn = true;
		g.minDelay = g.maxDelay = 1000;
		const int handle = h.createCarGenerator(g);
		h.switchCarGenerator(handle, 2);
		if (auto* f = fopen("fat:/scmgen.txt", "w")) {
			fprintf(f, "handle=%d\n", handle);
			fclose(f);
		}
	}
	for (int i = 0; i < veh::MAX; ++i) {
		const auto* v = veh::get(i);
		if (!v || v->modelId != 492 || !v->generatedUnowned || v->npcDriver) continue;
		++seen;
		if (auto* f = fopen("fat:/scmgen.txt", "a")) {
			fprintf(f, "vb=%lu spawn=%d colours=%d,%d lock=%d\n",
			        (unsigned long)timing::vblanks(), seen, v->colPrim, v->colSec, v->access.lock);
			fclose(f);
		}
		veh::remove(i);
	}
	if (frame == 180) {
		if (auto* f = fopen("fat:/scmgen.txt", "a")) {
			fprintf(f, "total=%d heap=%d\n", seen, mem::check());
			fclose(f);
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMRAILTEST)
static void scmRailTest(int frame) {
	auto& vm = scm_host::vm();
	if (frame == 1) { cutscene::stop(); vm.setRandomTrains(false); }
	if (frame == 30) {
		player::teleport(2563.5f, 2264.6f, 2.6f, 0);
	}
	if (frame == 100) vm.setRandomTrains(true);
	if (frame < 40 || frame > 240 || frame % 20) return;
	if (auto* f = fopen("fat:/scmrail.txt", frame == 40 ? "w" : "a")) {
		int trains = 0;
		float speed = 0;
		for (int i = 0; i < veh::MAX; ++i) {
			const auto* v = veh::get(i);
			if (!v || v->cls != veh::CLS_TRAIN) continue;
			++trains;
			speed = v->speedFwd * 50;
		}
		fprintf(f, "%d enabled=%d trains=%d speed=%.2f heap=%d\n", frame, vm.rules().randomTrains, trains, speed, mem::check());
		fclose(f);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && (defined(SANOPENDREAS_SCMHITTEST) || defined(SANOPENDREAS_SCMWATERTEST))
static void scmHitTest(int frame) {
	if (frame == 1) cutscene::stop();
	if (frame < 35 || frame > 135) return;
	auto& h = scm_host::host();
	auto& damage = scm_host::vm().damage;
	using scm::Parent;
	static int a, b;
	if (frame == 35) {
		const auto& p = player::g;
		a = h.createCar(492, p.x + 3.f, p.y + 4.f, p.z + 1.f);
		b = h.createCar(492, p.x - 4.f, p.y + 4.f, p.z + 1.f);
		h.setCarHeading(a, 90);
		h.setCarHeading(b, 90);
#ifdef SANOPENDREAS_SCMWATERTEST
		h.setCarRules(b, scm::EntityRules::Strong, scm::EntityRules::Strong);
#endif
	}
	if (frame == 80) {
		h.warpPlayerIntoCar(a);
		h.setCarForwardSpeed(a, 16);
	}
	if (frame == 120) h.deleteCar(b);
	if (frame < 75 || frame % 5) return;
#ifdef SANOPENDREAS_SCMWATERTEST
	const char* path = "fat:/scmwater.txt";
#else
	const char* path = "fat:/scmhit.txt";
#endif
	if (auto* f = fopen(path, frame == 75 ? "w" : "a")) {
#ifdef SANOPENDREAS_SCMWATERTEST
		if (frame == 110) {
			veh::Vehicle probe{};
			probe.pos[0] = 3100;
			probe.pos[2] = -3;
			const bool wet = veh::cabinSubmerged(probe);
			probe.rules.flags = scm::EntityRules::Watertight;
			fprintf(f, "submerged=%d sealed=%d\n", wet, veh::cabinSubmerged(probe));
		}
#endif
		fprintf(f, "%d cars=%d,%d driver=%d speed=%.1f hp=%d,%d byCar=%d,%d byCJ=%d heap=%d\n",
		        frame, a, b, player::driving(), h.getCarSpeed(a), h.getCarHealth(a), h.getCarHealth(b),
		        damage.matches(Parent::Car, a, Parent::Car, b), damage.matches(Parent::Car, b, Parent::Car, a),
		        damage.matches(Parent::Car, b, Parent::Char, 1), mem::check());
		fclose(f);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMSTUCKTEST)
static void scmStuckTest(int frame) {
	if (frame == 1) cutscene::stop();
	static int car;
	auto& h = scm_host::host();
	if (frame == 35) car = h.createCar(492, player::g.x + 2, player::g.y, player::g.z);
	if (frame != 90) return;
	h.warpPlayerIntoCar(car);
	const int id = player::vehicleId();
	auto* v = veh::get(id);
	auto* f = fopen("fat:/scmstuck.txt", "w");
	if (!f) return;
	if (!v) { fprintf(f, "no car\n"); fclose(f); return; }
	const float right[] = {-1,0,0}, forward[] = {0,1,0}, down[] = {0,0,-1};
	veh::positionCutscene(id, v->pos[0], v->pos[1], v->pos[2], right, forward, down);
	scm::CarCheck check{};
	check.roofEnabled = true;
	check.watch(h, car, 1.f, 1500, 0, 0);
	check.tick(h, car, 1499);
	fprintf(f, "early=%d upside=%d\n", check.stuck(), h.isCarUpsideDown(car));
	check.tick(h, car, 501);
	fprintf(f, "stuck=%d roof2000=%d\n", check.stuck(), check.onRoof());
	check.tick(h, car, 1);
	fprintf(f, "roof2001=%d\n", check.onRoof());
	check.watch(h, car, 1.f, 1000, scm::CarCheck::Flipped, 8);
	check.tick(h, car, 2001);
	fprintf(f, "upright=%d stopped=%d reset=%d driver=%d heap=%d\n", v->up[2] > .99f,
	        h.getCarSpeed(car) == 0.f, !check.stuck() && !check.onRoof(), player::driving(), mem::check());
	fclose(f);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMNPCSTATTEST)
static void scmNpcStatTest(int frame) {
	if (frame==1) cutscene::stop();
	static int actor,car;
	auto& h=scm_host::host();
	if (frame==35) {
		const auto& g=player::g;
		actor=h.createChar(4,7,g.x+2,g.y,g.z);
		car=h.createCar(492,g.x,g.y+6,g.z+1);
		h.taskStay(actor,true);
	}
	if (frame!=105) return;
	auto* f=fopen("fat:/npcstat.txt","w");
	if (!f) return;
	const int before=h.getCharHealth(actor);
	h.setMaxHealth(actor,250);
	const int raised=h.getCharHealth(actor);
	h.setCharHealth(actor,300);
	const int capped=h.getCharHealth(actor);
	h.setMaxHealth(actor,80);
	const int lowered=h.getCharHealth(actor);
	auto& history=scm_host::vm().damage;
	using scm::Parent;
	history.record(Parent::Char,actor,Parent::Car,car);
	const bool outside=history.byChar(actor,1,&h);
	h.warpPlayerIntoCar(car);
	const bool inside=history.byChar(actor,1,&h);
	h.deleteCar(car);
	fprintf(f,"hp=%d,%d,%d,%d vehicle=%d,%d,%d heap=%d\n",before,raised,capped,lowered,
	        outside,inside,history.byChar(actor,1,&h),mem::check());
	fclose(f);
	h.deleteChar(actor);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMPOLICYTEST)
static void scmPolicyTest(int frame) {
	if (frame==1) cutscene::stop();
	if (frame<40 || frame>720) return;
	auto& h=scm_host::host();
	static int car,driver;
	static float x,y,z;
	static FILE* out;
	if (frame==40) {
		x=player::g.x; y=player::g.y+6; z=player::g.z+1;
		car=h.createCar(492,x,y,z);
		h.setCarHeading(car,90);
		driver=h.createChar(4,7,x,y-2,z);
		h.taskEnterDriver(driver,car,-1,true);
		out=fopen("fat:/policy.txt","w");
	}
	if (!out) return;
	if (frame==70) {
		h.setCruiseSpeed(car,4);
		h.driveTo(driver,car,x-160,y,z,18,scm::DriveMode::Straightline,-1,1);
	}
	if (frame==150) h.setCruiseSpeed(car,16);
	if (frame==255) h.setCruiseSpeed(car,0);
	if (frame==300) {
		h.carIdle(car);
		h.setCruiseSpeed(car,10);
		h.tempDrive(driver,car,13,1000);
	}
	if (frame==360) h.tempDrive(0,car,9,800);
	if (frame==420) h.tempDrive(0,car,1,500);
	if (frame==465) {
		h.carPolicy(car,0x0466,true);
		h.carPolicy(car,0x073B,true);
		h.carPolicy(car,0x0428,true);
		h.directDistance(car,15);
		h.convoy(car,true);
		h.carWander(car);
	}
	if (frame==525) {
		h.carIdle(car);
		h.carPolicy(car,0x0428,false);
		h.freezeCar(car,true);
		scm::CarCheck check{};
		check.watch(h,car,1.f,500,scm::CarCheck::Stuck,8);
		check.tick(h,car,500);
		const bool paused=check.stuck();
		h.freezeCar(car,false);
		check.tick(h,car,1000);
		fprintf(out,"frozen=%d recovered=%d\n",paused,!check.stuck());
	}
	if (frame==555) {
		h.deleteCar(car);
		car=h.createCar(593,x+20,y,z+30);
		h.carMission(driver,car,0,36,8,0);
	}
	if (frame==585) h.tempDrive(driver,car,15,1000);
	if (frame==630) h.tempDrive(0,car,17,1200);
	if (frame==705) h.carIdle(car);
	if (frame%15 && frame!=70 && frame!=40) return;
	float a=0,b=0,c=0;
	h.getCarPos(car,a,b,c);
	fprintf(out,"f=%d seat=%d pos=%.2f,%.2f speed=%.2f temp=%d drive=%d wander=%d heap=%d\n",
	        frame,h.driverOf(car)==driver,a-x,b-y,h.getCarSpeed(car),h.walkActive(driver,0x06C7),
	        h.walkActive(driver,0x05D1),h.walkActive(driver,0x05D2),mem::check());
		if (frame>=555) fprintf(out,"plane=%d height=%.2f heading=%.2f\n",frame,c-z,h.getCarHeading(car));
	if (frame==720) {
		fprintf(out,"policyVerified=%d\n",h.driverOf(car)==driver);
		fclose(out); out=nullptr;
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMESCORTTEST)
static void scmEscortTest(int frame) {
	if (frame == 1) cutscene::stop();
	if (frame < 30 || frame > 810) return;
	auto& h = scm_host::host();
	static int car, lead, actor, driver, replacement, obstacle, craft;
	static float x, y, z;
	if (frame == 30) {
		x = player::g.x; y = player::g.y + 6.f; z = player::g.z + 1.f;
		car = h.createCar(492, x, y, z);
		lead = h.createCar(492, x - 18, y, z);
		h.setCarHeading(car, 90);
		h.setCarHeading(lead, 90);
		actor = h.createChar(4, 7, x, y - 2, z);
		driver = h.createChar(4, 7, x - 18, y - 2, z);
		h.taskEnterDriver(actor, car, -1, true);
		h.taskEnterDriver(driver, lead, -1, true);
	}
	if (frame==45) {
		obstacle=h.createCar(492,x-11,y,z);
		h.setCarHeading(obstacle,90);
	}
	if (frame == 60) {
		h.taskDrive(driver, lead, x - 48, y + 12, z, 5);
		h.carEscort(car, lead, scm::Escort::Rear);
	}
	if (frame==210) h.deleteCar(obstacle);
	if (frame==180) h.carEscort(car,lead,scm::Escort::Right);
	if (frame==210) h.carEscort(car,lead,scm::Escort::Left);
	if (frame==240) h.carEscort(car,lead,scm::Escort::Front);
	if (frame==270) h.followCar(car,lead,12);
	if (frame==315) h.carMission(actor,car,lead,52,8,2);
	if (frame==345) h.carMission(0,car,0,17,0,-1);
	if (frame == 390) {
		h.deleteCar(lead);
		replacement = h.createCar(492, x - 45, y, z);
	}
	if (frame==465) {
		h.deleteCar(replacement);
		h.deleteCar(car);
		craft=h.createCar(487,x+15,y,z+15);
		h.carMission(actor,craft,0,40,8,0);
	}
	if (frame==525) h.carMission(0,craft,0,42,0,-1);
	if (frame==570) h.carMission(0,craft,0,11,0,-1);
	if (frame==585) {
		h.deleteCar(craft);
		craft=h.createCar(593,x+20,y,z+30);
		h.carMission(actor,craft,0,36,8,0);
	}
	if (frame==660) h.carMission(0,craft,0,0,0,-1);
	if (frame==690) {
		h.deleteCar(craft);
		craft=h.createCar(430,500,-2600,0);
		h.carMission(actor,craft,0,64,6,0);
	}
	if (frame==750) h.carMission(0,craft,0,21,0,-1);
	if (frame==795) h.carMission(0,craft,0,0,0,-1);
	if (frame % 15) return;
	if (frame>450) {
		float a=0,b=0,c=0;
		h.getCarPos(craft,a,b,c);
		if (auto* out=fopen("fat:/scmescort.txt","a")) {
			fprintf(out,"%d craft=%d pilot=%d active=%d xyz=%.1f,%.1f,%.1f heap=%d\n",
			        frame,craft,h.driverOf(craft),h.walkActive(actor,0x06E1),a-x,b-y,c-z,mem::check());
			if (frame==810) fprintf(out,"fleetComplete=%d\n",!h.walkingToGoal(actor));
			fclose(out);
		}
		return;
	}
	float cx = 0, cy = 0, lx = 0, ly = 0, height;
	h.getCarPos(car, cx, cy, height);
	h.getCarPos(lead, lx, ly, height);
	if (auto* f = fopen("fat:/scmescort.txt", frame == 30 ? "w" : "a")) {
		fprintf(f, "%d driver=%d lead=%d replacement=%d rear=%d right=%d car=%.1f,%.1f target=%.1f,%.1f speed=%.2f heap=%d block=%d obs=%d left=%d front=%d follow=%d mission=%d\n",
		        frame, h.driverOf(car), lead, replacement, h.walkActive(actor, 0x05F3), h.walkActive(actor, 0x05F2),
		        cx-x, cy-y, lx-x, ly-y, h.getCarSpeed(car), mem::check(),h.blockingCar(car),obstacle,
		        h.walkActive(actor,0x05F1),h.walkActive(actor,0x05F4),h.walkActive(actor,0x07F8),h.walkActive(actor,0x06E1));
		if (frame==450) fprintf(f,"escortDone=%d\n",h.driverOf(car)==actor && !h.walkingToGoal(actor));
		fclose(f);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMROADTEST)
static void scmRoadTest(int frame) {
	if (frame == 1) cutscene::stop();
	if (frame < 30 || frame > 150) return;
	auto& h = scm_host::host();
	static int car, actor;
	static float x, y;
	if (frame == 30) {
		x = player::g.x;
		y = player::g.y + 6.f;
		car = h.createCar(492, x, y, player::g.z + 1.f);
		actor = h.createChar(4, 7, x, y - 2.f, player::g.z);
		h.taskEnterDriver(actor, car, -1, true);
		h.setCarRouteSeed(car, 123);
		h.setCarTraction(car, .85f);
	}
	if (frame == 60) {
		h.faceCar(car, x - 100.f, y);
		h.setCarForwardSpeed(car, 4.f);
		h.carWander(car);
	}
	if (frame == 120) h.carIdle(car);
	if (frame % 15) return;
	float cx = 0, cy = 0, z;
	h.getCarPos(car, cx, cy, z);
	if (auto* f = fopen("fat:/scmroad.txt", frame == 30 ? "w" : "a")) {
		fprintf(f, "%d driver=%d wander=%d car=%.1f,%.1f heading=%.1f speed=%.2f heap=%d\n",
		        frame, h.driverOf(car), h.walkActive(actor, 0x05D2), cx-x, cy-y, h.getCarHeading(car),
		        h.getCarSpeed(car), mem::check());
		fclose(f);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMDUCKTEST)
static void scmDuckTest(int frame) {
	if (frame == 1) cutscene::stop();
	static int actor, other;
	auto& h = scm_host::host();
	using A = scm::Attitudes;
	if (frame == 35) {
		actor = h.createChar(4, 7, player::g.x + 2, player::g.y, player::g.z);
		other = h.createChar(25, 7, player::g.x + 5, player::g.y, player::g.z);
	}
	if (frame != 80 && frame != 94 && frame != 115) return;
	auto* f = fopen("fat:/scmduck.txt", frame == 80 ? "w" : "a");
	if (!f) return;
	for (int i=0; i<peds::MAX; ++i) {
		peds::Info q{};
		if (peds::info(i,q) && q.modelId==7)
			fprintf(f,"fr=%d i=%d task=%d target=%d pos=%d,%d,%d\n",frame,i,q.task,q.target,int(q.x),int(q.y),int(q.z));
	}
	if (frame == 80) {
		h.taskWalk(actor, player::g.x + 2, player::g.y + 5, player::g.z, 4, 0x05D3, -1);
		h.toggleDuck(actor, true);
		fprintf(f, "actors=%d,%d duck=%d walking=%d\n", actor, other, h.ducking(actor), h.walkActive(actor, 0x05D3));
	} else if (frame == 94) {
		fprintf(f, "movingClip=%d duck=%d\n", int(h.animationCommand(actor, 0x0611, "GunCrouchFwd", 0)), h.ducking(actor));
		h.taskClear(actor);
		h.changeAttitude(actor, A::Hate, 25, false);
	} else {
		fprintf(f, "cleared=%d attack=%d\n", !h.ducking(actor), h.walkActive(actor, 0x05E2));
		h.changeAttitude(actor, A::Like, 25, false);
		fprintf(f, "peace=%d\n", !h.walkActive(actor, 0x05E2));
		h.taskKillChar(actor, 1);
		h.changeAttitude(actor, A::Respect, 0, false);
		fprintf(f, "explicit=%d heapok=%d\n", h.walkActive(actor, 0x05E2), mem::check());
	}
	fclose(f);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMLOCKTEST)
static void scmLockTest(int frame) {
	if (frame == 1) cutscene::stop();
	static int car, actor;
	auto& h = scm_host::host();
	if (frame == 35) {
		car = h.createCar(492, player::g.x + 2, player::g.y, player::g.z);
		actor = h.createChar(4, 7, player::g.x + 3, player::g.y, player::g.z);
	}
	if (frame < 85 || frame > 89) return;
	auto* f = fopen("fat:/scmlocks.txt", frame == 85 ? "w" : "a");
	if (!f) return;
	if (frame == 85) {
		h.openCarDoor(car, 2);
		h.setCarLock(car, 6);
		fprintf(f, "forceShut=%d closed=%d\n", h.carLock(car), h.carDoorInfo(car, 2).ratio == 0);
		h.openCarDoor(car, 2);
		h.setCarLock(car, 7);
		const int driver = h.createDriver(car, 4, 7);
		const int duplicate = h.createDriver(car, 4, 7);
		fprintf(f, "driver=%d seated=%d duplicate=%d\n", driver, h.driverOf(car), duplicate);
		h.deleteChar(driver);
		h.taskEnterDriver(1, car, 5000, false);
		h.taskEnterPassenger(actor, car, 5000, 0);
		fprintf(f, "car=%d actor=%d lock=%d closed=%d player=%d npc=%d\n", car, actor, h.carLock(car),
		        h.carDoorInfo(car, 2).ratio == 0, player::driving(), h.passengerBusy(actor));
		h.setCarLock(car, 3);
		h.taskEnterPassenger(actor, car, 5000, 0);
		fprintf(f, "npcAllowed=%d\n", h.passengerBusy(actor));
		h.setCarLock(car, 2);
		h.warpPlayerIntoCar(car);
		h.setCarLights(car, true);
	} else {
		const auto* v = veh::get(player::vehicleId());
		fprintf(f, "frame=%d driving=%d npc=%d lights=%d heapok=%d\n", frame, player::driving(),
		        h.passengerBusy(actor), v ? int(v->lights) : -1, mem::check());
		if (frame == 86) h.forceCarLights(car, 1);
		if (frame == 87) h.forceCarLights(car, 0);
		if (frame == 88) h.setCarLights(car, false);
		if (frame == 89) fprintf(f, "lockDone=%d\n", mem::check());
	}
	fclose(f);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMDAMAGETEST)
static void scmDamageTest(int frame) {
	if (frame == 1) cutscene::stop();
	static int car;
	auto& h = scm_host::host();
	if (frame == 35) car = h.createCar(492, player::g.x + 2, player::g.y, player::g.z);
	if (frame != 85) return;
	auto* f = fopen("fat:/scmdamage.txt", "w");
	if (!f) return;
	using Action = scm::PartAction;
	h.fixCar(car);
	h.setDoorRatio(car, 2, .5f);
	h.setTyreBurst(car, 0, true);
	h.setTyreBurst(car, 3, true);
	h.changeCarPart(car, false, 2, Action::Damage, false);
	h.changeCarPart(car, true, 5, Action::Remove, true);
	auto d = h.carDoorInfo(car, 2);
	fprintf(f, "car=%d ratio=%d damaged=%d missing=%d tyres=%d%d%d%d\n", car, int(d.ratio * 100),
	        d.damaged, d.missing, h.tyreBurst(car, 0), h.tyreBurst(car, 1), h.tyreBurst(car, 2), h.tyreBurst(car, 3));
	h.changeCarPart(car, false, 2, Action::Remove, false);
	h.openCarDoor(car, 2);
	d = h.carDoorInfo(car, 2);
	fprintf(f, "removed=%d ratio=%d\n", d.missing, int(d.ratio * 100));
	h.changeCarPart(car, false, 2, Action::Repair, false);
	h.setTyreBurst(car, 0, false);
	h.setTyreBurst(car, 7, false);
	fprintf(f, "door=%d body=%d tyres=%d%d\n", h.carDoorInfo(car, 2).damaged, h.carVisiblyDamaged(car),
	        h.tyreBurst(car, 0), h.tyreBurst(car, 3));
	h.changeCarPart(car, true, 5, Action::Repair, false);
	fprintf(f, "body=%d rear=%d\n", h.carVisiblyDamaged(car), h.tyreBurst(car, 3));
	h.fixCar(car);
	fprintf(f, "rear=%d heapok=%d\n", h.tyreBurst(car, 3), mem::check());
	fclose(f);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && (defined(SANOPENDREAS_SCMGARAGETEST) || defined(SANOPENDREAS_SCMTUNINGTEST))
static void scmGarageTest(int frame) {
	if (frame == 1) { cutscene::stop(); dbg::opts.peds = false; }
	if (frame < 30) return;
	auto& host=scm_host::host();
	auto& bays=scm_host::garages();
	static int car, stage, checks, parked=-1;
	const auto* pay=bays.doorAt(2071*8,-1831*8,15*8);
	const auto* home=bays.doorAt(2505*8,-1691*8,14*8);
	if (stage==8 || !pay || !home) return;
	if (!car) car=host.createCar(492,player::g.x+2,player::g.y,player::g.z);
	if (!stage && car) {
		host.warpPlayerIntoCar(car);
		if (!player::driving()) return;
		host.freezeCar(car,true);
		host.setCarPos(car,2064,-1831,13.5f);
		host.setCarHealth(car,600);
		player::g.money=100;
		player::setWantedLevel(1);
		stage=1;
	} else if (stage==1 && bays.repairing>=0 && !pay->lift) {
		if (player::g.money==100 && host.getCarHealth(car)==600) checks++;
		stage=2;
	} else if (stage==2 && host.takeRespray(car)) {
		if (!pay->lift && !player::g.money && host.getCarHealth(car)==1000 && !host.takeRespray(car)) checks++;
		if (!player::g.wantedLevel && player::suspendedStars()==1) checks++;
		player::registerCrime(player::CRIME_DAMAGED_PED);
		if (player::g.wantedLevel==1) checks++;
		stage=3;
	} else if (stage==3 && pay->lift==scm::Garage::Travel) {
		player::setWantedLevel(0);
		for (auto& g:bays.entries) if (&g==pay) { g.type=1; g.target=car; }
		stage=9;
	} else if (stage==9) {
		if (pay->lift==scm::Garage::Travel) checks++;
		player::leaveVehicleNow();
		veh::setDriver(scm_host::garageVehicle(car),false);
		player::teleport(2076,-1831,13.5f,0,true);
		stage=10;
	} else if (stage==10 && !pay->lift) {
		if (host.doesCarExist(car) && pay->target==car) checks++;
		host.deleteCar(car);
		for (auto& g:bays.entries) if (&g==pay) g.reset();
		player::teleport(2505,-1687,13.5f,0,true);
		parked=veh::spawn(vehdata::findModel(562),2505.5f,-1695,13.5f,0);
		if (auto* v=veh::get(parked)) {
			v->playerOwned=true;
			v->colPrim=7;
			v->mods.fitted[2]=148;
			veh::setPaint(parked,1);
		}
		stage=4;
	} else if (stage==4 && home->lift==scm::Garage::Travel && bays.stored[0].model==562) {
		if (bays.live[0]==parked+1 && bays.stored[0].primary==7) checks++;
		save::Progress p{};
		memcpy(p.cars,bays.stored,sizeof p.cars);
		memcpy(p.tuning,bays.tuning,sizeof p.tuning);
		if (save::read(p,8)==save::ReadStatus::MISSING && save::write(p,8)) {
			p.cars[0]={};
			p.tuning[0]={};
			if (save::read(p,8)==save::ReadStatus::OK && p.cars[0].model==562 && p.cars[0].primary==7 &&
			    p.tuning[0].parts[2]==148 && p.tuning[0].paint==2) checks++;
			save::removeSlot(8);
		}
		player::teleport(2505,-1665,13.5f,0,true);
		stage=5;
	} else if (stage==5 && !home->lift) {
		if (!bays.live[0] && bays.stored[0].model==562) checks++;
		player::teleport(2505,-1687,13.5f,0,true);
		stage=6;
	} else if (stage==6 && home->lift==scm::Garage::Travel && bays.live[0]) {
		const auto* v=veh::get(bays.live[0]-1);
		if (v && v->modelId==562 && v->colPrim==7 && v->mods.fitted[2]==148 && v->paintApplied && v->paintIndex==1) checks++;
		player::teleport(2505,-1691,13.5f,0,true);
		for (auto& g:bays.entries) if (&g==home) g.door=scm::Garage::Closed;
		stage=7;
	} else if (stage==7) {
		if (home->lift==scm::Garage::Travel) checks++;
		for (auto& g:bays.entries) if (&g==home) g.door=scm::Garage::Auto;
		stage=8;
	}
	if (stage==8 || frame%15==0) {
		if (auto* f=fopen("fat:/scmgarage.txt","a")) {
			fprintf(f,"%s checks=%d stage=%d f=%d lift=%d home=%d car=%d cash=%d repair=%d heap=%d\n",
			        stage==8?"tuned1":"pending",checks,stage,frame,pay->lift,home->lift,bays.stored[0].model,
			        player::g.money,bays.repairing,mem::check());
			fclose(f);
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMRESTARTTEST)
static void scmRestartTest(int frame) {
	if (frame == 1) cutscene::stop();
	if (frame < 35) return;
	auto& vm = scm_host::vm();
	auto& g = player::g;
	static int phase;
	static uint8_t code[96];
	auto run = [&](bool arrest) {
		unsigned n = 0;
		auto word = [&](unsigned v) { code[n++] = v; code[n++] = v >> 8; };
		auto number = [&](int v) { code[n++] = scm::PARAM_INT8; code[n++] = v; };
		auto real = [&](float v) { code[n++] = scm::PARAM_FLOAT; memcpy(code+n, &v, 4); n += 4; };
		if (arrest) {
			word(0x08DE); number(0);
			word(0x016E); real(g.x + 2); real(g.y); real(g.z); real(90);
		} else {
			word(0x08DD); number(1);
			word(0x09FF); real(g.x - 2); real(g.y); real(g.z);
			word(0x0970);
		}
		word(0x004E);
		if (vm.openBuffer(code, n, 1024, false)) vm.startThread(0);
	};
	auto log = [&](const char* stage) {
		if (auto* f = fopen("fat:/scmrestart.txt", phase ? "a" : "w")) {
			fprintf(f, "%s frame=%d x=%.2f y=%.2f heading=%.2f hp=%.0f cash=%d stars=%d heap=%d\n",
			        stage, frame, g.x, g.y, g.heading, g.health, g.money, g.wantedLevel, mem::check());
			fclose(f);
		}
	};
	if (frame == 35) {
		g.money = 1000;
		run(true);
		log("start");
		phase = 1;
	} else if (phase == 1) {
		player::setWantedLevel(2);
		player::bust();
		log("arrest");
		phase = 2;
	} else if (phase == 2 && !player::isBusted() && !player::waitingCollision()) {
		log("released");
		run(false);
		phase = 3;
	} else if (phase == 3 && g.health <= 0 && frame > 40) {
		log("wasted");
		phase = 4;
	} else if (phase == 4) {
		vm.stopAllThreads();
		phase = 5;
	} else if (phase == 5 && g.health > 0 && !player::waitingCollision()) {
		log("revived");
		phase = 6;
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMCTRLTEST)
static void scmControlTest(int frame) {
	if (frame == 1) cutscene::stop();
	if (frame < 40 || frame > 240) return;
	auto& vm = scm_host::vm();
	auto& host = scm_host::host();
	static int actor, car;
	if (frame == 120) {
		const auto& g = player::g;
		actor = host.createChar(4, 7, g.x + 1, g.y, g.z);
		car = host.createCar(492, g.x - 3, g.y, g.z);
		col::invalidateObjects();
		host.loadCharCollision(actor, true);
		host.loadCarCollision(car, true);
	}
	if (frame == 150) {
		col::invalidateObjects();
		host.loadCharCollision(actor, false);
		host.loadCarCollision(car, false);
	}
	if (frame == 120 || frame == 149 || frame == 150) {
		if (auto* f = fopen("fat:/scmctrl.txt", "a")) {
			fprintf(f, "%d actor=%d car=%d pending=%d waitPed=%d waitCar=%d heap=%d\n", frame,
			        actor, car, col::nearPending(), host.charWaitingCollision(actor),
			        host.carWaitingCollision(car), mem::check());
			fclose(f);
		}
		if (frame == 150) { host.deleteChar(actor); host.deleteCar(car); }
	}
	if (frame == 40 || frame == 80) {
		static uint8_t code[40];
		unsigned n = 0;
		auto word = [&](unsigned v) { code[n++] = v; code[n++] = v >> 8; };
		auto number = [&](int v) { code[n++] = scm::PARAM_INT8; code[n++] = v; };
		word(0x0901); number(0); number(frame == 80);
		word(0x082A); number(0); number(frame == 40);
		word(0x07CC); number(0); number(0);
		word(0x01F7); number(0); number(frame == 40);
		word(0x01F0); number(frame == 40 ? 2 : 0);
		word(0x010D); number(0); number(6);
		word(0x004E);
		if (vm.openBuffer(code, n, 1024, false)) vm.startThread(0);
		player::scriptCrouch(false);
	}
	switch (frame) {
	case 45: case 105: input::debugHold(KEY_X); break;
	case 55: case 85: input::debugHold(KEY_R | KEY_X); break;
	case 70: input::debugHold(KEY_Y); break;
	case 175: {
		static const cutscene::Shot shot{{2490, -1660, 25}, {2495, -1665, 13}, 150, nullptr};
		cutscene::start(&shot, 1);
		break;
	}
	case 158: case 190: input::debugHold(KEY_B); break;
	case 210: {
		static const cutscene::Shot shot{{2490, -1660, 25}, {2495, -1665, 13}, 20, nullptr};
		cutscene::start(&shot, 1);
		break;
	}
	case 47: case 57: case 72: case 87: case 107: case 160: case 192: input::debugHold(0); break;
	}
	if (frame != 46 && frame != 56 && frame != 71 && frame != 86 && frame != 106 &&
	    frame != 159 && frame != 160 && frame != 191 && frame != 205 && frame != 235) return;
	if (auto* f = fopen("fat:/scmctrl.txt", frame == 46 ? "w" : "a")) {
		if (frame == 46 || frame == 86) {
			player::registerCrime(player::CRIME_DAMAGED_COP);
			fprintf(f, "%d stars=%d cap=%d ignore=%d pursuit=%d\n", frame, host.wantedLevel(),
			        vm.rules().maxWanted, vm.rules().policeIgnore, vm.rules().pursuit(host.wantedLevel()));
		}
		fprintf(f, "%d jump=%d crouch=%d request=%d rawY=%d skip=%d skipped=%d heap=%d\n",
		        frame, player::jumping(), player::isCrouching(), player::g.vehicleRequest,
		        host.isButtonPressed(0, 15), host.skipPressed(), host.cutsceneSkipped(), mem::check());
		fclose(f);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMMOUNTTEST)
static void scmMountTest(int frame) {
	if (frame == 1) cutscene::stop();
	if (frame < 30 || frame > 330) return;
	auto& host = scm_host::host();
	auto& vm = scm_host::vm();
	static int actor, car, object;
	static float x, y, z;
	if (frame == 30) {
		x = player::g.x; y = player::g.y + 6; z = player::g.z;
		actor = host.createChar(4, 7, x + 1, y, z);
		car = host.createCar(492, x, y, z + 1);
		host.setCarHeading(car, 0);
		object = host.createObject(-3, x + 3, y, z);
	}
	if (frame < 70) return;
	if (frame == 70) {
		static uint8_t code[192];
		unsigned n = 0;
		auto word = [&](unsigned v) { code[n++] = v; code[n++] = v >> 8; };
		auto number = [&](int v) { code[n++] = scm::PARAM_INT16; word(v); };
		auto real = [&](float v) { code[n++] = scm::PARAM_FLOAT; memcpy(code+n, &v, 4); n += 4; };
		auto wait = [&](int v) { word(1); number(v); };
		auto attach = [&](int op, int id) {
			word(op); number(actor); number(id); real(1); real(0); real(1);
			number(0); real(30); number(0);
		};
		attach(0x0464, car); wait(600);
		word(0x0175); number(car); real(90); wait(600);
		word(0x0465); number(actor); wait(1000);
		attach(0x04F4, object); wait(600);
		word(0x01BC); number(object); real(x+4); real(y); real(z); wait(600);
		word(0x06A5); number(actor); number(300); wait(5000);
		word(0x004E);
		if (vm.openBuffer(code, n, 1024, false)) vm.startThread(0);
	}
	if (frame % 15) return;
	float ax, ay, az;
	if (!host.getCharPos(actor, ax, ay, az)) return;
	const auto* m = host.mountFor(actor);
	if (auto* f = fopen("fat:/scmmount.txt", frame == 75 ? "w" : "a")) {
		fprintf(f, "%d kind=%d pos=%.2f,%.2f,%.2f heading=%.1f dive=%d heap=%d\n",
		        frame, m ? int(m->kind) : 0, ax-x, ay-y, az-z, host.getCharHeading(actor),
		        host.recoveryTask(actor) == 0x06A5, mem::check());
		fclose(f);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMFALLTEST)
static void scmFallTest(int frame) {
	if (frame == 1) cutscene::stop();
	if (frame < 30 || frame > 420) return;
	auto& host = scm_host::host();
	static int actor, last = -1;
	static float startX;
	static int overlay, probe=-1, pending;
	static bool held, cancelled, dived, fell;
	static scm::ActorState state{};
	if (frame == 30) actor = host.createChar(4, -1, player::g.x+1, player::g.y, player::g.z);
	if (frame == 45) {
		probe=peds::spawnScriptPed(-1,player::g.x-3,player::g.y,player::g.z);
		state.combat.upperOnly=true;
		if (probe>=0) peds::bindScriptActor(probe,4,nullptr,&state);
	}
	if (frame == 52) {
		pending=host.createChar(4,7,player::g.x,player::g.y+5,player::g.z);
		host.taskRecover(pending,0x05BB,false,0,0,-1);
		held=host.recoveryTask(pending)==0x05BB;
	}
	if (frame == 58) {
		host.taskClear(pending);
		cancelled=!host.recoveryTask(pending);
		host.deleteChar(pending);
	}
	if (frame == 60 && probe>=0) {
		auto* track=peds::scriptTrack(probe);
		const float pos[]={player::g.x,player::g.y,player::g.z};
		peds::scriptImpact(probe,5,pos);
		if (track && track->upper && !track->state && track->command(0x062E,nullptr,0x0A1A)==7) overlay=1;
	}
	if (frame < 70) return;
	float x, y, z;
	if (!host.getCharPos(actor, x, y, z)) return;
	auto& vm = scm_host::vm();
	if (frame == 70) {
		startX = x;
		static uint8_t code[192];
		unsigned n = 0;
		auto word = [&](unsigned v) { code[n++] = v; code[n++] = v >> 8; };
		auto number = [&](int v) { code[n++] = scm::PARAM_INT16; word(v); };
		auto real = [&](float v) { code[n++] = scm::PARAM_FLOAT; memcpy(code+n, &v, 4); n += 4; };
		auto global = [&] { code[n++] = scm::PARAM_GLOBAL_VAR; word(0); };
		auto key = [&](const char* v) { code[n++] = scm::PARAM_SHORT_STR; memcpy(code+n, v, strlen(v)); n += 8; };
		word(0x0615); global();
		word(0x05BB); number(-1); number(1); number(0);
		word(0x05B9); number(-1); number(200);
		word(0x05BB); number(-1); number(1); number(800);
		word(0x0673); number(-1); real(1); real(0); number(400);
		word(0x05C4); number(-1); number(500);
		word(0x0616); global();
		word(0x0618); number(actor); global();
		word(0x05BB); number(1); number(0); number(300);
		word(0x0A1A); number(actor); key("handsup"); key("ped"); real(8);
		number(1); number(1); number(1); number(0); number(450);
		word(1); number(14000);
		word(0x004E);
		if (vm.openBuffer(code, n, 1024, false)) vm.startThread(0);
		return;
	}
	const int op = host.recoveryTask(actor);
	if (op==0x05BB && host.recoveryTask(1)==0x05BB) fell=true;
	if ((last&65535)==0x0673 && !op) dived=fabsf(x-startX-2.f)<.1f;
	const bool upper = host.animationCommand(actor, 0x062E, nullptr, 0x0A1A) == 1;
	const bool hands = host.animationCommand(actor, 0x062E, nullptr, 0x05C4) == 1;
	const int cjTask = host.recoveryTask(1);
	const int mask = op + (upper ? 65536 : 0) + (hands ? 131072 : 0) + (cjTask ? 262144 : 0);
	if (mask == last && frame != 420) return;
	if (auto* f = fopen("fat:/scmfall.txt", last < 0 ? "w" : "a")) {
		fprintf(f, "%d vb=%lu op=%04X cj=%04X upper=%d hands=%d dx=%.2f heading=%.0f heap=%d\n",
		        frame, (unsigned long)timing::vblanks(), op, cjTask, upper, hands, x - startX, host.getCharHeading(actor), mem::check());
		fclose(f);
		last = mask;
	}
	if (frame==420) {
		auto* track=probe>=0 ? peds::scriptTrack(probe) : nullptr;
		if (auto* f=fopen("fat:/scmfall.txt","a")) {
			fprintf(f,"overlay=%d released=%d held=%d cancelled=%d recoveryOK=%d\n",
			        overlay,track && !track->upper,held,cancelled,
			        overlay && track && !track->upper && held && cancelled && fell && dived && !op && !cjTask);
			fclose(f);
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMACTIONTEST)
static void scmActionTest(int frame) {
	if (frame == 1) cutscene::stop();
	if (frame < 30 || frame > 360) return;
	auto& host = scm_host::host();
	static int actor, last = -1;
	static float ground, peak;
	if (frame == 30) {
		actor = host.createChar(4, 7, player::g.x + 1, player::g.y, player::g.z);
		host.setCharHeading(actor, 0);
	}
	if (frame < 70) return;
	float x, y, z;
	if (!host.getCharPos(actor, x, y, z)) return;
	if (frame == 70) {
		ground = z;
		static uint8_t code[160];
		unsigned n = 0;
		auto word = [&](unsigned v) { code[n++] = v; code[n++] = v >> 8; };
		auto number = [&](int v) { code[n++] = scm::PARAM_INT16; word(v); };
		auto task = [&](int op) { word(op); number(actor); };
		auto wait = [&](int ms) { word(1); number(ms); };
		task(0x05BC); number(1); wait(2300);
		task(0x05C5); number(700); wait(1000);
		task(0x04EB); number(1); wait(600);
		task(0x04EB); number(0); wait(200);
		task(0x05C8); wait(900);
		task(0x05C3); wait(900);
		task(0x05BD); number(500); wait(800);
		task(0x05BE); wait(1500);
		word(0x004E);
		auto& vm = scm_host::vm();
		if (vm.openBuffer(code, n, 1024, false)) vm.startThread(0);
		return;
	}
	if (z - ground > peak) peak = z - ground;
	auto active = [&](int op) { return host.animationCommand(actor, 0x062E, nullptr, op) == 1; };
	const int state = host.inAir(actor) ? 7 : host.jumping(actor) ? 1 : host.ducking(actor) ? 2 : active(0x05C8) ? 3 :
	                  active(0x05C3) ? 4 : active(0x05BD) ? 5 : host.isCharDead(actor) ? 6 : 0;
	if (state == last && frame != 360) return;
	if (auto* f = fopen("fat:/scmaction.txt", last < 0 ? "w" : "a")) {
		fprintf(f, "%d state=%d dz=%.2f peak=%.2f hp=%d heap=%d\n", frame, state, z-ground, peak,
		        host.getCharHealth(actor), mem::check());
		fclose(f);
		last = state;
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMPAIRTEST)
static void scmPairTest(int frame) {
	if (frame==1) cutscene::stop();
	if (frame<55 || frame>450) return;
	auto& h=scm_host::host();
	auto& vm=scm_host::vm();
	static int a,b;
	static bool front,behind,first,second,paired,stopped,wander;
	static float x,y;
	if (frame==55) {
		const auto& g=player::g;
		a=h.createChar(4,-1,g.x+1.5f,g.y,g.z);
		b=h.createChar(4,-1,g.x+1.5f,g.y+1.1f,g.z);
		h.setCharHeading(a,0);
		front=h.spots(a,b,true);
		h.setCharHeading(a,180);
		behind=h.spots(a,b,false) && !h.spots(a,b,true);
		static uint8_t code[128];
		unsigned n=0;
		auto word=[&](int v) { code[n++]=v; code[n++]=v>>8; };
		auto number=[&](int v) { code[n++]=scm::PARAM_INT16; word(v); };
		word(0x060A); number(4); code[n++]=scm::PARAM_GLOBAL_VAR; word(128);
		word(0x0677); number(a); number(b); number(1); number(1);
		word(1); number(3900);
		word(0x0823); number(a); number(b);
		const float ratio=1;
		code[n++]=scm::PARAM_FLOAT; memcpy(code+n,&ratio,4); n+=4; number(2);
		word(1); number(3000);
		word(0x05DE); number(a);
		word(0x004E);
		if (vm.openBuffer(code,n,1024,false)) vm.startThread(0);
	}
	static bool moved;
	if (frame<=380) {
		auto clip=[&](int id,const char* name) { return h.animationCommand(id,0x0611,name,0)==1; };
		first|=clip(a,"IDLE_chat") && clip(b,"IDLE_stance");
		second|=clip(b,"IDLE_chat") && clip(a,"IDLE_stance");
		if (!paired && clip(a,"hndshkca") && clip(b,"hndshkcb")) {
			paired=true;
			h.taskClear(b);
		} else if (paired && !clip(a,"hndshkca") && !clip(b,"hndshkcb")) stopped=true;
		float px,py,z;
		h.getCharPos(a,px,py,z);
		if (!wander && h.walkActive(a,0x05DE)) { wander=true; x=px; y=py; }
		if (frame==380) moved=wander && (px-x)*(px-x)+(py-y)*(py-y)>.25f;
	}
	static bool encounter,released;
	static unsigned friends;
	if (frame==380) {
		h.deleteChar(a); h.deleteChar(b);
		h.removeAnimation("gangs");
		friends=peds::debugFriends(vm.globalInt(128));
		encounter=peds::debugEncounter(true);
	}
	if (frame>380 && !released) released=peds::debugEncounter(false);
	if (frame==450) {
		if (auto* f=fopen("fat:/pair.txt","w")) {
			fprintf(f,"events=%u meet=%d released=%d pairFront=%d rear=%d lead=%d reply=%d greeting=%d stopped=%d wander=%d moved=%d heap=%d\n",
			        friends,encounter,released,front,behind,first,second,paired,stopped,wander,moved,mem::check());
			fclose(f);
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMSOCIALTEST)
static bool headPoseTest() {
	const anim::Node nodes[] = {{-1, 0}, {0, 5}, {1, 8}, {0, 21}};
	const anim::Skeleton skel{4, nodes, nullptr, nullptr, nullptr, nullptr};
	s32 pose[4][12]{};
	for (auto& m : pose) m[0] = m[4] = m[8] = 4096;
	pose[1][9] = 4096;
	pose[2][9] = 8192;
	scriptanim::Track track{};
	track.headYaw = 8192;
	track.turnHead(&skel, pose[0]);
	return pose[1][9] == 4096 && pose[1][10] == 0 && pose[2][9] == 4096 &&
	       pose[2][10] == 4096 && pose[2][1] == 4096 && pose[3][0] == 4096;
}

static void scmSocialTest(int frame) {
	if (frame == 1) cutscene::stop();
	if (frame < 30 || frame > 360) return;
	auto& host = scm_host::host();
	static int actor, last = -1;
	if (frame == 30) actor = host.createChar(4, 7, player::g.x+1, player::g.y, player::g.z);
	if (frame == 70) {
		static uint8_t code[128];
		unsigned n = 0;
		auto word = [&](unsigned v) { code[n++] = v; code[n++] = v >> 8; };
		auto number = [&](int v) { code[n++] = scm::PARAM_INT16; word(v); };
		auto real = [&](float v) { code[n++] = scm::PARAM_FLOAT; memcpy(code+n, &v, 4); n += 4; };
		word(0x0729); number(1); number(1);
		word(0x06A9); number(1); real(player::g.x + 10); real(player::g.y); real(player::g.z); number(1500);
		word(0x0677); number(actor); number(1); number(1); number(1);
		word(0x0967); number(1); number(800);
		word(0x0967); number(actor); number(-1);
		word(1); number(3500);
		word(0x0968); number(actor);
		word(0x0729); number(1); number(0);
		word(1); number(2600);
		word(0x05C4); number(actor); number(1200);
		word(1); number(1700);
		word(0x004E);
		auto& vm = scm_host::vm();
		if (vm.openBuffer(code, n, 1024, false)) vm.startThread(0);
	}
	if (frame <= 70) return;
	auto phone = [&](const char* name) { return host.animationCommand(1, 0x0611, name, 0) != 0; };
	auto task = [&](int id, int op) { return host.animationCommand(id, 0x062E, nullptr, op) == 1; };
	const int phase = phone("phone_in") ? 1 : phone("phone_talk") ? 2 : phone("phone_out") ? 3 : 0;
	const int faces = task(1, 0x0967) + 2 * task(actor, 0x0967);
	const int body = task(actor, 0x0677) + 2 * task(actor, 0x05C4);
	const int yaw = cj::scriptTrack().headYaw;
	const int mask = phase + 4 * faces + 16 * body + (yaw ? 64 : 0);
	if (mask == last && frame != 360) return;
	if (auto* f = fopen("fat:/scmsocial.txt", last < 0 ? "w" : "a")) {
		fprintf(f, "%d phone=%d faces=%d body=%d yaw=%d pose=%d heap=%d\n", frame, phase, faces, body, yaw, headPoseTest(), mem::check());
		fclose(f);
		last = mask;
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMDRIVEMODETEST)
static void scmDriveModeTest(int f) {
	if (f==1) cutscene::stop();
	static int actor,car;
	static float x,y,z;
	static FILE* out;
	auto& h=scm_host::host();
	if (f==40) {
		x=player::g.x; y=player::g.y+6; z=player::g.z;
		car=h.createCar(492,x,y,z+1);
		h.setCarHeading(car,90);
		actor=h.createChar(4,7,x,y-2,z);
		h.taskEnterDriver(actor,car,-1,true);
		out=fopen("fat:/drive.txt","w");
	}
	if (!out) return;
	if (f==100) h.driveTo(actor,car,x-10,y,z,6,scm::DriveMode::Normal,-1,0);
	if (f==260) h.driveTo(actor,car,x-20,y,z,6,scm::DriveMode::Accurate,-1,1);
	if (f==420) h.raceCar(car,x-30,y,z);
	if (f==540) h.carWander(car);
	if (f==740) h.carIdle(car);
	if (f%20==0 || f==259 || f==419 || f==539 || f==739) {
		float a=0,b=0,c=0;
		h.getCarPos(car,a,b,c);
		fprintf(out,"f=%d cm=%d,%d speed=%d seat=%d drive=%d race=%d wander=%d\n",
		        f,int((a-x)*100),int((b-y)*100),int(h.getCarSpeed(car)*100),h.driverOf(car)==actor,
		        h.walkActive(actor,0x05D1),h.walkActive(actor,0x0704),h.walkActive(actor,0x05D2));
	}
	if (f==780) {
		fprintf(out,"driveDone=%d heap=%d\n",!h.walkingToGoal(actor),mem::check());
		fclose(out); out=nullptr;
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_CHATTEST)
// Compare the root, pelvis and both legs with the same idle frame before,
// during and after the gesture. Also require real upper-body motion.
static bool chatPoseTest(const anim::Skeleton* sk,const char* idle,const char* name) {
	mem::Scratch scratch;
	auto* sets=(pedanim::Set*)scratch.alloc(2*sizeof(pedanim::Set));
	const int words=12*sk->numBones;
	auto* a=(s32*)scratch.alloc(2*words*sizeof(s32));
	if (!sets || !a) return false;
	auto* b=a+words;
	new (&sets[0]) pedanim::Set{};
	new (&sets[1]) pedanim::Set{};
	const cj::Clip base={idle,1.f,true,false,false,false,0.f};
	bool ok=true, moved=false;
	for (int frame=0;frame<20 && ok;++frame) {
		pedanim::pose(sets[0],sk,&base,1,2);
		if (frame>=2 && frame<15) ok=pedanim::gesture(sets[1],sk,idle,name,true,2);
		else pedanim::pose(sets[1],sk,&base,1,2);
		for (int i=0;i<2;++i) {
			pedanim::advance(sets[i],sk,2);
			pedanim::evaluate(sets[i],sk,i ? b : a);
		}
		for (int i=0;i<sk->numBones;++i) {
			const int id=sk->nodes[i].boneId;
			const bool same=!memcmp(a+i*12,b+i*12,12*sizeof(s32));
			if (id==0 || id==1 || (id>=41 && id<=54) || frame==19) ok &= same;
			if (id==24 || id==34) moved |= !same;
		}
	}
	for (int i=0;i<2;++i) pedanim::reset(sets[i]);
	return ok && moved;
}
static void chatTest(int f) {
	static int passed;
	if (f==1) cutscene::stop();
	if (f<35 || f>=43) return;
	static const char* const names[]={"IDLE_chat","endchat_01","endchat_02","fucku"};
	const char* name=names[(f-35)%4];
	const char* idle=f<39 ? "IDLE_stance" : "woman_idlestance";
	bool ok=false;
	for (int i=0;i<pedmodel::MAX;++i) if (pedmodel::ready(i)) {
		ok=chatPoseTest(pedmodel::get(i)->skel,idle,name);
		break;
	}
	if (ok) ++passed;
	if (auto* out=fopen("fat:/chat-test.txt",f==35 ? "w" : "a")) {
		fprintf(out,"%s %s ok=%d\n",idle,name,ok);
		if (f==42) fprintf(out,"chatPassed=%d heap=%d\n",passed,mem::check());
		fclose(out);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMSCENETEST)
static void scmSceneTest(int f) {
	if (f==155) player::teleport(2090,2405,10.82f,0,true);
	if (f==255) {
		if (auto* file=fopen("fat:/scene15.txt","a")) {
			const auto& e=scm_host::vm().events;
			int parked=0;
			for (int id=0;id<veh::MAX;++id) {
				const auto* v=veh::get(id);
				if (v && v->generatedUnowned && !v->playerOwned && fabsf(v->pos[2]-9.82f)<3 &&
				    fabsf(v->pos[0]-2090)<20 && fabsf(v->pos[1]-2405)<15) ++parked;
			}
			fprintf(file,"yolo=%d deck=%d parked=%d heap=%d garageCheck=%d\n",missions::yoloMode(),
			        e.parkingLevel,parked,mem::check(),e.parkingLevel==0 && parked>0 && mem::check());
			fclose(file);
		}
	}
	if (f==1) cutscene::stop();
	static int actor,car;
	static bool owned,played,locked,finished,bankReady,bankPlayed;
	static bool protectedHp, idle, stayed, named, cue, shopVoice;
	if (f>=105 && f<150 && !shopVoice) {
		const auto clip=scm::VoiceClip::speech(155,333);
		auto& audioHost=scm_host::host();
		if (audioHost.sampleReady(clip.bank,clip.sample))
			shopVoice=audioHost.playVoice(5,clip.bank,clip.sample,nullptr) && audioHost.voicePlaying(5);
	}
	if (f>=85 && f<145 && !cue) {
		const auto sound=scm::ScriptEvent::clip(1058);
		auto& audioHost=scm_host::host();
		if (audioHost.sampleReady(sound.bank,sound.sample)) {
			cue=audioHost.playVoice(6,sound.bank,sound.sample,nullptr) && audioHost.voicePlaying(6);
			if (cue) audioHost.configureEvent(6,1058);
		}
	}
	static float sx,sy,sz;
	auto& h=scm_host::host();
	const auto& g=player::g;
	if (f==40) {
		actor=h.createChar(4,7,g.x+2,g.y,g.z);
		car=h.createCar(492,g.x,g.y+6,g.z+1);
		h.clearAmbient({g.x,g.y,g.z,10,0,0,true});
		h.taskStay(actor,true);
		h.getCharPos(actor,sx,sy,sz);
		const int hp=h.getCharHealth(actor);
		h.setCharRules(actor,scm::EntityRules::OnlyPlayer,scm::EntityRules::OnlyPlayer);
		h.damageChar(actor,5,true);
		protectedHp=hp>5 && h.getCharHealth(actor)==hp;
		h.setCharRules(actor,scm::EntityRules::OnlyPlayer,0);
		h.damageChar(actor,5,false);
		protectedHp=protectedHp && h.getCharHealth(actor)==hp-5;
	}
	if (f>=40 && f<140 && !owned && h.scriptAudioAvailable()) {
		owned=h.retainMissionSample(4,305,0);
		if (owned) played=h.playVoice(4,305,0,nullptr) && h.voicePlaying(4);
	}
	const scm::Animation chat{"IDLE_chat","ped",0x0812,700,8,true,true,true,false,false,false};
	if (f==70) {
		float x,y,z;
		stayed=h.getCharPos(actor,x,y,z) && fabsf(x-sx)+fabsf(y-sy)<.1f;
		idle=h.animationCommand(actor,0x0611,"IDLE_stance",0) && !h.animationCommand(actor,0x0611,"IDLE_chat",0);
		h.taskStay(actor,false);
		h.playAnimation(actor,chat);
	}
	if (f==74) named=h.animationCommand(actor,0x0611,"idle_CHAT",0);
	if (f==74) locked=h.deferAnimation(actor,chat) && h.animationCommand(actor,0x062E,nullptr,0x0812)==1;
	if (f>=80 && f<150 && !bankReady) {
		const auto bank=scm::VoiceClip::mission(1820);
		bankReady=h.retainMissionBank(3,bank.bank);
		if (bankReady) bankPlayed=h.playVoice(3,bank.bank,2,nullptr) && h.voicePlaying(3);
	}
	if (f==150) {
		h.stopVoice(3);
		h.releaseMissionBank(3);
		finished=!h.deferAnimation(actor,chat) && h.animationCommand(actor,0x062E,nullptr,0x0812)==7;
		if (owned) { h.stopVoice(4); h.releaseMissionSample(4); }
		const bool kept=h.doesCharExist(actor) && h.doesCarExist(car);
		if (auto* out=fopen("fat:/scene15.txt","w")) {
			fprintf(out,"actor=%d car=%d kept=%d locked=%d finished=%d loaded=%d played=%d\n",actor,car,kept,locked,finished,owned,played);
			fprintf(out,"bankReady=%d bankPlayed=%d\n",bankReady,bankPlayed);
			fprintf(out,"sceneBankDone=%d\n",kept && locked && finished && owned && played && bankReady && bankPlayed);
			fprintf(out,"protectedHp=%d stayed=%d idle=%d named=%d\n",protectedHp,stayed,idle,named);
			fprintf(out,"sceneActorsDone=%d\n",protectedHp && stayed && idle && named);
			fprintf(out,"sceneCueDone=%d\n",cue);
			fprintf(out,"shopVoice=%d\n",shopVoice);
			fclose(out);
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMFURNITURETEST)
static void scmFurnitureTest(int f) {
	if (f==1) cutscene::stop();
	if (f==10) player::teleport(1726.6f,-1716.f,13.f,3.14159f);
	if (f<50 || f>220) return;
	static int actor,model,started;
	static FILE* log;
	static bool done;
	if (done) return;
	auto& h=scm_host::host();
	auto& vm=scm_host::vm();
	if (!actor && f%10==0) {
		scm::ObjectPose p{};
		model=h.streetFurniture(0,0x06B0,1726.6f,-1720.5f,13.f,5,p);
		if (model) {
			static uint8_t code[]={0xB0,0x06,scm::PARAM_INT8,0,scm::PARAM_INT16,0xE8,3,1,0,scm::PARAM_INT16,0x30,0x75,0x4E,0};
			if (!vm.openBuffer(code,sizeof code,1024,false)) return;
			actor=h.createChar(4,0,p.pos[0]-1.9f*p.basis[1][0],p.pos[1]-1.9f*p.basis[1][1],p.pos[2]);
			code[3]=actor;
			log=fopen("fat:/furniture.txt","w");
			if (log) fprintf(log,"p=%.2f %.2f %.2f forward=%.2f %.2f %.2f\n",p.pos[0],p.pos[1],p.pos[2],p.basis[1][0],p.basis[1][1],p.basis[1][2]);
			if (actor) vm.startThread(0);
		}
	}
	const bool active=actor && h.animationCommand(actor,0x062E,nullptr,0x06B0)==1;
	if (log && (f<57 || f%15==0)) {
		float x,y,z;
		h.getCharPos(actor,x,y,z);
		fprintf(log,"%d %.2f %.2f %.2f walk=%d active=%d\n",f,x,y,z,h.walkActive(actor,0x074C),active);
	}
	if (active && !started) started=f;
	if ((!started || active) && f<220) return;
	done=true;
	if (FILE* out=log ? log : fopen("fat:/furniture.txt","w")) {
		float x=0,y=0,z=0;
		h.getCharPos(actor,x,y,z);
		fprintf(out,"actor=%d model=%d pos=%.2f %.2f %.2f start=%d end=%d seatComplete=%d\n",actor,model,
		        x,y,z,started,f,started && f-started>=15 && !active && h.doesCharExist(actor));
		fclose(out);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMFOLLOWTEST)
static void scmFollowTest(int f) {
	if (f==1) cutscene::stop();
	static int actor,leader,car;
	static float x,y,z;
	static FILE* out;
	auto& h=scm_host::host();
	if (f==30) {
		x=player::g.x; y=player::g.y+2; z=player::g.z;
		actor=h.createChar(4,0,x-4,y,z);
		leader=h.createChar(4,0,x,y,z);
		h.freezeChar(leader,true);
		car=h.createCar(492,x,y+5,z+1);
		h.setCarHeading(car,0);
		h.freezeCar(car,true);
		out=fopen("fat:/scmfollow.txt","w");
	}
	if (!out) return;
	if (f==55) h.taskApproach(actor,0x05D9,leader,-1,1.2f);
	if (f==200) {
		h.setCharHeading(leader,0);
		h.taskOffset(actor,leader,-1,2,90);
	}
	if (f==285) h.taskApproach(actor,0x0859,leader,-1,.65f);
	if (f==305) h.setCharPos(leader,x,y+2,z);
	if (f==440) {
		h.setCharPos(leader,x,y,z);
		h.setCharPos(actor,x-4,y,z);
		h.taskApproach(actor,0x0850,leader,-1,1.2f);
	}
	if (f==455) h.setCharPos(leader,x,y+2,z);
	if (f==465) h.setCharPos(leader,x+2,y+2,z);
	if (f==710) {
		h.setCharPos(actor,x-4,y+5,z);
		h.taskApproach(actor,0x0772,car,-1,.4f);
	}
	static unsigned passed;
	if (f%10==0) {
		float a=0,b=0,c=0;
		h.getCharPos(actor,a,b,c);
		a-=x; b-=y;
		const bool active=h.walkingToGoal(actor);
		if (f==190 && !active && a*a+b*b<1.7f) passed|=1;
		if (f==280 && !active && fabsf(a+2)<.45f && fabsf(b)<.45f) passed|=2;
		if (f==430 && active && fabsf(a+1.1f)<.6f && fabsf(b-2)<.6f) passed|=4;
		if (f>465 && f<710 && active && fabsf(a)<.65f && fabsf(b)<.65f) passed|=8;
		if (f==700 && active && a>.7f && fabsf(b-2)<.7f) passed|=16;
		if (f==840 && !active && a<-1 && a>-2.5f && fabsf(b-5)<.8f) passed|=32;
		if (f%40==0 || f==190 || f==430 || f==700)
			fprintf(out,"%d xy=%.2f,%.2f active=%d visible=%d heap=%d\n",f,a,b,active,h.actorVisible(actor),mem::check());
	}
	if (f==840) {
		fprintf(out,"mask=%u followOK=%d\n",passed,passed==63 && h.actorVisible(actor) && h.actorVisible(leader) && car>0 && mem::check());
		fclose(out); out=nullptr;
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMWALKTEST)
static void scmWalkTest(int f) {
	if (f==1) cutscene::stop();
	static int actor, car;
	static float x,y,z;
	static FILE* out;
	auto& h=scm_host::host();
	if (f==40) {
		x=player::g.x; y=player::g.y; z=player::g.z;
		car=h.createCar(492,x,y+6,z+1);
		h.setCarHeading(car,90);
		actor=h.createChar(4,7,x-3,y,z);
		out=fopen("fat:/walk.txt","w");
	}
	if (!out) return;
	if (f==80) {
		h.setCharHeading(actor,180);
		h.taskFace(actor,0,x-3,y+4);
	}
	if (f==105) h.taskFace(actor,1,0,0);
	if (f==130) h.taskWalk(actor,x-3,y+3,z,4,0x05D3,5000);
	if (f==205) h.taskPathRadius(actor,x-3,y-2,z,6,4000,1.5f);
	if (f==275) h.taskWalk(actor,x-18,y,z,6,0x05F5,500);
	if (f==305) h.taskWalk(1,x,y-2,z,4,0x05D3,3500);
	if (f==390) {
		h.setCharPos(actor,x,y+4,z);
		h.taskAnyMeans(actor,x-24,y+6,z,4,-1);
	}
	if (f==80 || f==81 || f==84 || f==103 || f==127 || f%20==0 || f==204 || f==274 || f==299 || f==389) {
		float a=0,b=0,c=0;
		h.getCharPos(actor,a,b,c);
		fprintf(out,"f=%d h=%d face=%d walk=%d path=%d radius=%d cm=%d,%d cj=%d cjWalk=%d trip=%d seat=%d slot=%d\n",
			f,int(h.getCharHeading(actor)),h.walkActive(actor,0x0639)||h.walkActive(actor,0x06BA),
			h.walkActive(actor,0x05D3),h.walkActive(actor,0x05F5),h.walkActive(actor,0x0A2E),
			int((a-x)*100),int((b-y)*100),int((player::g.y-y)*100),h.walkActive(1,0x05D3),
			h.walkActive(actor,0x0603),h.driverOf(car)==actor,h.contactSlot(scm::Parent::Char,actor));
	}
	if (f==960) {
		fprintf(out,"walkFinished=%d heap=%d\n",!h.walkActive(actor,0x0603),mem::check());
		fclose(out); out=nullptr;
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMTASKTEST)
static void scmTaskTest(int frame) {
	if (frame == 1) cutscene::stop();
	if (frame < 30 || frame > 300) return;
	auto& host = scm_host::host();
	static int actor, car;
	static float x, y;
	if (frame == 30) {
		x = player::g.x;
		y = player::g.y + 6.f;
		car = host.createCar(492, x, y, player::g.z + 1.f);
		host.setCarHeading(car, 90.f);
		actor = host.createChar(4, 7, x, y - 2.f, player::g.z);
		host.taskEnterDriver(actor, car, -1, true);
		host.taskDriveWander(actor, car, 7.f, 2);
	}
	if (frame == 120) host.carIdle(car);
	if (frame == 150) {
		host.openCarDoor(car, 2);
		host.taskLeaveNow(actor, car);
		host.taskLook(actor, 800);
	}
	if (frame == 180) {
		host.freezeChar(actor, true);
		host.taskFlee(actor, 1, 35.f, 1800);
	}
	if (frame == 210) host.freezeChar(actor, false);
	if (frame % 15) return;
	float cx = 0, cy = 0, px = 0, py = 0, z;
	host.getCarPos(car, cx, cy, z);
	host.getCharPos(actor, px, py, z);
	if (auto* f = fopen("fat:/scmtask.txt", frame == 30 ? "w" : "a")) {
		fprintf(f, "%d driver=%d wander=%d look=%d flee=%d car=%.1f,%.1f npc=%.1f,%.1f h=%.0f stopped=%d,%d heap=%d\n",
		        frame, host.driverOf(car), host.walkActive(actor, 0x05D2), host.walkActive(actor, 0x05C9),
		        host.walkActive(actor, 0x05DD), cx-x, cy-y, px-x, py-y, host.getCharHeading(actor),
		        host.carStopped(car), host.charStopped(actor), mem::check());
		fclose(f);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMDRIVETEST)
static void scmDriveTest(int f) {
	if (f == 1) cutscene::stop();
	static int actor, car;
	static float x, y;
	static FILE* out;
	auto& host = scm_host::host();
	if (f == 30) {
		x = player::g.x;
		y = player::g.y + 6.f;
		car = host.createCar(492, x, y, player::g.z + 1.f);
		host.setCarHeading(car, 90.f);
		actor = host.createChar(4, -1, x, y - 2.f, player::g.z);
		host.taskAnyMeans(actor, x - 24.f, y, player::g.z, 4, -1);
		const int other = host.createChar(4, -1, x + 2.f, y, player::g.z);
		host.taskEnterDriver(other, car, -1, true);
		out = fopen("fat:/sanopendreas_scmdrive.txt", "w");
		if (out) fprintf(out, "actor=%d car=%d duplicate=%d\n", actor, car, host.driverOf(car) == other);
		host.deleteChar(other);
	}
	if (f == 450) {
		// Block the lane ahead. The explicit drive task should time out
		// without abandoning the driver's seat or jumping past the car.
		float cx, cy, cz;
		if (host.getCarPos(car, cx, cy, cz)) {
			const int obstacle = host.createCar(492, cx - 4.8f, cy, cz);
			host.setCarHeading(obstacle, 90.f);
			host.taskEnterDriver(actor, car, -1, true);
			host.taskDrive(actor, car, cx - 24.f, cy, cz, 8.f);
			if (out) fprintf(out, "obstacle=%d\n", obstacle);
		}
	}
	if (out && f % 30 == 0) {
		float cx, cy, cz, px, py, pz;
		host.getCarPos(car, cx, cy, cz);
		host.getCharPos(actor, px, py, pz);
		fprintf(out, "f=%d driver=%d door=%d active=%d car=%.1f,%.1f actor=%.1f,%.1f\n",
		        f, host.driverOf(car), host.passengerBusy(actor), host.walkActive(actor, f < 450 ? 0x0603 : 0x05D1),
		        cx-x, cy-y, px-x, py-y);
		fflush(out);
		if (f == 900) { fclose(out); out = nullptr; }
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMCHATTEST)
static void scriptChatTest(int frame) {
	auto& vm = scm_host::vm();
	auto& host = scm_host::host();
	if (frame == 1) cutscene::stop();
	if (frame == 30) {
		static uint8_t code[192];
		unsigned n = 0;
		auto word = [&](unsigned v) { code[n++] = v; code[n++] = v >> 8; };
		auto number = [&](int v) { code[n++] = scm::PARAM_INT16; word(v); };
		auto key = [&](const char* label) { code[n++] = scm::PARAM_SHORT_STR; memcpy(code+n, label, strlen(label)); n += 8; };
		float x, y, z;
		host.getPlayerPos(x, y, z);
		const int actor = host.createChar(5, 192, x+1, y, z);
		auto real = [&](float v) { code[n++] = scm::PARAM_FLOAT; memcpy(code+n, &v, 4); n += 4; };
		word(0x0717); number(actor);
		word(0x09A4); key("GF_1A"); key("GF_1C"); key("GF_1B"); number(318); number(249); number(250);
		word(0x09AA); key("GF_1C"); number(320);
		word(0x09AA); key("GF_1B"); number(319);
		word(0x0719);
		word(0x089C); number(actor); number(0);
		word(1); number(0);
		word(0x00D6); number(1);
		word(0x089B); number(actor);
		word(0x00F3); number(1); number(actor); real(2); real(2); number(0);
		word(0x004D); code[n++] = scm::PARAM_INT32;
		const unsigned jump = n;
		n += 4;
		word(0x089C); number(actor); number(1);
		word(1); number(7500);
		word(0x03CF); number(1); number(7007);
		word(0x03D1); number(1);
		memcpy(code+jump, &n, 4);
		word(0x004E);
		if (vm.openBuffer(code, n, 1024, false)) vm.startThread(0);
	}
	static int last = -1;
	const auto& c = vm.conversation();
	const int bank = scm_host::activeSpeechBank();
	const int phase = c.stage + (host.voicePlaying(1) ? 10 : 0) + 20*bank;
	if (frame <= 30 || phase == last) return;
	last = phase;
	if (auto* f = fopen("fat:/scmchat.txt", frame == 31 ? "w" : "a")) {
		fprintf(f, "dialogue=%d key=%s actor=%d bank=%d voice=%d heap=%d\n", c.stage, c.key(), c.actor, bank, host.voicePlaying(1), mem::check());
		fclose(f);
	}
	if (!bank || (c.stage != scm::Conversation::Question && c.stage != scm::Conversation::Ending)) return;
	if (auto* f = fopen(c.choosing() ? "fat:/chat.dscr" : "fat:/reply.dscr", "wb")) {
		fwrite("DSCR\x00\x01\xc0\x00", 1, 8, f);
		fwrite(subfb::frame(), 2, 256*192, f);
		fclose(f);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMMETERTEST)
static void scriptMeterTest(int frame) {
	auto& vm = scm_host::vm();
	if (frame == 1) cutscene::stop();
	if (frame == 30) {
		static uint8_t code[192];
		unsigned n = 0;
		auto word = [&](unsigned v) { code[n++] = v; code[n++] = v >> 8; };
		auto number = [&](int v) { code[n++] = scm::PARAM_INT16; word(v); };
		auto global = [&](int v) { code[n++] = scm::PARAM_GLOBAL_VAR; word(v); };
		auto key = [&](const char* label) { code[n++] = scm::PARAM_SHORT_STR; memcpy(code+n, label, strlen(label)); n += 8; };
		word(0x03C3); global(0); number(0); key("TIME");
		word(0x03C4); global(4); number(0); key("SCORE");
		word(0x04F7); global(8); number(1); number(1); key("DAMAGE");
		word(0x08F8); number(1);
		word(0x0623); number(64); number(5);
		word(1); number(1500);
		word(0x0396); number(1);
		word(0x0512); key("STAT005");
		word(1); number(1900);
		word(0x03E6);
		word(0x014F); global(0);
		word(0x0151); global(4);
		word(0x0151); global(8);
		word(0x004E);
		if (vm.openBuffer(code, n, 1024, false)) {
			vm.setGlobalInt(0, 13000); vm.setGlobalInt(4, 150); vm.setGlobalInt(8, 62);
			vm.startThread(0);
		}
	}
	static int last;
	const auto& h = vm.missionHud();
	const int phase = !h.timer.ref ? 0 : h.frozen ? 2 : 1;
	if (frame <= 30 || phase == last) return;
	last = phase;
	if (auto* f = fopen("fat:/scmmeter.txt", phase == 1 ? "w" : "a")) {
		fprintf(f, "phase=%d time=%ld score=%ld bar=%ld stat=%d help=%d heap=%d\n", phase,
		        (long)vm.globalInt(0), (long)h.counters[0].value(), (long)h.counters[1].value(),
		        h.statMs > 0, h.help.active(), mem::check());
		fclose(f);
	}
	if (auto* f = fopen(phase == 1 ? "fat:/meter1.dscr" : phase == 2 ? "fat:/meter2.dscr" : "fat:/meter0.dscr", "wb")) {
		fwrite("DSCR\x00\x01\xc0\x00", 1, 8, f);
		fwrite(subfb::frame(), 2, 256*192, f);
		fclose(f);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMCAMTEST)
static void scriptCameraTest(int frame) {
	auto& vm = scm_host::vm();
	if (frame == 1) cutscene::stop();
	if (frame == 30) {
		static uint8_t code[160];
		unsigned n = 0;
		auto word = [&](unsigned value) { code[n++] = value; code[n++] = value >> 8; };
		auto real = [&](float value) { code[n++] = scm::PARAM_FLOAT; memcpy(code+n, &value, 4); n += 4; };
		auto number = [&](int v) { code[n++] = scm::PARAM_INT16; word(v); };
		const float x = player::g.x, y = player::g.y, z = player::g.z;
		for (int op : {0x092F, 0x0930, 0x0931}) { word(op); number(1); }
		word(0x0936);
		real(x-4); real(y-6); real(z+3); real(x+4); real(y-6); real(z+2); number(1200); number(1);
		word(0x0920);
		real(x); real(y); real(z+1); real(x); real(y+2); real(z+1); number(1200); number(0);
		word(0x0922); real(75); real(45); number(1200); number(0);
		word(1); number(1700);
		word(0x015A); word(0x004E);
		if (vm.openBuffer(code, n, 1024, false)) vm.startThread(0);
	}
	static int car;
	static bool mounted, turned;
	auto& host = scm_host::host();
	if (frame == 130) {
		car = host.createCar(492, player::g.x + 5, player::g.y, player::g.z + 1);
		host.freezeCar(car, true);
		host.setCarHeading(car, 0);
		static uint8_t code[48];
		unsigned n = 0;
		auto word = [&](unsigned v) { code[n++] = v; code[n++] = v >> 8; };
		auto number = [&](int v) { code[n++] = scm::PARAM_INT16; word(v); };
		auto real = [&](float v) { code[n++] = scm::PARAM_FLOAT; memcpy(code+n, &v, 4); n += 4; };
		word(0x067B); number(car); real(0); real(2); real(1); number(1); real(5); number(2);
		word(0x004E);
		if (vm.openBuffer(code, n, 1024, false)) vm.startThread(0);
	}
	if (frame == 136 || frame == 144) {
		float x, y, z;
		const auto& view = vm.camera().mounted;
		const bool valid = vm.camera().rig.active() && host.getCarPos(car, x, y, z) &&
		                   fabsf(view.eye[2]-z-1) < .05f && view.roll == 5 &&
		                   fabsf(view.target[0]-player::g.x) < .05f &&
		                   fabsf(view.target[2]-player::g.z-1) < .05f;
		if (frame == 136) {
			mounted = valid && fabsf(view.eye[1]-y-2) < .05f;
			host.setCarHeading(car, 90);
		} else {
			turned = valid && fabsf(view.eye[0]-x+2) < .05f;
			host.deleteCar(car);
			if (FILE* f = fopen("fat:/scmcam.txt", "a")) {
				fprintf(f, "mounted=%d turned=%d released=%d heap=%d\n",
				        mounted, turned, !vm.camera().active(), mem::check());
				fclose(f);
			}
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMPROPDAMAGETEST)
static void scmPropDamageTest(int frame) {
	if (frame == 1) cutscene::stop();
	static int first, second;
	auto& h = scm_host::host();
	if (frame == 40) {
		const auto& p = player::g;
		first = h.createObject(-264, p.x - 2.f, p.y, p.z + 3.f);
		second = h.createObject(-264, p.x + 2.f, p.y, p.z + 3.f);
	}
	if (frame != 110) return;
	auto* f = fopen("fat:/scmpropdamage.txt", "w");
	if (!f) return;
	auto* a = h.objects.get(first);
	auto* b = h.objects.get(second);
	if (a && b) {
		auto trace = [](const scm::Object& o) {
			for (int i = -3; i <= 3; ++i) {
				const float x = o.pos[0] + i*.1f, y = o.pos[1], z = o.pos[2];
				const float start[] = {x, y, z+2}, end[] = {x, y, z-2};
				col::Hit hit;
				if (col::castSegment(start, end, hit) && hit.object) return int(hit.object);
			}
			return 0;
		};
		const int left = trace(*a), right = trace(*b);
		if (auto* hit = h.objects.get(right))
			hit->hit(25, scm::EntityRules::Bullet, player::WEAPON_PISTOL, true);
		fprintf(f, "handles=%d,%d hits=%d,%d health=%d,%d cause=%d\n", first, second, left, right,
		        a->health, b->health, b->matchesCause(player::WEAPON_PISTOL));
		b->rules.flags |= scm::EntityRules::OnlyPlayer;
		h.objects.blast(b->pos[0], b->pos[1], b->pos[2], 1, 1000, h.objectArea(), false);
		fprintf(f, "protected=%d\n", b->health);
		h.objects.blast(b->pos[0], b->pos[1], b->pos[2], 1, 1000, h.objectArea(), true);
		fprintf(f, "health=%d,%d blast=%d heap=%d\n", a->health, b->health, b->matchesCause(scm::Blast), mem::check());
	}
	fclose(f);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMESCAPETEST)
static void scriptEscapeTest(int frame) {
	if (frame==1) cutscene::stop();
	if (frame<50 || frame>310) return;
	auto& h=scm_host::host();
	const auto& g=player::g;
	static int actor,id;
	static float x,y,z;
	static bool moved,smart,expired,board,drive,occupied,taken,travel,interrupted;
	if (frame==50) {
		x=g.x+2; y=g.y; z=g.z;
		id=veh::spawn(vehdata::findModel(492),g.x,g.y+6,g.z+1,0.f);
		actor=h.createChar(4,-1,x,y,z);
		h.taskEscape(actor,0x05DA,0,g.x,g.y,z,50,5000,0);
	}
	float px,py,pz;
	h.getCharPos(actor,px,py,pz);
	if (frame==90) {
		moved=h.actorVisible(actor) && px>x+.2f;
		x=px; y=py;
		h.taskFlee(actor,1,50,1200);
		smart=h.walkActive(actor,0x05DD);
	}
	auto* v=veh::get(id);
	if (frame==145 && v) {
		// Stationary road traffic fixture. Keep the driver until the door opens.
		if (veh::recoverOnRoad(id,8)) {
			veh::holdPosition(id);
			v->npcDriver=true;
			occupied=veh::roadTraffic(id);
		}
		expired=!h.walkActive(actor,0x05DD);
		smart=smart && (px-x)*(px-x)+(py-y)*(py-y)>.04f;
		h.setCharPos(actor,v->pos[0]-2*v->right[0],v->pos[1]-2*v->right[1],v->pos[2]-.5f);
		h.taskEscape(actor,0x0751,1,0,0,0,100,1,8);
		interrupted=h.passengerBusy(actor);
	}
	if (frame==148 && v) {
		interrupted=interrupted && !h.passengerBusy(actor) && !h.walkActive(actor,0x0751) &&
		            !v->scriptOwned && v->npcDriver;
		h.taskEscape(actor,0x0751,1,0,0,0,100,20000,8);
		board=h.passengerBusy(actor) && (!occupied || v->npcDriver);
	}
	if (frame>=145 && v && v->npcDriver) veh::holdPosition(id);
	if (frame>=145 && v && v->scriptDriver && veh::scriptMoving(id)) {
		if (!drive) { x=v->pos[0]; y=v->pos[1]; }
		drive=true;
		const float dx=v->pos[0]-x,dy=v->pos[1]-y;
		if (dx*dx+dy*dy>1.f) travel=true;
		taken=occupied && !v->npcDriver;
	}
	if (frame==285) h.deleteChar(actor);
	if (frame==310) {
		if (auto* f=fopen("fat:/escape.txt","w")) {
			fprintf(f,"interrupted=%d travel=%d occupied=%d taken=%d escapeMove=%d smart=%d expired=%d board=%d drive=%d released=%d heap=%d\n",
			        interrupted,travel,occupied,taken,moved,smart,expired,board,drive,v && !v->scriptOwned && !v->scriptDriver,mem::check());
			fclose(f);
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMNPCMOTIONTEST)
static void scriptNpcMotionTest(int frame) {
	static int actor, car;
	static bool pitch, blocked, busy, visible, contact;
	if (frame==1) cutscene::stop();
	auto& h=scm_host::host();
	const auto& g=player::g;
	if (frame==50) {
		actor=h.createChar(4,-1,g.x+2,g.y,g.z);
		car=h.createCar(492,g.x+5,g.y,g.z+1);
		h.actorPolicy(actor,0x0350,true);
		h.freezeChar(actor,true);
		h.lookDirection(1,0,4,2);
		pitch=cj::scriptTrack().headPitch>0;
		h.lookDirection(1,0,0,0);
		pitch=pitch && !cj::scriptTrack().headPitch;
	}
	if (frame==95) {
		float x,y,z;
		if (h.getCharPos(actor,x,y,z)) {
			float px=x+.2f, py=y;
			visible=h.actorVisible(actor);
			contact=peds::pushPlayer(px,py,z,.36f);
			float afterX, afterY, afterZ;
			blocked=visible && contact && px>x+.5f && h.getCharPos(actor,afterX,afterY,afterZ)
			        && afterX==x && afterY==y;
		}
		h.freezeChar(actor,false);
		h.warpPlayerIntoCar(car);
	}
	if (frame==105) {
		h.taskLeaveAny(1);
		busy=h.passengerBusy(1);
	}
	if (frame==210) {
		if (FILE* f=fopen("fat:/npcmotion.txt","w")) {
			fprintf(f,"visible=%d contact=%d pitch=%d blocked=%d busy=%d exited=%d\n",visible,contact,pitch,blocked,busy,
			        player::vehicleId()<0 && !h.passengerBusy(1));
			fclose(f);
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMLIFETIMETEST)
static void scriptLifetimeTest(int frame) {
	if (frame==1) cutscene::stop();
	if (frame!=75) return;
	auto& h=scm_host::host();
	const auto& g=player::g;
	const int car=h.createCar(492,g.x+4,g.y,g.z+1);
	const int actor=h.createChar(4,7,g.x+2,g.y,g.z);
	const bool valid=h.canWarpDriver(actor,car);
	if (valid) h.taskEnterDriver(actor,car,-1,true);
	const bool seated=actor>0 && h.driverOf(car)==actor;
	const bool reserved=!h.canWarpDriver(1,car);
	h.retireActor(actor);
	const bool freed=!h.doesCharExist(actor) && h.canWarpDriver(1,car);
	if (freed) h.taskEnterDriver(1,car,-1,true);
	const bool driving=h.isPlayerInCar(car);
	h.deleteCar(car);
	const int prop=h.createObject(-264,g.x+2,g.y,g.z);
	h.setObjectCollision(prop,false);
	const bool off=!scm_host::objectSolid(prop);
	h.setObjectCollision(prop,true);
	const bool on=scm_host::objectSolid(prop);
	h.deleteObject(prop);
	if (auto* f=fopen("fat:/lifetime.txt","w")) {
		fprintf(f,"warp=%d seat=%d reserved=%d freed=%d driving=%d solid=%d,%d heap=%d\n",
		        valid,seated,reserved,freed,driving,off,on,mem::check());
		fclose(f);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMOBJECTTEST)
static void scriptObjectTest(int frame) {
	auto& host = scm_host::host();
	static int h;
	if (frame == 1) cutscene::stop();
	if (frame == 40) {
		h = host.createObject(-264, player::g.x + 2, player::g.y, player::g.z + 3);
		if (auto* o = host.objects.get(h)) {
			o->rotate(0, 0, 45);
			o->record = o->dynamic = true;
			o->velocity[2] = -6;
		}
	}
	static int car, child;
	static bool followed, freed;
	if (frame == 75) {
		car = host.createCar(492, player::g.x + 5, player::g.y, player::g.z + 1);
		host.freezeCar(car, true);
		child = host.createObject(-264, 0, 0, 0);
		scm::ObjectPose local{};
		local.pos[1] = 2;
		local.pos[2] = 1;
		local.rotate(0, 0, 45);
		host.attachObject(child, scm::Parent::Car, car, local);
	}
	if (frame == 85) host.setCarHeading(car, 90);
	if (frame == 100) {
		float x, y, z;
		auto* prop = host.objects.get(child);
		followed = prop && host.getCarPos(car, x, y, z) && prop->parent == scm::Parent::Car &&
		           fabsf(prop->pos[0] - x + 2) < 0.05f && fabsf(prop->pos[1] - y) < 0.05f &&
		           fabsf(prop->pos[2] - z - 1) < 0.05f && fabsf(prop->heading - 135) < 0.05f;
		host.deleteCar(car);
		freed = prop && prop->parent == scm::Parent::None;
		host.deleteObject(child);
	}
	if (frame == 110 || frame == 115 || frame == 120) {
		auto* o = host.objects.get(h);
		if (FILE* f = fopen("fat:/scmobject.txt", frame == 110 ? "w" : "a")) {
			if (frame == 110) fprintf(f, "followed=%d freed=%d\n", followed, freed);
			fprintf(f, "prop=%d frame=%d ready=%d hit=%d hp=%d models=%d heap=%d\n",
			        h, frame, world::objectReady(h), o && o->collided, o ? o->health : -1,
			        world::numModels(), mem::check());
			fclose(f);
		}
		if (o && frame == 110) o->visible = false;
		if (o && frame == 115) { o->visible = true; o->setHealth(0); }
		if (frame == 120) host.deleteObject(h);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMTRAFFICTEST)
static void scriptTrafficTest(int frame) {
	auto& vm = scm_host::vm();
	auto& host = scm_host::host();
	static int car, driver;
	static float x, y;
	static bool roads, walks, restored, stopped, opened;
	if (frame == 1) cutscene::stop();
	if (frame == 30) {
		static uint8_t code[96];
		unsigned n = 0;
		auto word = [&](unsigned value) { code[n++] = value; code[n++] = value >> 8; };
		auto real = [&](float value) { code[n++] = scm::PARAM_FLOAT; memcpy(code+n, &value, 4); n += 4; };
		for (int op : {0x01E8, 0x022B}) {
			word(op);
			for (float sign : {-1.f, 1.f}) {
				real(player::g.x + sign*500); real(player::g.y + sign*500); real(sign*200);
			}
		}
		word(0x004E);
		if (vm.openBuffer(code, n, 1024, false)) vm.startThread(0);
	}
	if (frame == 45 || frame == 50 || frame == 55) {
		int nr = 0, np = 0, openR = 0, openP = 0;
		peddata::forRoadNodesNear(player::g.x, player::g.y, 40, [&](int i) {
			++nr;
			if (!(peddata::roadNode(i)->flags & peddata::ROAD_SWITCHED_OFF)) ++openR;
			return true;
		});
		peddata::forNodesNear(player::g.x, player::g.y, 40, [&](int i) {
			++np;
			if (!(peddata::node(i)->flags & peddata::PATHNODE_SWITCHED_OFF)) ++openP;
			return true;
		});
		if (frame == 45 || frame == 50) {
			if (frame==45) {
				roads = nr && !openR;
				walks = np && !openP;
			} else opened=nr && np && openR==nr && openP==np;
			const float box[]={player::g.x-500,player::g.y-500,-200,player::g.x+500,player::g.y+500,200};
			auto& paths=const_cast<scm::WorldRules&>(vm.rules()).traffic.paths;
			for (bool cars:{true,false})
				paths.change(cars,frame==45 ? scm::PathSwitches::Open : scm::PathSwitches::Original,box);
		} else {
			restored=openR && openP && !vm.rules().traffic.paths.count;
			vm.stopAllThreads();
		}
	}
	if (frame == 60) {
		x = player::g.x; y = player::g.y + 6;
		car = host.createCar(492, x, y, player::g.z+1);
		host.setCarHeading(car, 90);
		driver = host.createChar(4, -1, x, y-2, player::g.z);
		host.taskEnterDriver(driver, car, -1, true);
		host.setCruiseSpeed(car, 0);
		host.setDrivingStyle(car, 1);
		host.taskDrive(driver, car, x-24, y, player::g.z, 8);
	}
	if (frame == 120 || frame == 260) {
		float cx, cy, cz;
		if (!host.getCarPos(car, cx, cy, cz)) return;
		if (frame == 120) {
			stopped = host.driverOf(car) == driver && fabsf(x-cx) < 1;
			host.setCruiseSpeed(car, 6);
		} else if (FILE* out = fopen("fat:/scmtraffic.txt", "w")) {
			fprintf(out, "roads=%d walks=%d restored=%d stopped=%d movedCm=%d seated=%d heap=%d\n",
			        roads, walks, restored, stopped, (int)((x-cx)*100), host.driverOf(car)==driver, mem::check());
			fclose(out);
			const auto stay = scm::EntityRules::StayWhenJacked;
			host.setCharRules(driver, stay, stay);
			host.warpPlayerIntoCar(car);
		}
	}
	if (frame == 275) {
		if (FILE* out = fopen("fat:/scmtraffic.txt", "a")) {
			fprintf(out, "playerDriver=%d retained=%d traffic16=%d\n", host.driverOf(car) == 1, host.passengerCar(driver) == car, opened);
			fclose(out);
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMHUDTEST)
static void scriptHudTest(int frame) {
	auto& vm = scm_host::vm();
	static uint8_t code[256];
	static unsigned removeAt;
	static bool queued;
	if (frame == 1) cutscene::stop();
	if (frame == 30) {
		unsigned n = 0;
		auto word = [&](unsigned value) { code[n++] = value; code[n++] = value >> 8; };
		auto number = [&](unsigned value) { code[n++] = scm::PARAM_INT16; word(value); };
		auto real = [&](float value) { code[n++] = scm::PARAM_FLOAT; memcpy(code+n, &value, 4); n += 4; };
		auto label = [&](const char* name) { code[n++] = scm::PARAM_SHORT_STR; memcpy(code+n, name, strlen(name)); n += 8; };
		auto bind = [&](const char* dict, int slot, const char* name) {
			word(0x0390); label(dict);
			word(0x038F); number(slot); label(name);
		};
		auto quad = [&](int slot, float x, float w, float h, int r, int g, int b, int a) {
			word(slot ? 0x038D : 0x038E);
			if (slot) number(slot);
			real(x); real(240); real(w); real(h);
			number(r); number(g); number(b); number(a);
		};
		bind("LD_BEAT", 1, "UP");
		bind("LD_DRV", 33, "GOLD");
		word(0x0169); number(12); number(34); number(66);
		word(0x016A); number(0); number(0);
		const unsigned loop = n;
		word(0x03E3); number(1);
		quad(0, 320, 640, 480, 255, 0, 0, 255); // concealed by the opaque fade
		quad(0, 320, 400, 180, 66, 132, 198, 128);
		quad(1, 220, 120, 120, 255, 255, 255, 255);
		quad(33, 420, 120, 120, 255, 255, 255, 255);
		word(0x0001); number(0);
		word(0x0002); number(loop);
		removeAt = n;
		word(0x0391);
		word(0x004E);
		if (vm.openBuffer(code, n, 1024, false)) vm.startThread(0);
	}
	if (frame == 65) {
		queued = scm_host::host().sprites()->count == 4 && vm.fade().alpha == 31;
		video::requestCapture("fat:/scmhud.dscr");
	}
	if (frame == 75) {
		vm.stopAllThreads();
		vm.startThread(removeAt);
	}
	if (frame == 85) {
		if (auto* f = fopen("fat:/scmhud.txt", "w")) {
			const auto& q = *scm_host::host().sprites();
			fprintf(f, "queued=%d clear=%d heap=%d\n", queued, !q.count && !q.bindings[32].name[0], mem::check());
			fclose(f);
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_FREEZETEST)
static void freezeTest(int frame) {
	if (frame == 1) cutscene::stop();
	if (frame < 25 || frame >= 225) return;
	auto& h = scm_host::host();
	static int fixed, moving;
	static float x, y, z;
	static bool hit, stable, blocked;
	static int health;
	const bool reverse = frame >= 125;
	const int t = (frame - 25) % 100;
	if (!t) {
		x = player::g.x + 3; y = player::g.y + 2; z = player::g.z + 3;
		int first = h.createCar(492, x, y, z);
		int second = h.createCar(492, x, y, z);
		fixed = reverse ? second : first;
		moving = reverse ? first : second;
		h.freezeCar(fixed, true);
		h.setCarExact(moving, x, y - 6, z - 2.3f);
		hit = false;
		stable = blocked = fixed && moving;
	}
	float a = 0, b = 0, c = 0;
	if (t < 83) {
		stable &= h.getCarPos(fixed, a, b, c) && fabsf(a-x)+fabsf(b-y)+fabsf(c-z) < .002f;
		stable &= h.getCarSpeed(fixed) == 0;
	}
	if (t == 40) {
		const float spin[3] = {0,0,3};
		h.setCarTurn(fixed, spin, true);
		h.setCarForwardSpeed(fixed, 18);
		const float force[3] = {0,1000,0};
		h.forceCar(fixed, force, spin);
		h.freezeCar(fixed, true);
		stable &= !h.getCarSpeed(fixed);
		h.getCarPos(moving, a, b, z);
		h.setCarExact(fixed, x, y, z);
		h.setCarExact(moving, x, y - 6, z);
		h.setCarHeading(moving, 0);
		health = h.getCarHealth(fixed);
		h.setCarForwardSpeed(moving, 12);
	}
	if (t > 40 && t < 83) {
		// The VM has consumed the substep contact log by HUD time.
		hit |= h.carsTouching(fixed, moving) || h.getCarHealth(fixed) < health;
		blocked &= h.getCarPos(moving, a, b, c) && b < y - 2;
	}
	if (t == 83) {
		h.deleteCar(moving);
		h.freezeCar(fixed, false);
		h.setCarForwardSpeed(fixed, 8);
		h.freezeCar(fixed, false);
	}
	if (t == 96) {
		h.getCarPos(fixed,a,b,c);
		if (auto* f = fopen("fat:/freeze.txt", reverse ? "a" : "w")) {
			fprintf(f,"order=%d stable=%d hit=%d blocked=%d resumed=%d dy=%d damage=%d heap=%d\n",
			        reverse,stable,hit,blocked,b > y + .15f,int((b-y)*100),health-h.getCarHealth(fixed),mem::check());
			fclose(f);
		}
		h.deleteCar(fixed);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_CARRECTEST)
static void recordingTest(int frame) {
	auto& host = scm_host::host();
	static int car, start, cancelled;
	static bool queued, stopped, loaded, moved, paused, skipped, frozen, ended, looped, released, ai;
	static bool steering, pedals, pauseControls;
	static float x, y, z, oldX, oldY;
	if (frame == 1) cutscene::stop();
	if (frame == 25) {
		car = host.createCar(492, player::g.x + 4, player::g.y, player::g.z);
		cancelled = host.createCar(492, player::g.x - 4, player::g.y, player::g.z);
		host.requestRecording(1);
		host.requestRecording(1);
		host.startPlayback(car, 1, false, false);
		host.startPlayback(cancelled, 1, false, false);
		host.stopPlayback(cancelled, false);
		queued = !host.recordingLoaded(1) && !host.playingRecording(car);
	}
	if (!start && car && host.recordingLoaded(1)) {
		start = frame;
		stopped = cancelled && !host.playingRecording(cancelled);
		host.deleteCar(cancelled);
		loaded = host.playingRecording(car) && host.getCarPos(car, x, y, z) && fabsf(x + 2050.594f) < .01f;
		oldX = x; oldY = y;
		host.playbackSpeed(car, 4);
	}
	if (!start && frame < 140) return;
	const int t = frame - start;
	host.getCarPos(car, x, y, z);
	for (int i = 0; i < veh::MAX && t <= 25; ++i) {
		const auto* v = veh::get(i);
		if (!v || !v->playback || v->modelId != 492) continue;
		if (t <= 15) {
			steering |= v->steer < -.4f;
			pedals |= v->gas > .9f && v->brake > .9f;
		} else pauseControls |= !v->steer && !v->gas && !v->brake && v->handbrake;
	}
	if (t == 15) {
		moved = fabsf(x-oldX) + fabsf(y-oldY) > .05f;
		host.pausePlayback(car, true);
		oldX = x; oldY = y;
	} else if (t == 25) {
		paused = x == oldX && y == oldY && host.playingRecording(car);
		host.skipPlayback(car, 3);
		host.getCarPos(car, x, y, z);
		skipped = fabsf(x-oldX) + fabsf(y-oldY) > .5f;
		host.pausePlayback(car, false);
		host.freezeCar(car, true);
		oldX = x; oldY = y;
	} else if (t == 35) {
		frozen = x == oldX && y == oldY;
		host.freezeCar(car, false);
		host.stopPlayback(car, true);
		ended = !host.playingRecording(car);
		host.startPlayback(car, 1, true, false);
		host.skipPlayback(car, 10000);
	} else if (t == 40) {
		looped = host.playingRecording(car) && fabsf(x + 2050.594f) < .5f;
		host.playbackAI(car);
		ai = host.playingRecording(car);
		host.removeRecording(1);
		released = !host.recordingLoaded(1) && host.playingRecording(car);
		host.deleteCar(car);
	}
	if (t != 45 && frame != 140) return;
	if (FILE* out = fopen("fat:/sanopendreas_carrec.txt", "w")) {
		fprintf(out, "queued=%d cancelled=%d start=%d\n", queued, stopped, start);
		fprintf(out, "steering=%d pedals=%d pauseControls=%d\n", steering, pedals, pauseControls);
		fprintf(out, "car=%d loaded=%d moved=%d paused=%d skipped=%d frozen=%d ended=%d looped=%d aiActive=%d released=%d stopped=%d heap=%d\n",
		        car, loaded, moved, paused, skipped, frozen, ended, looped, ai, released, !host.playingRecording(car), mem::check());
		fclose(out);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_GROUPTEST)
static void groupTest(int frame) {
	static int model = -1, ped = -1;
	static bool blocked, joined;
	static float startY;
	auto& groups = scm_host::vm().groups();
	auto& g = player::g;
	if (frame == 1) cutscene::stop();
	if (frame == 30) {
		const int index = peddata::findModel(105);
		if (index >= 0) {
			model = pedmodel::request(index);
			if (model < 0 && peds::freePopulationModel()) model = pedmodel::request(index);
		}
	}
	if (frame == 80) {
		ped = peds::spawnScriptPed(105, g.x, g.y + 3.f, g.z);
		if (ped >= 0) peds::removeScriptPed(ped, true);
		if (model >= 0) pedmodel::release(model);
		scm_host::host().setFloatStat(64,60.f);
		groups.recruitment = false;
	}
	if (frame == 90) {
		blocked = groups.entries[0].size() == 0;
		groups.recruitment = true;
	}
	static int dismissAt;
	if (frame == 80 || frame == 90 || frame == dismissAt) {
		g.heading = 0;
		startY = frame == 90 ? g.y + 3.f : startY;
		if (ped >= 0) peds::debugPlace(ped, g.x, g.y + 3.f, g.z, 3.14f);
		input::debugHold(input::AIM | input::INTERACT);
	} else input::debugHold(0);
	if (frame == 100) joined = groups.entries[0].size() == 1;
	static float moved;
	peds::Info info{};
	static bool defend, friendly;
	if (frame == 138 && joined) {
		const int other=peds::spawnScriptPed(105,g.x+2.f,g.y,g.z);
		if (other>=0) {
			scm_host::pedDamaged(-1,ped,-1,false,0);
			friendly=peds::info(ped,info) && info.task!=peds::TASK_ATTACK;
			scm_host::pedDamaged(-1,other,-1,false,0);
			defend=peds::info(ped,info) && info.task==peds::TASK_ATTACK && info.target==other;
			peds::removeScriptPed(other,false);
			if (peds::info(ped,info)) peds::debugPlace(ped,info.x,info.y,info.z,info.heading);
		}
	}
	if (frame == 160 && peds::info(ped, info)) moved = startY - info.y;
	static int car = -1, actor, second;
	static bool pair, bothLeft;
	static int state=-1, retries, id=-1;
	static bool waited, resumed, prevented, boarding, seated, exiting, left, carReady;
	auto& host = scm_host::host();
	// Reserve the fixture so traffic cannot recycle its vehicle slot.
	if (frame == 30) car = host.createCar(492, g.x, g.y + 6.f, g.z + 1.f);
	if (frame == 160) actor = groups.entries[0].members[0];
	if (frame == 162 || frame == 190) input::debugHold(input::AIM | input::WALK);
	if (frame == 163 || frame == 191) input::debugHold(input::AIM);
	if (frame == 180) waited = groups.waiting;
	if (frame == 210) {
		resumed = !groups.waiting;
		second = host.createChar(8, 105, g.x + 2.f, g.y + 1.f, g.z);
		groups.assign(0, second, false);
		groups.entries[0].noBoarding = true;
		host.warpPlayerIntoCar(car);
		const auto* fixture = veh::get(player::vehicleId());
		if (fixture) {
			id = fixture->modelId;
			if (const auto* m=vehmdl::get(fixture->model)) {
				state=m->state;
				retries=m->retries;
			}
		}
		carReady = fixture && fixture->modelId == 492 && vehmdl::ready(fixture->model);
	}
	if (frame == 235) {
		const auto* fixture = veh::get(player::vehicleId());
		carReady = fixture && fixture->modelId == 492 && vehmdl::ready(fixture->model);
		prevented = carReady && player::driving() && !host.passengerBusy(actor) && !host.charInAnyCar(actor);
		groups.entries[0].noBoarding = false;
	}
	// Allow the full approach and door sequence even at 60 rendered frames/s.
	if (frame > 235) {
		static int extra;
		if (frame-extra == 415 && !pair && extra < 180) ++extra;
		frame -= extra;
	}
	if (frame > 235 && frame <= 415) {
		boarding |= host.passengerBusy(actor);
		const int ride = host.getPlayerCarHandle();
		const bool aboard = host.charInCar(actor, ride) && !host.passengerBusy(actor);
		seated |= aboard;
		pair |= aboard && host.charInCar(second, ride) && !host.passengerBusy(second);
	}
	if (frame == 415) player::leaveVehicleNow();
	if (frame > 415 && frame < 530) exiting |= host.passengerBusy(actor);
	if (frame == 530) {
		left = !host.passengerBusy(actor) && !host.charInAnyCar(actor);
		bothLeft = left && !host.passengerBusy(second) && !host.charInAnyCar(second);
		groups.entries[0].separation = 3.f;
		host.setCharRules(actor, scm::EntityRules::NeverLeave, scm::EntityRules::NeverLeave);
		host.setCharPos(actor, g.x + 7.f, g.y, g.z);
		host.setCharPos(second, g.x - 7.f, g.y, g.z);
	}
	static bool separated, protectedMember, hidden, restored;
	if (frame == 532) {
		separated = groups.entries[0].slot(second) < 0 && host.doesCharExist(second);
		protectedMember = groups.entries[0].slot(actor) >= 0;
		groups.entries[0].separation = 0;
		host.setCharRules(actor, scm::EntityRules::NeverLeave, 0);
		host.deleteChar(second);
		host.hideGang(true);
		hidden = !peds::info(ped, info) && host.doesCharExist(actor);
	}
	if (frame == 535) peds::suspendForCutscene();
	if (frame == 540) host.hideGang(false);
	if (frame == 605) {
		host.setCharPos(actor, g.x, g.y + 3.f, g.z);
		ped = -1;
		for (int i = 0; i < peds::MAX; ++i) {
			if (!peds::info(i, info) || info.modelId != 105 || fabsf(info.x - g.x) > 0.01f ||
			    fabsf(info.y - g.y - 3.f) > 0.01f) continue;
			ped = i;
			restored = groups.entries[0].slot(actor) >= 0 && info.health > 0;
			break;
		}
	}
	static bool indoors, returned, retained, linked, areaChanged, entryCleared;
	static int insideFrames;
	if (frame == 610) {
		retained = host.doesCarExist(car);
		host.useEntry(actor, 2070.86f, -1793.84f, 2.f);
		char name[8];
		float pos[4];
		host.usedEntry(actor, name, pos);
		areaChanged = host.charArea(actor) == 2 && host.charArea(1) == 0 &&
		              !memcmp(name, "barbers", 8) && !peds::info(ped, info);
		host.setCharArea(actor, 0);
		host.usedEntry(actor, name, pos);
		entryCleared = !name[0] && host.charArea(actor) == 0 && peds::info(ped, info);
		host.setGroupWarp(2070.86f, -1793.84f, 2.f, true);
		entryexits::setMissionEntrance("barbers", 2070.86f, -1793.84f);
		player::teleport(2070.86f, -1793.84f, 12.66f, 0);
	}
	if (frame > 610 && !entryexits::busy()) {
		if (world::area() == 2) {
			++insideFrames;
			if (insideFrames == 15) {
				char name[8];
				float pos[4];
				host.usedEntry(actor, name, pos);
				linked = host.charArea(actor) == 2 && host.charArea(1) == 2 &&
				         !memcmp(name, "barbers", 8) && fabsf(pos[0] - 2070.86f) < 0.01f &&
				         fabsf(pos[1] + 1793.84f) < 0.01f && entryexits::skyColour() == 4;
				indoors = peds::info(ped, info) && fabsf(info.x - g.x) < 5 && fabsf(info.y - g.y) < 5;
				player::teleport(413.64f, -19.94f, 1000.8f, 0);
			}
			if (insideFrames == 40) player::teleport(411.63f, -23.33f, 1000.8f, 0);
		} else if (insideFrames && !dismissAt) {
			returned = !host.charArea(actor) && !entryexits::skyColour() && peds::info(ped, info) && fabsf(info.x - g.x) < 5 && fabsf(info.y - g.y) < 5;
			dismissAt = frame + 10;
		}
	}
	if (frame >= 610 && frame <= 1050 && frame % 30 == 10) {
		if (FILE* f = fopen("fat:/sanopendreas_groupdoor.txt", frame == 610 ? "w" : "a")) {
			fprintf(f, "frame=%d area=%d busy=%d inside=%d ped=%d xyz=%d,%d,%d\n", frame,
			        world::area(), entryexits::busy(), insideFrames, peds::info(ped, info),
			        (int)g.x, (int)g.y, (int)g.z);
			fclose(f);
		}
	}
	if (frame != (dismissAt ? dismissAt + 15 : 1050)) return;
	if (FILE* out = fopen("fat:/sanopendreas_group.txt", "w")) {
		fprintf(out, "gang18 defend=%d friendly=%d\n",defend,friendly);
		fprintf(out, "areaChanged=%d entryCleared=%d linked=%d\n", areaChanged, entryCleared, linked);
		fprintf(out, "indoors=%d returned=%d frame=%d\n", indoors, returned, frame);
		fprintf(out, "separated=%d protected=%d hidden=%d restored=%d\n",
		        separated, protectedMember, hidden, restored);
		fprintf(out, "id=%d state=%d retries=%d\n",id,state,retries);
		fprintf(out, "pair=%d bothLeft=%d carReady=%d\n", pair, bothLeft, carReady);
		fprintf(out, "car=%d wait=%d follow=%d prevented=%d boarding=%d seated=%d exiting=%d left=%d retained=%d\n",
		        car, waited, resumed, prevented, boarding, seated, exiting, left, retained);
		fprintf(out, "ped=%d blocked=%d joined=%d movedCm=%d dismissed=%d alive=%d heap=%d\n",
		        ped, blocked, joined, (int)(moved * 100), groups.entries[0].size() == 0,
		        peds::info(ped, info) && info.health > 0, (int)mem::check());
		fclose(out);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMSTYLETEST)
static void scmStyleTest(int frame) {
	auto& host = scm_host::host();
	static int actor;
	if (frame == 1) cutscene::stop();
	if (frame == 35) actor = host.createChar(4, 7, player::g.x + 2, player::g.y, player::g.z);
	if (frame == 85) host.toggleDuck(actor, true);
	if (frame != 100) return;
	auto* out = fopen("fat:/scmstyle.txt", "w");
	if (!out) return;
	auto phase = [&](int h, const char* name) { return host.animationCommand(h, 0x0613, name, 0); };
	const char* base = cj::animName();
	const float cjTime = phase(1, base);
	const float npcTime = phase(actor, "weapon_CROUCH");
	fprintf(out, "base=%s cj=%d npc=%d missing=%d\n", base, int(cjTime*1000), int(npcTime*1000),
	        phase(actor,"no_clip")==0 && phase(-1,"no_clip")==0);
	host.playAnimation(1, {"IDLE_stance","ped",0x0605,-1,8,true,true,true,false,false,false});
	host.animationCommand(1,0x0614,"IDLE_stance",.375f);
	host.playAnimation(1, {"IDLE_stance","ped",0x0A1A,-1,8,true,true,true,false,false,false});
	const float first = phase(1,"IDLE_stance");
	host.animationCommand(1,0x0614,"IDLE_stance",.125f);
	host.playAnimation(1, {"factalk","ped",0x0967,-1,0,true,false,false,false,false,false});
	host.animationCommand(1,0x0614,"FACTALK",.625f);
	host.animationCommand(1,0x0612,"factalk",0);
	host.animationCommand(1,0x0393,"IDLE_stance",.5f);
	const float before = phase(1,"IDLE_stance");
	cj::scriptTrack().advance(1);
	const float delta = (phase(1,"IDLE_stance") - before) * host.animationCommand(1,0x061A,"IDLE_stance",0);
	fprintf(out,"first=%d upper=%d face=%d halfTick=%d\n",first==0, int(before*1000+.5f),
	        int(phase(1,"factalk")*1000+.5f), fabsf(delta-1000.f/120)<.1f);
	host.taskClear(1);
	host.deleteChar(actor);
	scm::TextDraw line{};
	line.x = 320;
	line.style.centre = true;
	line.style.proportional = false;
	line.style.edge = 2;
	auto measure = [&](float x, float y) {
		line.style.setScale(x,y);
		const u16 black = subfb::rgb(0,0,0);
		subfb::clear(black);
		hudfont::printScript(line,"M",0);
		const auto* pixels = subfb::frame();
		int l=256,r=-1,t=192,b=-1;
		for (int j=0;j<192;++j) for (int i=0;i<256;++i) {
			if (pixels[j*256+i]==black) continue;
			if (i<l) l=i;
			if (i>r) r=i;
			if (j<t) t=j;
			if (j>b) b=j;
		}
		fprintf(out,"width=%d pixels=%dx%d\n",hudfont::scriptWidth(line.style,"~r~MM~n~M"),r-l+1,b-t+1);
	};
	measure(1,1);
	measure(3,1);
	measure(3,6.23f);
	measure(20,24);
	fprintf(out,"styleHeap=%d\n",mem::check());
	fclose(out);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMTEST)
static void scmTest(int f) {
	if (f == 1) cutscene::stop();
	static int actor;
	static bool running, turned, nested;
	static float distance;
	static scm::Vm* test;
	auto& host = scm_host::host();
	if (f == 30) {
		actor = host.createChar(4, -1, player::g.x + 2.0f, player::g.y + 1.0f, player::g.z);
		// Independent VM: walk 1.5 m, then face 90 degrees. Release the
		// sequence and end its issuing thread before the actor reaches it.
		static const uint8_t code[] = {
			0x15,6, 2,0,0,                            // open -> $0
			0xd3,5, 4,255, 2,8,0, 2,12,0, 2,16,0, 4,4, 4,255,
			0x16,6, 2,0,0,                            // close child
			0x15,6, 2,24,0,                           // open parent
			0x18,6, 4,255, 2,0,0,                     // perform child on -1
			0xd4,5, 4,255, 2,20,0,
			0x16,6, 2,24,0,
			0x1b,6, 2,0,0,                            // clear child
			0x18,6, 2,4,0, 2,24,0,                    // perform parent on $4
			0x1b,6, 2,24,0,
			0xa4,7, 2,4,0, 2,28,0, 2,32,0,            // progress
			0x4e,0
		};
		if (void* data = mem::alloc(sizeof(scm::Vm), mem::TAG_WORLD)) {
			test = new (data) scm::Vm();
			test->setHost(&host);
			if (test->openBuffer(code, sizeof code, 64)) {
				float x, y, z;
				host.getCharPos(actor, x, y, z);
				test->setGlobalInt(4, actor);
				test->setGlobalFloat(8, x);
				test->setGlobalFloat(12, y + 1.5f);
				test->setGlobalFloat(16, z);
				test->setGlobalFloat(20, 90);
				test->setGlobalInt(32, -1);
				test->startThread(0);
			}
		}
	}
	if (test) test->update(33);
	if (f == 105) {
		if (test) {
			float x, y, z;
			host.getCharPos(actor, x, y, z);
			const float dx = x - test->globalFloat(8), dy = y - test->globalFloat(12);
			distance = sqrtf(dx * dx + dy * dy);
			turned = fabsf(host.getCharHeading(actor) - 90.f) < 1.f;
			nested = test->globalInt(28) == 0 && test->globalInt(32) == 0 && !test->stats().unknownOpcodes;
			test->~Vm();
			mem::free(test);
			test = nullptr;
		}
		host.requestAnimation("HAIRCUTS");
	}
	if (f == 110) {
		scm::Animation a{"BRB_Cut", "HAIRCUTS", 0x0605, -1, 8, true, true, true, false, false, false};
		host.playAnimation(1, a);
		host.playAnimation(actor, a);
		host.removeAnimation(a.block);
		running = host.animationCommand(1, 0x062E, nullptr, a.task) == 1;
	}
	if (f != 130) return;
	FILE* out = fopen("fat:/sanopendreas_scmtest.txt", "w");
	if (!out) return;
	scm::Vm& vm = scm_host::vm();
	char sb[192];
	scm_host::statsLine(sb, sizeof sb);
	fprintf(out, "init: %s globalBytes=%lu introOff=%lu\n",
	        sb, (unsigned long)vm.header().globalBytes, (unsigned long)vm.missionOffset(2));
	fprintf(out, "sequence: errorCm=%d turned=%d nested=%d\n", (int)(distance * 100), turned, nested);
	const float phase = host.animationCommand(1, 0x0613, "BRB_Cut", 0);
	const float npcPhase = host.animationCommand(actor, 0x0613, "BRB_Cut", 0);
	const float length = host.animationCommand(1, 0x061A, "BRB_Cut", 0);
	host.animationCommand(1, 0x0614, "BRB_Cut", 0.5f);
	host.animationCommand(1, 0x0612, "BRB_Cut", 0);
	cj::scriptTrack().advance(10);
	const float paused = host.animationCommand(1, 0x0613, "BRB_Cut", 0);
	host.animationCommand(1, 0x0612, "BRB_Cut", 1);
	host.animationCommand(1, 0x0393, "BRB_Cut", 0.5f);
	cj::scriptTrack().advance(4);
	const float delta = host.animationCommand(1, 0x0613, "BRB_Cut", 0) - paused;
	host.taskClear(1);
	host.deleteChar(actor);
	fprintf(out, "play: active=%d cj=%d npc=%d lengthMs=%d paused=%d halfSpeed=%d cleared=%d\n",
	        running, phase > 0, npcPhase > 0, (int)length, fabsf(paused - 0.5f) < 0.02f,
	        fabsf(delta * length - 1000.f / 30) < 1.f, host.animationCommand(1, 0x062E, nullptr, 0x0605) == 7);
	host.requestAnimation("HAIRCUTS");
	host.requestAnimation("haircuts");
	const bool queued = !host.animationLoaded("haircuts");
	animstore::serviceScriptBlocks();
	const int block = animstore::scriptBlock("haircuts");
	const int before = animstore::residentClips();
	scm::Animation timed{"BRB_Cut", "HAIRCUTS", 0x0812, 100, 8, true, false, false, true, false, false};
	host.playAnimation(1, timed);
	cj::scriptTrack().advance(5);
	const bool timedActive = !cj::scriptTrack().interruptible() &&
	                         host.animationCommand(1, 0x062E, nullptr, timed.task) == 1;
	cj::scriptTrack().advance(1);
	const bool done = host.animationCommand(1, 0x062E, nullptr, timed.task) == 7;
	const bool heldPose = host.animationCommand(1, 0x0611, timed.name, 0) != 0;
	host.taskClear(1);
	fprintf(out, "timed: active=%d done=%d held=%d\n", timedActive, done, heldPose);
	auto* clip = animstore::acquire(block, "BRB_Cut");
	host.removeAnimation("HAIRCUTS");
	const bool held = clip && animstore::residentClips() == before + 1;
	animstore::release(clip);
	fprintf(out, "anim: queued=%d loaded=%d held=%d released=%d ped=%d\n", queued,
	        block >= 0, held, !host.animationLoaded("haircuts") && animstore::residentClips() == before,
	        host.animationLoaded("PED"));
	// Check the script label against the population record used in Ganton.
	auto* gan = peddata::scriptZone("GAN1");
	const int savedGang = gan ? gan->gang[1] : -1;
	const bool sameZone = gan && gan == peddata::zoneAt(2495.f, -1670.f);
	if (gan) {
		gan->gang[1] ^= 1;
		peddata::resetScriptZones();
	}
	fprintf(out, "zones: count=%u gan1=%d match=%d reset=%d\n", peddata::stats().zones,
	        savedGang, sameZone, gan && gan->gang[1] == savedGang);
	// 1. Start real MAIN campaign thread and run 20 ticks on ARM9!
	const bool startedMain = scm_host::startCampaign();
	for (int i = 0; i < 20; i++) vm.update(33, 256);
	scm_host::statsLine(sb, sizeof sb);
	fprintf(out, "main: started=%d %s\n", startedMain ? 1 : 0, sb);
	if (gan) fprintf(out, "GAN1: pop=%u gang1=%u dealer=%u races=%u\n",
	                 gan->popType, gan->gang[1], gan->dealer, gan->races);
	// 2. Step real GTA SA mission 2 (INTRO) through the paged cache on ARM9
	vm.stopAllThreads();
	const int tid = vm.startMission(2);
	for (int i = 0; i < 6; i++) vm.update(33, 256);
	scm_host::statsLine(sb, sizeof sb);
	fprintf(out, "intro: tid=%d name=%s onMission=%ld %s\n",
	        tid, tid >= 0 && vm.thread(tid) ? vm.thread(tid)->name : "?",
	        (long)vm.globalInt(0x0664), sb);
	// 3. Real 3D script NPC spawn + blip + task + cleanup via scm_host
	const int pedH = scm_host::host().createChar(4, 105, player::g.x + 3.0f, player::g.y + 2.0f, player::g.z);
	const int pedBlip = scm_host::host().addBlipForChar(pedH);
	scm_host::host().taskGoToCoord(pedH, player::g.x + 8.0f, player::g.y + 2.0f, player::g.z, 4);
	fprintf(out, "scriptPed: h=%d exist=%d dead=%d blip=%d pedsLive=%d\n",
	        pedH, scm_host::host().doesCharExist(pedH) ? 1 : 0,
	        scm_host::host().isCharDead(pedH) ? 1 : 0, pedBlip, peds::count());
	scm_host::host().removeBlip(pedBlip);
	scm_host::host().deleteChar(pedH);
	// 4. Test Save/Load/Delete v4 multi-slot (slot 1 & slot 3) with 13 weapons + SCM globals + delete!
	player::giveAllWeapons();
	player::g.money = 11111;
	const bool saved1 = missions::saveSlot(1);
	player::g.money = 77777;
	player::setClock(19, 30);
	const bool saved3 = missions::saveSlot(3);
	player::clearWeapons();
	player::g.money = 0;
	vm.setGlobalInt(0x0664, 0);
	const bool loaded3 = missions::loadSlot(3);
	const bool del3 = save::removeSlot(3);
	char sum1[48] = {};
	save::slotSummary(1, sum1, sizeof sum1);
	fprintf(out, "saveV4: s1=%d s3=%d l3=%d money=%d clock=%u:%02u wep=%d onMission=%ld del3=%d f1=%d f3=%d sum1='%s' heapok=%d\n",
	        saved1 ? 1 : 0, saved3 ? 1 : 0, loaded3 ? 1 : 0, player::g.money, player::g_clockH, player::g_clockM,
	        player::g.weaponType, (long)vm.globalInt(0x0664), del3 ? 1 : 0,
	        save::slotFilled(1) ? 1 : 0, save::slotFilled(3) ? 1 : 0, sum1, (int)mem::check());
	vm.stopAllThreads();
	fclose(out);
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_CUTTEST)
static void cutTest(int f) {
	static FILE* out;
	static int phase;
	static int wait;
	if (!cutscene::isOriginal()) return;
	auto dump = [&](const char* label, const char* shot) {
		if (!out) out = fopen("fat:/sanopendreas_cuttest.txt", "w");
		if (out) {
			const world::Stats& ws = world::stats();
			const veh::Stats& vs = veh::stats();
			float eye[3], target[3], fovY = 60.0f, roll = 0.0f;
			cutscene::view(eye, target, &fovY, &roll);
			int actors,cast,cars,vehicles;
			cutscene::debugAssets(actors,cast,cars,vehicles);
			fprintf(out, "%s f=%d st=%u t=%lu/%lu area=%d eye=%.1f,%.1f,%.1f tgt=%.1f,%.1f,%.1f fov=%.1f "
			        "w=%u/%u drop=%u failM=%u(r=%u,%luB) veh=%u polys=%u>%u heapok=%d cast=%d/%d cars=%d/%d\n",
			        label, f, cutscene::stage(), (unsigned long)cutscene::elapsed(), (unsigned long)cutscene::total(),
			        world::area(), eye[0], eye[1], eye[2], target[0], target[1], target[2], fovY,
			        ws.drawn, ws.candidates, ws.culledBudget, ws.compileFailModel, ws.compileFailReason,
			        (unsigned long)ws.compileFailBytes, vs.drawn, ws.polysBefore, ws.polysAfter, (int)mem::check(),
			        actors,cast,cars,vehicles);
			fflush(out);
		}
		if (shot) video::requestCapture(shot);
	};
	if (cutscene::stage() == 0) {
		if (phase == 0 && ++wait == 50) {
			player::setClock(6, 30);
			cutscene::debugSeek(90);
			phase = 1; wait = 0;
		} else if (phase == 1 && ++wait == 15) {
			dump("prolog1_jetbridge", "fat:/sanopendreas_cut0.dscr");
			cutscene::debugSeek(560);
			phase = 2; wait = 0;
		} else if (phase == 2 && ++wait == 45) {
			dump("prolog1_baggage", "fat:/sanopendreas_cut1.dscr");
			cutscene::debugSeek(1180);
			phase = 3; wait = 0;
		} else if (phase == 3 && ++wait == 45) {
			dump("prolog1_taxi", "fat:/sanopendreas_cut2.dscr");
			phase = 4; wait = 0;
		} else if (phase == 4 && ++wait == 8) {
			cutscene::debugSeek(cutscene::total());
			phase = 5; wait = 0;
		}
	} else {
		if (phase < 6) {
			if (++wait < 32) return;
			dump("prolog3_street", "fat:/sanopendreas_cut_street.dscr");
			cutscene::debugSeek(240);
			phase = 6; wait = 0;
		} else if (phase == 6 && ++wait == 45) {
			dump("prolog3_arrival", "fat:/sanopendreas_cut3.dscr");
			cutscene::debugSeek(1500);
			phase = 7; wait = 0;
		} else if (phase == 7 && ++wait == 35) {
			dump("prolog3_alley", "fat:/sanopendreas_cut4.dscr");
			cutscene::debugSeek(2600);
			phase = 8; wait = 0;
		} else if (phase == 8 && ++wait == 35) {
			dump("prolog3_closeup", "fat:/sanopendreas_cut5.dscr");
			if (out) { fclose(out); out = nullptr; }
			phase = 9;
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_STOMPTEST)
static void stompTest(int f) {
	static int ped=-1, presses, last=-1, lastTime=-1, kicks;
	static float initial, beforeKick[2];
	static FILE* log;
	if (f==1) cutscene::stop();
	if (f==150) {
		player::debugSetView(0.f,.3f);
		const auto& g=player::g;
		ped=peds::spawnNear(g.x,g.y,g.z);
		peds::debugPlace(ped,g.x,g.y+1.f,g.z,3.1416f);
		log=fopen("fat:/stomp.txt","w");
	}
	if (!log) return;
	peds::Info info{};
	peds::info(ped,info);
	if (f==150) initial=info.health;
	// Isolate combo timing from random retaliation until the knockdown.
	if (info.task==peds::TASK_HIT) peds::debugPlace(ped,info.x,info.y,info.z,3.1416f);
	const char* clips[]={"FightA_1","FightA_2","FightA_3","FightA_G"};
	int active=-1,t=-1;
	for (int i=0;i<4;++i) {
		const int time=cj::clipTime(clips[i]);
		if (time>=0 && (i>active)) { active=i; t=time; }
	}
	if (active!=last || (active==3 && t<lastTime)) {
		if (active==3 && ++kicks<=2) beforeKick[kicks-1]=info.health;
		fprintf(log,"%d move=%d hp=%.1f dy=%.2f anim=%s task=%s\n",
		        f,active,info.health,info.y-player::g.y,cj::animName(),peds::taskName(info.task));
	}
	last=active; lastTime=t;
	// One distinct press per move, including one before the finisher lands.
	const bool press=f==155 || (active==presses-1 && t>=6 && presses>0 && presses<5);
	input::debugHold(press ? KEY_A : 0);
	if (press) ++presses;
	if (f==320) {
		fprintf(log,"presses=%d kicks=%d hp=%.1f->%.1f heap=%d stompOK=%d\n",
		        presses,kicks,initial,info.health,mem::check(),presses==5 && kicks==2 && initial>beforeKick[0] &&
		        beforeKick[0]>beforeKick[1] && beforeKick[1]>info.health);
		fclose(log);
		log=nullptr;
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_FISTTEST)
static void fistTest(int f) {
	static int ped=-1;
	if (f==1) cutscene::stop();
	if (f==150) {
		player::debugSetView(0.f,0.3f);
		const auto& g=player::g;
		ped=peds::spawnNear(g.x,g.y,g.z);
		if (ped>=0) peds::debugPlace(ped,g.x+0.65f,g.y+1.f,g.z,3.1416f);
		input::debugHold(KEY_R);
	}
	if (f==151) scm_host::vm().setFightingStyle(5,0);
	if (f==155) input::debugHold(KEY_R|KEY_B);
	if (f==161) {
		const auto& g=player::g;
		player::meleeHitBy(g.x+0.65f,g.y+1.f,0,10.f,ped,0,0);
	}
	if (f==165) input::debugHold(KEY_R);
	if (f==170) input::debugHold(KEY_R|KEY_A);
	if (f==173) input::debugHold(KEY_R);
	if (f==182) input::debugHold(0);
	if (f==190) {
		scm_host::vm().setFightingStyle(6,0);
		input::debugHold(KEY_R|KEY_B);
	}
	if (f==200) scm_host::vm().setFightingStyle(7,0);
	if (f==210) input::debugHold(0);
	if (f==211) {
		player::g.armour=10;
		player::takeDamage(10, -1, scm::Fall);
		player::takeDamage(10, -1, scm::Drowning);
	}
	if (f==213) player::takeDamage(30, -1, scm::RunOver);
	if (f>=150 && f<=215 && (f%5==0 || (f>=170 && f<=180) || f==212)) {
		if (FILE* out=fopen("fat:/fisttest.txt",f==150 ? "w" : "a")) {
			peds::Info info{};
			if (ped>=0) peds::info(ped,info);
			fprintf(out,"%d ped=%d lock=%d heading=%.2f hp=%.1f anim=%s heap=%d guard=%d cj=%.1f vest=%.1f t=%d\n",
			        f,ped,player::aimLock().ped,player::g.heading,info.health,cj::animName(),mem::check(),player::g.blocking,player::g.health,player::g.armour,cj::clipTime("FightB_1"));
			fclose(out);
		}
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_PEDTEST)
// Headless ped test (after the screenshot sequence): a ped placed 1 m in
// front of CJ takes a punch combo (hit / knock-down / response), then CJ gets
// a pistol and shoots a second one (death, the others flee). One line per 20
// frames to sanopendreas_pedtest.txt (the nearest peds' task / health), shot6..8.
static void pedTest(int f) {
	static FILE* out;
	static int a = -1, b = -1;
	auto log = [&](const char* what) {
		if (!out) return;
		const peds::Stats& ps = peds::stats();
		fprintf(out, "%4d %-6s cj=%.2f,%.2f hp=%d anim=%s $%d wanted=%d live=%u drawn=%u upd=%lu draw=%lu fps=%lu |", f, what,
		        player::g.x, player::g.y, (int)player::g.health, cj::animName(), player::g.money, player::g.wantedLevel, ps.live, ps.drawn,
		        (unsigned long)ps.updateUs, (unsigned long)ps.drawUs, timing::fps());
		for (int i = 0; i < peds::MAX; i++) {
			peds::Info in;
			if (!peds::info(i, in)) continue;
			const float dx = in.x - player::g.x, dy = in.y - player::g.y;
			fprintf(out, " #%d%s id%d %s hp%d %.1fm t%d", i, i == a ? "A" : i == b ? "B" : "", in.modelId,
			        peds::taskName(in.task), (int)in.health, sqrtf(dx * dx + dy * dy), in.target);
		}
		fputc('\n', out);
	};
	if (f == 1) cutscene::stop();
	if (f == 90) {   // shot0 (frame 120, before any capture borrows VRAM D) shows a ped up close
		const int c = peds::spawnNear(player::g.x, player::g.y, player::g.z);
		peds::debugPlace(c, player::g.x + 0.6f, player::g.y + 2.2f, player::g.z, 3.1416f);
	}
	if (f == 600) {
		player::respawn();
		player::debugSetView(0.0f, 0.3f);
		out = fopen("fat:/sanopendreas_pedtest.txt", "w");
		a = peds::spawnNear(player::g.x, player::g.y, player::g.z);
		b = peds::spawnNear(player::g.x, player::g.y, player::g.z);
		log("spawn");
	}
	if (f == 610) {
		peds::debugPlace(a, player::g.x, player::g.y + 1.0f, player::g.z, 3.1416f);
		peds::debugPlace(b, player::g.x + 2.0f, player::g.y + 7.0f, player::g.z, 3.1416f);
	}
	if (f > 600 && f < 1200 && (f % 20 == 0 || (f > 640 && f < 900 && f % 5 == 0))) log(f < 760 ? "punch" : f < 900 ? "after" : "shoot");
	if (f == 640) video::requestCapture("fat:/sanopendreas_shot6.dscr");
	for (int k = 0; k < 3; k++) {
		if (f == 650 + k * 22) input::debugHold(KEY_A);
		if (f == 653 + k * 22) input::debugHold(0);
	}
	if (f == 700) video::requestCapture("fat:/sanopendreas_shot7.dscr");
	if (f == 900) {
		player::giveWeapon(player::WEAPON_PISTOL, 50);
		peds::Info in;
		if (peds::info(b, in)) player::debugSetView(atan2f(-(in.x - player::g.x), in.y - player::g.y), 0.3f);
	}
	if (f >= 930 && f < 1060 && f % 16 == 0) input::debugHold(KEY_R | KEY_A);
	if (f >= 930 && f < 1060 && f % 16 == 4) input::debugHold(KEY_R);
	if (f == 1060) input::debugHold(0);
	if (f == 1000) video::requestCapture("fat:/sanopendreas_shot8.dscr");
	// escape: a ped goes for CJ, CJ sprints away; it must lose him and walk on
	if (f == 1200) {
		player::respawn();
		peds::removeAll();
	}
	if (f >= 1210 && f < 1260 && a < 0 && f % 10 == 0) a = peds::spawnNear(player::g.x, player::g.y, player::g.z);
	if (f == 1200) a = -1;
	if (f == 1260 && a >= 0) {
		// east of CJ; he sprints west (open street, the mission house is south)
		peds::debugPlace(a, player::g.x + 3.0f, player::g.y, player::g.z, 1.5708f);
		peds::debugAttackPlayer(a);
		player::debugSetView(1.5708f, 0.3f);
	}
	if (f == 1290) input::debugHold(KEY_UP | KEY_B);
	if (f == 1650) input::debugHold(0);
	if (f > 1200 && f < 2100 && f % 20 == 0) log(f < 1290 ? "chase" : f < 1650 ? "flee" : "lost");
	if (f == 2100 && out) {
		log("end");
		fclose(out);
		out = nullptr;
	}
}
#endif

void draw() {
#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_DBGUITEST)
	static int s_uiFrames;
	if (s_gameActive) dbguiTest(++s_uiFrames);
#endif
#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_PERFMENUTEST)
	static int perfFrames;
	if (s_gameActive || perfFrames) performanceMenuTest(++perfFrames);
#endif
#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_MENUAUDTEST)
	static int s_testFrames;   // counts menu frames too (the in-game hooks stop in the menu)
	if (s_gameActive || FrontEndMenuManager.m_bMenuActive) menuAudTest(++s_testFrames);
#endif
	if (s_screen == Screen::GAME) {
		static bool s_menuLast;   // the backbuffer holds the menu's bottom screen
		if (FrontEndMenuManager.m_bMenuActive) {
			if (!s_menuLast) FrontEndMenuManager.invalidateBottom();
			s_menuLast = true;
			FrontEndMenuManager.drawBottom();
			return;
		}
		s_menuLast = false;
		if (s_gameActive && chud::ready()) {
			drawGameHud();
#ifdef SANOPENDREAS_DEBUG
			// fat-backend smoke proof: after ~2s of game HUD, drop a marker on
			// the SD so headless test runs can confirm the full path rendered
			static int s_gameFrames;
			++s_gameFrames;
#ifdef SANOPENDREAS_PROPTEST
			{
				const int f=s_gameFrames;
				static unsigned checks;
				if (f==1) cutscene::stop();
				if (f==20) player::teleport(2215.2f,-1157.f,26.f,0.f);
				// Jefferson lamppost2. Use the actual streamed COL and focused car queries.
				if (f==160 || f==220 || f==300 || f==540) {
					const int32_t p[]={f==300 ? 283671 : 283737,f==300 ? -150504 : -147546,3456};
					int32_t d[3]; uint8_t surface;
					const int32_t lo[]={p[0]-64,p[1]-64,p[2]-64}, hi[]={p[0]+64,p[1]+64,p[2]+64};
					col::focus(lo,hi,-1);
					auto test=[&](int speed) {
						roadprops::Impact hit{speed,0,1500.f};
						return col::sphereContactCu(p,64,d,surface,-1,&hit);
					};
					if (f==160) {
						if (test(100)) checks|=1;
						if (!test(1400)) checks|=2;
						if (!test(100)) checks|=4;
					}
					if (f==220 && !test(100)) checks|=8;
					if (f==300 && test(100)) checks|=16;
					if (f==540 && test(100)) checks|=32;
					col::unfocus();
				}
				if (f==220 || f==300 || f==540) {
					auto& host=scm_host::host();
					auto lamp=[&](float x,float y,float radius,bool any) {
						return host.objectState(1290,x,y,30.5546875f,radius,any);
					};
					if (f==220 && lamp(2217.1953125f,-1152.703125f,0,false)==3) checks|=64;
					if (f==300 && !lamp(2216.68f,-1175.81f,25,false) &&
					    lamp(2216.68f,-1175.81f,25,true)) checks|=128;
					if (f==540 && !lamp(2217.2f,-1152.7f,2,true)) checks|=256;
				}
				if (f==240) player::teleport(2216.68f,-1181.f,25.f,0.f);
				if (f==320) player::teleport(2495.f,-1664.f,13.f,0.f);
				if (f==420) player::teleport(2215.2f,-1157.f,26.f,0.f);
				// Same model as a script object, offset three metres east.
				static int prop;
				auto& owner=scm_host::host();
				if (f==450) prop=owner.createObject(1290,2220.1953125f,-1152.703125f,30.5546875f);
				if (f==500) if (auto* o=owner.objects.get(prop)) {
					const int32_t p[]={284121,-147546,3456};
					int32_t d[3]; uint8_t surface;
					roadprops::Impact hit{1400,0,1500.f};
					auto collide=[&]() {
						return col::sphereContactCu(p,64,d,surface,contacts::car(0),&hit);
					};
					o->record=true;
					o->breakable=false;
					if (collide() && o->collided && o->health==1000) checks|=512;
					o->breakable=true;
					hit.contacted=0;
					if (collide() && o->health<1000 && o->health>0) checks|=1024;
					const int hp=o->health;
					if (collide() && o->health==hp) checks|=2048;
					o->health=1;
					hit.contacted=0;
					if (!collide() && !o->health) checks|=4096;
					owner.deleteObject(prop);
				}
				if (f==560) player::teleport(2444.6f,-1976.f,13.f,3.14159f);
				if (f==670) {
					col::blastProps(2444.6f,-1982.f,13.f,4.f,120.f);
					prop=owner.createObject(1230,2442.f,-1977.f,15.5f);
					if (auto* box=owner.objects.get(prop)) {
						box->record=true;
						box->setDynamic(true);
						box->setMotion(false,false,1,0,0);
						box->setMotion(true,false,0,120,0);
					}
				}
				if (f>670 && f<860) {
					if (world::loosePropMoved()) checks|=8192;
					if (auto* box=owner.objects.get(prop)) {
						if (box->collided && box->velocity[2]>.3f) checks|=16384;
						if (!(checks&65536) && box->collided && !box->dynamic && box->health && box->pos[2]>12.f) {
							checks|=32768;
							if (scm_host::objectContact(prop,contacts::car(0),6.f,500,0) &&
							    box->dynamic && box->velocity[0]>0) checks|=65536;
						}
					}
				}
				if (f==860) {
					if (FILE* out=fopen("fat:/props.txt","w")) {
						fprintf(out,"propMotion checks=%u heap=%d\n",checks,mem::check());
						fclose(out);
					}
				}
			}
#endif
#ifdef SANOPENDREAS_WASTEDTEST
			{
				static FILE* out;
				const int frame=s_gameFrames;
				auto& g=player::g;
				if (frame==1) cutscene::stop();
				if (frame==40 || frame==90 || frame==310) cj::playScriptAnimation({"IDLE_stance","ped",0x0605,-1,8,true,true,true,false,false,false});
				if (frame==60) {
					out=fopen("fat:/wasted.txt","w");
					g.health=0;
				}
				if (frame==320) {
					g.armour=0;
					player::meleeHitBy(g.x+1,g.y,0,1000,-1,0,0);
				}
				if (out && frame%10==0) {
					const char* clip=cj::animName();
					fprintf(out,"%d hp=%d down=%d banner=%d clip=%s t=%d end=%d script=%d\n",frame,
					        int(g.health),player::isDown(),chud::bannerActive(),clip,cj::clipTime(clip),
					        cj::clipEnded(clip),cj::scriptTrack().active());
				}
				if (out && frame==550) {
					fprintf(out,"wasted heap=%d\n",mem::check());
					fclose(out);
					out=nullptr;
				}
			}
#endif
#ifdef SANOPENDREAS_SCMTURFTEST
			{
				static char label[9]{};
				static int mask,peak,can,started,phases;
				auto& vm=scm_host::vm();
				const auto& g=player::g;
				if (s_gameFrames==1) cutscene::stop();
				if (s_gameFrames==60) {
					scm_host::host().zoneName(g.x,g.y,g.z,true,label);
					if (auto* z=peddata::scriptZone(label)) {
						z->gang[0]=25; z->gang[1]=0;
						vm.enableGangWars(true);
						for (int i=0;i<3;++i) vm.gangCasualty(0,g.x,g.y,g.z);
						can=vm.canStartGangWar(); started=vm.rules().war.active();
					}
				}
				const auto& e=vm.rules().war.local;
				phases|=1<<e.phase;
				if (e.phase==scm::GangWar::Fighting) {
					int n=peds::debugWave();
					if (n>peak) peak=n;
					if (n==e.wave) mask|=1<<(n-1);
				}
				if (s_gameFrames==600) if (auto* out=fopen("fat:/turf.txt","w")) {
					const auto* z=peddata::scriptZone(label);
					fprintf(out,"turf3 mask=%d peak=%d zone=%s captured=%d phase=%d wave=%d kills=%d heap=%d\n",
					        mask,peak,label,z ? z->capturedFrom : -1,e.phase,e.wave,e.defeated,mem::check());
					fprintf(out,"can=%d started=%d phases=%d enabled=%d peds=%d\n",can,started,phases,vm.rules().gangWars,peds::count());
					fclose(out);
				}
			}
#endif
#ifdef SANOPENDREAS_GATETEST
			gateTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_FOODTEST
			foodTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_VENDINGTEST
			vendingTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMCHATTEST
			scriptChatTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMMETERTEST
			scriptMeterTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMCAMTEST
			scriptCameraTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMPROPDAMAGETEST
			scmPropDamageTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMESCAPETEST
			scriptEscapeTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMNPCMOTIONTEST
			scriptNpcMotionTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMLIFETIMETEST
			scriptLifetimeTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMOBJECTTEST
			scriptObjectTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMTRAFFICTEST
			scriptTrafficTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMHUDTEST
			scriptHudTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMTEXTTEST
			if (s_gameFrames == 1) cutscene::stop();
			if (s_gameFrames == 40) {
				scm_host::vm().stopAllThreads();
				scm_host::vm().startMission(2);
			}
			if (s_gameFrames > 40 && s_gameFrames <= 80) {
				const auto& text = scm_host::vm().textCommands();
				const int alpha = text.count ? text.lines[0].style.colour.a : 0;
				if (auto* f = fopen("fat:/scmtxt.txt", s_gameFrames == 41 ? "w" : "a")) {
					fprintf(f, "%d lines=%d alpha=%d fade=%d key=%s\n", s_gameFrames, text.count, alpha,
					        scm_host::vm().fade().alpha, text.count ? text.lines[0].key : "");
					fclose(f);
				}
				if (s_gameFrames == 65) {
					if (auto* f = fopen("fat:/scmtxt.dscr", "wb")) {
						fwrite("DSCR\x00\x01\xc0\x00", 1, 8, f);
						fwrite(subfb::frame(), 2, 256*192, f);
						fclose(f);
					}
				}
			}
#endif
#ifdef SANOPENDREAS_ASMTEST
			asmTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_COLTEST
			colTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_AUDTEST
			audTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_VEHTEST
			vehTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_VEHSPAWNTEST
			vehSpawnTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_BIKESTUNTTEST
			bikeStuntTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_STUNTTEST
			stuntTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_HYDRAULICTEST
			hydraulicTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SKIDTEST
			skidTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_WORLDTEST
			worldTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_FLICKERTEST
			flickerTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_DETAILTEST
			detailTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_STOMPTEST
			stompTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_FISTTEST
			fistTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_PEDTEST
			pedTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_CUTTEST
			cutTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_AMMUTEST
			ammuTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_DININGTEST
			diningTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_GYMTEST
			gymTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_HOUSETEST
			houseTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_CAMPAIGNTEST
			campaignTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_RYDERTEST
			ryderTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMLOADTEST
			scmLoadTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMCAUSETEST
			scmCauseTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMSEATSTEST
			scmSeatsTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMRCFXTEST
			scmRcFxTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMCOMBATTEST
			scmCombatTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMSWIMTEST
			scmWaterTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMRAILBOATTEST
			scmRailBoatTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMPRESENTTEST
			scmPresentationTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMPURCHASETEST
			scmPurchaseTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMPANELTEST
			scmPanelTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMCARRYTEST
			scmCarryTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMHOISTTEST
			scmHoistTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMPLANETEST
			scmPlaneTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_POLICEFLIGHTTEST
			policeFlightTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMBEAMSTEST
			scmBeamsTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMLINKSTEST
			scmLinksTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMSERVICETEST
			veh::serviceTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMSEATTEST
			if (s_gameFrames==1) cutscene::stop();
			scm_host::seatTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_TRAFFICTEST
			veh::trafficTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMWORKSHOPTEST
			workshopTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMTUNINGTEST
			scmTuningTest(s_gameFrames);
			if (s_gameFrames>155) scmGarageTest(s_gameFrames-155);
#endif
#ifdef SANOPENDREAS_SCMTRAFFICMODSTEST
			scmTrafficModsTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMWORLDOPSTEST
			scmWorldOpsTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMTRAINTEST
			scmTrainTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMFXTEST
			scmFxTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMIPLTEST
			scmIplTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMEVENTTEST
			scmEventTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMPICKTEST
			scmPickTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMRADTEST
			scmRadarTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMMDLTEST
			scmModelTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMBATCHTEST
			scmBatchTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMGENTEST
			scmGenTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMRAILTEST
			scmRailTest(s_gameFrames);
#endif
#if defined(SANOPENDREAS_SCMHITTEST) || defined(SANOPENDREAS_SCMWATERTEST)
			scmHitTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMSTUCKTEST
			scmStuckTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMNPCSTATTEST
			scmNpcStatTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMPOLICYTEST
			scmPolicyTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMESCORTTEST
			scmEscortTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMROADTEST
			scmRoadTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMDUCKTEST
			scmDuckTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMLOCKTEST
			scmLockTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMDAMAGETEST
			scmDamageTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMGARAGETEST
			scmGarageTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMRESTARTTEST
			scmRestartTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMCTRLTEST
			scmControlTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMMOUNTTEST
			scmMountTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMFALLTEST
			scmFallTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMACTIONTEST
			scmActionTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMPAIRTEST
			scmPairTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMSOCIALTEST
			scmSocialTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMDRIVEMODETEST
			scmDriveModeTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_CHATTEST
			chatTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMSCENETEST
			scmSceneTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMFURNITURETEST
			scmFurnitureTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMFOLLOWTEST
			scmFollowTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMWALKTEST
			scmWalkTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMTASKTEST
			scmTaskTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMDRIVETEST
			scmDriveTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_FREEZETEST
			freezeTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_CARRECTEST
			recordingTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_GROUPTEST
			groupTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMSTYLETEST
			scmStyleTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SCMTEST
			scmTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_SWIMSAVETEST
			swimSaveTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_COREGAMEPLAYTEST
			coreGameplayTest(s_gameFrames);
#endif
#ifdef SANOPENDREAS_COMBATTEST
			combatTest(s_gameFrames);
#endif
			// headless screenshots (tools/dsshot.mjs): one per compass direction
			// (shot0 at the marker frame, then turn, give streaming 60 frames,
			// capture), a bird's eye view (shot4), then a teleport 150 m west to
			// exercise sector streaming + eviction (shot5, sanopendreas_hudok2.txt)
#if defined(SANOPENDREAS_SCREENSHOTTEST) || defined(SANOPENDREAS_COLTEST) || defined(SANOPENDREAS_VEHTEST) || \
    defined(SANOPENDREAS_PEDTEST) || defined(SANOPENDREAS_WORLDTEST)
			static const float k_yaw[6] = { 0.0f, 1.5708f, 3.1416f, -1.5708f, 0.0f, 3.1416f };
			for (int k = 0; k < 6; k++) {
				const int at = 120 + k * 90;
				if (k == 4 && s_gameFrames == at - 60) dbg::opts.camDist = 40.0f;
				if (k == 5 && s_gameFrames == at - 60) {
					dbg::opts.camDist = dbg::Options().camDist;
					player::g.x -= 150.0f;
				}
				if (k && s_gameFrames == at - 60) player::debugSetView(k_yaw[k], k == 4 ? 1.2f : 0.15f);
				if (s_gameFrames == at) {
					char path[40];
					snprintf(path, sizeof path, "fat:/sanopendreas_shot%d.dscr", k);
					video::requestCapture(path);
				}
			}
#endif
			const world::Stats& ws = world::stats();
			auto worldLine = [&](FILE* f) {
				fprintf(f, "world: sec=%u inst=%u cand=%u drawn=%u cullF=%u cullB=%u ready=%u loading=%u "
				        "tex=%u fail=%u lists=%luK texvram=%luK loads=%lu reloads=%lu evict=%lu pops=%lu up=%lu polys=%u>%u upd=%luus draw=%luus scan=%luus\n",
				        ws.sectors, ws.instances, ws.candidates, ws.drawn, ws.culledFrustum, ws.culledBudget,
				        ws.modelsReady, ws.modelsLoading, ws.textures, ws.texFailed,
				        (unsigned long)(ws.listBytes >> 10), (unsigned long)(ws.texVram >> 10),
				        (unsigned long)ws.loads, (unsigned long)ws.reloads, (unsigned long)ws.evictions,
				        (unsigned long)ws.budgetPops,
				        (unsigned long)ws.uploads, ws.polysBefore, ws.polysAfter,
				        (unsigned long)ws.updateUs, (unsigned long)ws.drawUs, (unsigned long)ws.scanUs);
				fprintf(f, "gx: baked=%lu rejected=%lu\n", (unsigned long)ws.bakedLists, (unsigned long)ws.bakedRejected);
				const col::Stats& cs = col::stats();
				fprintf(f, "col: models=%u bytes=%luK near=%u wants=%u miss=%u loads=%lu upd=%uus query=%uus push=%uus "
				        "ftests=%lu dbgfaces=%u pos=%.2f,%.2f,%.2f viewz=%.2f camdist=%.2f\n",
				        cs.models, (unsigned long)(cs.bytes >> 10), cs.nearCount, cs.wants, cs.missing,
				        (unsigned long)cs.loads, cs.updateUs, cs.queryUs, cs.pushUs, (unsigned long)cs.faceTests,
				        cs.debugFaces, player::g.x, player::g.y,
				        player::g.z, player::viewZ(), player::camDist());
				char ab[320];
				audio::statsLine(ab, sizeof ab);
				fprintf(f, "%s\n", ab);
				const veh::Stats& vs = veh::stats();
				fprintf(f, "veh: active=%u traffic=%u spawned=%u removed=%u drawn=%u step=%luus draw=%luus\n",
				        vs.active, vs.traffic, vs.spawned, vs.removed, vs.drawn,
				        (unsigned long)vs.stepUs, (unsigned long)vs.drawUs);
				const peds::Stats& ps = peds::stats();
				const pedmodel::Stats& pm = pedmodel::stats();
				fprintf(f, "peds: live=%u max=%u civ=%u gang=%u cops=%u drawn=%u drivers=%u posed=%u polys=%u spawned=%u removed=%u "
				        "zone=%u slot=%u models=%u/%u lists=%luK texvram=%luK upd=%luus(task %lu phys %lu) draw=%luus(pose %lu peak %lu avg %lu) wanted=%u\n",
				        ps.live, ps.maxPeds, ps.civ, ps.gang, ps.cops, ps.drawn, ps.drivers, ps.posed, ps.polys, ps.spawned, ps.removed,
				        ps.zoneType, ps.slot, pm.ready, pm.models, (unsigned long)(pm.listBytes >> 10),
				        (unsigned long)(pm.texVram >> 10), (unsigned long)ps.updateUs, (unsigned long)ps.taskUs, (unsigned long)ps.physUs,
				        (unsigned long)ps.drawUs, (unsigned long)ps.poseUs, (unsigned long)ps.posePeakUs,
				        (unsigned long)(ps.poseCount ? ps.poseTotalUs / ps.poseCount : 0), ps.wanted);
				char sb[160];
				scm_host::statsLine(sb, sizeof sb);
				fprintf(f, "%s\n", sb);
			};
#if defined(SANOPENDREAS_SCREENSHOTTEST) || defined(SANOPENDREAS_COLTEST) || defined(SANOPENDREAS_VEHTEST) || \
    defined(SANOPENDREAS_PEDTEST) || defined(SANOPENDREAS_WORLDTEST)
			if (s_gameFrames == 120 + 5 * 90 + 2) {
				char mb[128];
				mem::summary(mb, sizeof mb);
				FILE* f = fopen("fat:/sanopendreas_hudok2.txt", "w");
				if (f) {
					fprintf(f, "%s fps=%lu cpu=%luus heapok=%d\n", mb, timing::fps(), timing::frameUs(), (int)mem::check());
					worldLine(f);
					fclose(f);
				}
			}
#endif
			if (s_gameFrames == 120) {
				char buf[160], mb[128];
				chud::stats(buf, sizeof buf);
				mem::summary(mb, sizeof mb);
				FILE* f = fopen("fat:/sanopendreas_hudok.txt", "w");
				if (f) {
					fprintf(f, "%s\n%s fps=%lu cpu=%luus (3d %lu sim %lu hud %lu player %lu audio %lu) heapok=%d\n", buf, mb, timing::fps(),
					        timing::frameUs(), timing::sectionUs(timing::SEC_3D), timing::sectionUs(timing::SEC_SIM),
					        timing::sectionUs(timing::SEC_HUD), timing::sectionUs(timing::SEC_PLAYER),
					        timing::sectionUs(timing::SEC_AUDIO), (int)mem::check());
					fprintf(f, "tags:");
					for (int t = 0; t < mem::TAG_COUNT; t++)
						fprintf(f, " %s=%uK", mem::tagName((mem::Tag)t), (unsigned)(mem::tagBytes((mem::Tag)t) >> 10));
					fprintf(f, " vram=%uK\n", (unsigned)(tex::vramBytes() >> 10));
					const timecycle::Colours& tc = timecycle::current();
					fprintf(f, "sky: w=%s>%s t=%.2f top=%d,%d,%d bot=%d,%d,%d far=%d fog=%d sunz=%.2f polys=%d\n",
					        weather::name(weather::g.oldType), weather::name(weather::g.newType),
					        weather::g.interpolation, tc.skyTopR, tc.skyTopG, tc.skyTopB, tc.skyBotR, tc.skyBotG,
					        tc.skyBotB, tc.farClip, tc.fogStart, timecycle::vectorToSun()[2], renderer::polyCount());
					worldLine(f);
					for (int i = 0; i < LOG_LINES; i++) {
						const char* l = s_log[(s_logHead + i) % LOG_LINES];
						if (*l) fprintf(f, "log: %s\n", l);
					}
					fclose(f);
				}
			}
#endif
			return;
		}
		// HUD not loaded yet (frontend / loading screen): flat sky, drawn
		// once — the backbuffer keeps it, no need to refill it every frame
		if (!s_cleared) subfb::clear(RGB15(10, 14, 22) | BIT(15));
		s_cleared = true;
		return;
	}
	dbgui::frame(input::get(), s_gameActive);
}

// After endFrame()'s vblank wait: DMA the software-rendered HUD into VRAM C.
// DEBUG mode writes console tiles directly (tiny, no present needed).
void present() {
	if (s_screen != Screen::GAME) return;
	subfb::present();
#if defined(SANOPENDREAS_ASMTEST) && defined(SANOPENDREAS_RADAR_BG2)
	radar::presentAffine();
#endif
}

Screen screen() { return s_screen; }

void setScreen(Screen s) {
	if (s == s_screen) return;
	s_screen = s;
	if (s == Screen::DEBUG) applyDebug();
	else applyGame();
}

void toggleScreen() { setScreen(s_screen == Screen::DEBUG ? Screen::GAME : Screen::DEBUG); }

void setGameActive(bool on) {
	s_gameActive = on;
	s_cleared = false;
	if (on) chud::invalidate();
}

}
