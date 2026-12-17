#include "platform/environment.h"

#include "audio/aeweatheraudio.h"
#include "game/debugopts.h"
#include "game/entryexits.h"
#include "game/player.h"
#include "game/scm_rules.h"

namespace environment {
Clock clock() { return {unsigned(player::g_clockH),unsigned(player::g_clockM),player::clockSeconds()}; }
Overrides colours() {
	const auto& extra=scm_host::rules().presentation.extraColour;
	return {entryexits::skyColour(),extra.index,extra.weight};
}
bool weatherEffects() { return dbg::opts.weatherFx; }
void thunder() { aeweather::thunder(); }
}
