#include "platform/pc/game_state_bridge.h"

#include "game/text/gxt.h"
#include "game/zones.h"
#include "game/timecycle.h"
#include "game/weather.h"
#include "platform/environment.h"
#ifndef _WIN32
#include "audio/aeweatheraudio.h"
#include "game/scm_rules.h"
#include "platform/pc/scm.h"
#include "game/world.h"
#endif
#include <math.h>
#include <platform/files.h>
#include <stdio.h>

namespace {
constexpr const char* texts[]={"game:/text/american.gxt","game:/text/french.gxt",
    "game:/text/german.gxt","game:/text/italian.gxt","game:/text/spanish.gxt"};
int currentLanguage=-1;
bool captions=true;
bool wide=true,invertMouse=false;
}
int pc_game_language() { return currentLanguage<0 ? 0 : currentLanguage; }
const char* pc_game_text_path() { return texts[pc_game_language()]; }
int pc_game_subtitles() { return captions; }
int pc_mouse_inverted() { return invertMouse; }
int pc_game_widescreen() { return wide; }
void pc_game_viewport(int w,int h) {
    if (w>0 && h>0) wide=3LL*w>4LL*h;
}
void pc_game_set_text_options(int lang,int subtitles) {
    captions=subtitles!=0;
    if (unsigned(lang)>=sizeof texts/sizeof *texts) lang=0;
    if (currentLanguage==lang) return;
    if (!TheText.load(texts[lang])) {
        if (lang) TheText.load(texts[0]);
        lang=0;
    }
    currentLanguage=lang;
}
extern "C" void pc_game_load_text(void) {
    int lang=0,subtitles=1;
    invertMouse=false;
    if (FILE* f=files::open("game:/display.cfg","rb")) {
        char line[96];
        while (fgets(line,sizeof line,f)) {
            int value;
#if !defined(__3DS__) && !defined(__vita__) && !defined(__SWITCH__) && !defined(__ANDROID__)
            if (sscanf(line,"invert_mouse_y=%d",&value)==1) invertMouse=value!=0;
#endif
            if (sscanf(line,"language=%d",&value)==1) lang=value;
            if (sscanf(line,"subtitles=%d",&value)==1) subtitles=value;
        }
        fclose(f);
    }
    currentLanguage=-1;
    pc_game_set_text_options(lang,subtitles);
    zones::preload();
}

extern "C" const char* pc_game_zone(float x, float y) {
	return (const char*)zones::nameAt(x, y);
}

namespace environment {
static Clock current;
Clock clock() { return current; }
Overrides colours() {
#ifndef _WIN32
    const auto& extra=pc_scm::rules().presentation.extraColour;
    return {0,extra.index,extra.weight};
#else
    return {0,-1,0};
#endif
}
bool weatherEffects() { return true; }
void thunder() {
#ifndef _WIN32
    aeweather::thunder();
#endif
}
}

extern "C" void pc_environment_init(float x, float y) {
	weather::init();
	weather::setToAppropriateTypeNow(x,y);
	while (!timecycle::loadStep()) {}
}

extern "C" void pc_environment_update(const sa_clock* time, float fraction, float x, float y, float z,
                                      float range, pc_environment* out) {
	environment::current={time->hour,time->minute,unsigned(fraction*60.f)};
	weather::update(x,y,z);
	timecycle::update(x,y,z);
	const auto& c=timecycle::current();
	if (!timecycle::loaded() || c.farClip<=0) {
		*out={{68,122,171},{125,166,201},{255,255,255},range*.5f,range};
		return;
	}
	// Scale the fog interval to the visible sector window.
	const float end=fminf(range,float(c.farClip));
	const float start=end*fmaxf(0.f,fminf(.90f,float(c.fogStart)/c.farClip));
	*out={{c.skyTopR,c.skyTopG,c.skyTopB},{c.skyBotR,c.skyBotG,c.skyBotB},{},start,end};
	timecycle::worldLight(out->light[0],out->light[1],out->light[2]);
#ifndef _WIN32
	// The portable world meshes omit the second, night-time prelight set.
	// Approximate warm street lighting outdoors, fading it in bad weather.
	if (!world::area() && !weather::g.lightningFlash) {
		const float night=timecycle::dayNightBalance();
		const float warm=night*fmaxf(0.f,1.f-.65f*weather::g.rain-.55f*weather::g.foggyness-.8f*weather::g.sandstorm);
		out->light[0]=uint8_t(out->light[0]*(1.f-.10f*night+.08f*warm));
		out->light[1]=uint8_t(out->light[1]*(1.f-.10f*night-.21f*warm));
		out->light[2]=uint8_t(out->light[2]*(1.f-.06f*night-.43f*warm));
	}
#endif
}
