#include <math.h>
#include <nds.h>
#include <stdlib.h>

#include "audio/audioengine.h"
#include "game/collision.h"
#include "game/cutscene.h"
#include "game/entryexits.h"
#include "game/intro.h"
#include "game/loadscreen.h"
#include "game/missions.h"
#include "game/peddata.h"
#include "game/peds.h"
#include "game/player.h"
#include "game/scm_host.h"
#include "game/sfx.h"
#include "game/timecycle.h"
#include "game/vehicle.h"
#include "game/vehiclemodel.h"
#include "game/weaponmodel.h"
#include "game/weather.h"
#include "game/world.h"
#include "game/menu/menu.h"
#include "game/text/gxt.h"
#include "hud/hud.h"
#include "mem/mem.h"
#include "platform/fs.h"
#include "platform/input.h"
#include "platform/timing.h"
#include "platform/video.h"
#include "render/renderer.h"
#include "render/scriptsprites.h"

enum class AppState { TITLE, MENU, LOADING, INGAME };

static AppState s_state = AppState::TITLE;

// Pause menu closed in-game: its art goes back out of VRAM (and the menu
// reloads it lazily next time), so the world keeps the whole texture budget.
static void closePauseMenu() {
	scm_host::vm().returnedFromMenu();
	FrontEndMenuManager.m_bMenuActive = false;
	FrontEndMenuManager.unloadTextures();
	FrontEndMenuManager.m_bTexturesLoaded = false;
	hud::setGameActive(true);
}

static void boot() {
#ifdef SANOPENDREAS_DSI
	if (isDSiMode()) setCpuClock(true);
#endif
	mem::init();   // carve the RAM regions before anything allocates
	video::init();
	hud::init();
	timing::init();
	renderer::init();
#ifdef SANOPENDREAS_DSI
	if (!isDSiMode()) {
		hud::log("DSi mode required (16 MB RAM)");
		return;
	}
#endif
	hud::log("RAM heap: %u KB", (unsigned)(mem::totalBytes() >> 10));

	if (!fs::init()) {
		hud::log("\x1b[31mfs init failed (no nitrofs, no SD)\x1b[39m");
		return;
	}
	hud::log("fs: %s", fs::backend());
#ifndef SANOPENDREAS_QUICKTEST
	// boot sequence: rockstar logo + SA intro cinematic (skippable)
	// Keep the GX layer black while the bitmap player switches movies.
	video::beginFrame();
	video::setClearColor(0);
	video::endFrame();
	intro::play("game:/movies/logo.dvid");
	intro::play("game:/movies/gtatitles.dvid");
#endif
	if (!TheText.load("game:/text/american.gxt")) {
		hud::log("\x1b[31mamerican.gxt missing (make assets)\x1b[39m");
		return;
	}
	hud::log("gxt ok: %.12s", (const char*)TheText.get("FEP_STG"));
	sfx::init(); // before the title screen: it starts the loading tune
	loadscreen::beginTitle();
}

int main() {
	defaultExceptionHandler();
	boot();
#ifdef SANOPENDREAS_QUICKTEST
#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_PERFMENUTEST)
	cutscene::setEnabled(false);
#endif
	FrontEndMenuManager.m_WantsStartGame = true;
	hud::setScreen(hud::Screen::GAME);
#endif

	FrameSkip skip;
	while (true) {
		timing::frameStart();
		input::poll();
		const input::State& in = input::get();

		if (FrontEndMenuManager.m_WantsQuit) {
			powerOff(POWER_ALL);
		}
		if (FrontEndMenuManager.m_WantsStartGame) {
			FrontEndMenuManager.m_WantsStartGame = false;
			hud::setGameActive(false);
			audio::setGameActive(false);   // the weather bed / ambience stop while the new game loads
			loadscreen::begin();
			s_state = AppState::LOADING;
		}
		// boot title -> frontend -> loading -> ingame transitions
		if (s_state == AppState::TITLE && loadscreen::update()) {
			loadscreen::end();
			FrontEndMenuManager.initialise(); // menu art loads once the title frees VRAM
			hud::log("frontend up: %u screens", (unsigned)SCREEN_COUNT);
			s_state = AppState::MENU;
		}
		static bool sceneTransition = false;
		if (s_state == AppState::LOADING && loadscreen::update()) {
			loadscreen::end();   // the loading jobs already set up CJ, the HUD and player state
			hud::setGameActive(true);
			audio::setGameActive(true);
			s_state = AppState::INGAME;
			if (sceneTransition || missions::newGame()) cutscene::startOriginal();
			if (sceneTransition) scm_host::sceneTransitionDone();
			sceneTransition = false;
		}
		// SELECT toggles the bottom screen: debug UI <-> real game HUD (any state)
		if ((in.down & KEY_SELECT) && !FrontEndMenuManager.m_bMenuActive && !cutscene::active()) hud::toggleScreen();
		bool openingSave = false;
		if (s_state == AppState::INGAME) {
			const bool menuReady = !entryexits::busy() && !cutscene::active() && !scm_host::vm().tripBusy();
			openingSave = menuReady && !FrontEndMenuManager.m_bMenuActive && scm_host::vm().saveMenuRequested();
			const bool manual = (in.down & KEY_START) &&
			                    (FrontEndMenuManager.m_bMenuActive || scm_host::rules().canPause());
			if (openingSave || (manual && menuReady)) {
				sfx::start(); // AE_FRONTEND_START: whoosh on menu open/close
				if (FrontEndMenuManager.m_bMenuActive) {
					closePauseMenu();
				} else {
					world::suspend();   // the menu art needs the VRAM; the map streams back in after
					FrontEndMenuManager.m_bMenuActive = true;
					hud::setScreen(hud::Screen::GAME);
					FrontEndMenuManager.m_bMainMenuSwitch = false;
					FrontEndMenuManager.ensureTextures();
					FrontEndMenuManager.m_bDontDrawFrontEnd = false;
					FrontEndMenuManager.m_nCurrentScreen = SCREEN_INITIAL;
					FrontEndMenuManager.m_nCurrentScreenItem = 0;
					if (openingSave) FrontEndMenuManager.switchToNewScreen(SCREEN_GAME_SAVE);
				}
			}
			if (in.down & KEY_B && FrontEndMenuManager.m_bMenuActive &&
			    FrontEndMenuManager.m_nCurrentScreen == SCREEN_PAUSE_MENU) {
				FrontEndMenuManager.m_bDontDrawFrontEnd = false;
				closePauseMenu();
			}
		}
		// Do not carry the gameplay button edge into the save slot selection.
		if (FrontEndMenuManager.m_bMenuActive && !openingSave) FrontEndMenuManager.process();
		if (s_state == AppState::INGAME && !FrontEndMenuManager.m_bMenuActive &&
		    FrontEndMenuManager.m_bTexturesLoaded) closePauseMenu();

		bool streamed = false;
		const bool gameplay = s_state == AppState::INGAME && !FrontEndMenuManager.m_bMenuActive &&
		                      !cutscene::active() && !entryexits::busy() && !missions::busy() &&
		                      !scm_host::vm().tripBusy() && !scm_host::vm().fade().active() && video::canRepeatFrame();
		const bool render = skip.draw(FrontEndMenuManager.m_frameSkip, gameplay, timing::vblanks());
		if (!render) {
			// Keep one-shot SCM sprites until a geometry frame can submit them.
			auto& q = scriptsprites::commands;
			for (int i = 0; i < q.count; ++i) q.draws[i].pending = q.draws[i].slot != 0;
		}
		u32 t = timing::ticks();
		if (render) {
			video::beginFrame();
			if (FrontEndMenuManager.m_bMenuActive) {
				FrontEndMenuManager.drawFrontEnd();
			} else if (s_state == AppState::TITLE || s_state == AppState::LOADING) {
				loadscreen::draw();
			} else {
				renderer::draw();
				if (!video::photoPending()) {
					scm_host::drawOverlay();
					entryexits::drawFade();
					missions::drawFade();
					cutscene::drawOverlay();
				}
			}
		}
		timing::setSection(timing::SEC_3D, render ? timing::usSince(t) : 0);
		t = timing::ticks();
		if (s_state == AppState::INGAME && !FrontEndMenuManager.m_bMenuActive) {
			const bool loadingTrip = scm_host::vm().tripLoading();
			const bool playing = !loadingTrip && entryexits::update();
			if (loadingTrip) {
				// Keep simulation and ordinary streaming from recentering on the source.
				scm_host::vm().serviceTripLoad();
				streamed = true;
			}
			int fromArea;
			if (entryexits::takeGroupWarp(fromArea)) scm_host::warpGroup(fromArea);
			static u32 s_pedVbl;
			if (playing) {
				const bool scene = cutscene::active();
				if (scene) {
#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_CUTSKIPTEST)
					static int sceneFrames;
					cutscene::update(++sceneFrames == 40 ? (u32)KEY_B : in.down);
#else
					cutscene::update(in.down);
#endif
				}
				if (cutscene::takeNextOriginal()) {
					hud::setGameActive(false);
					audio::setGameActive(false);
					sceneTransition = true;
					loadscreen::beginPrologueTransition();
					s_state = AppState::LOADING;
				}
				if (!scene) peddata::update(player::g.x, player::g.y);
				float colX = player::g.x, colY = player::g.y, colZ = player::g.z;
				if (!scene && player::driving()) {
					if (const veh::Vehicle* cv = veh::get(player::vehicleId())) {
						float lx = cv->moveSpeed[0] * 12.5f, ly = cv->moveSpeed[1] * 12.5f;
						const float l2 = lx * lx + ly * ly;
						if (l2 > 100.0f) {
							const float inv = 10.0f / sqrtf(l2);
							lx *= inv; ly *= inv;
						}
						colX = cv->pos[0] + lx;
						colY = cv->pos[1] + ly;
						colZ = cv->pos[2];
					}
				}
				if (!scene || cutscene::needsCollision()) col::update(colX, colY, colZ);
				// Player simulation consumes button edges on its first fixed step.
				const bool interact = (in.down & input::INTERACT) && !(in.held & input::AIM) && scm_host::controlOn();
				if (!scene && !missions::busy()) {
					const u32 pt = timing::ticks();
					player::update(scm_host::controlOn());
					timing::setSection(timing::SEC_PLAYER, timing::usSince(pt));
				}
				if (!scene) {
					// A queued scene owns the transition until its loading jobs finish.
					if (!sceneTransition) missions::update(interact);
					scm_host::update();
					weaponmodel::update();
				}
				weather::update(player::g.x, player::g.y, player::g.z);     // CWeather::Update
				timecycle::update(player::g.x, player::g.y, player::g.z);   // CTimeCycle::Update
				float worldX = player::g.x, worldY = player::g.y;
				float wx = 0, wy = 0;
				if (scene) cutscene::streamingLead(wx, wy);
				if (!scene && player::driving()) {
					if (const veh::Vehicle* cv = veh::get(player::vehicleId())) {
						// Sector center leads the vehicle by 0.6 seconds.
						wx = cv->moveSpeed[0] * 30.0f;
						wy = cv->moveSpeed[1] * 30.0f;
						const float w2 = wx * wx + wy * wy;
						if (w2 > 35.0f * 35.0f) {
							const float inv = 35.0f / sqrtf(w2);
							wx *= inv; wy *= inv;
						}
						worldX = cv->pos[0] + wx;
						worldY = cv->pos[1] + wy;
						// Bias only the model search toward the inside of a turn.
						const float turn = cv->rawSteer * -0.35f; // rawSteer is positive left
						const float lateral = wx * turn;
						wx += wy * turn;
						wy -= lateral;
					}
				}
				streamed = world::update(worldX, worldY, wx, wy, scene || scm_host::rules().streaming);
				if (!scene && world::area()) veh::updateInterior();
				else if (!scene) veh::update();             // vehicle models, timers, audio
				const u32 vb = timing::vblanks();
				if (!scene) {
					const u32 elapsed=s_pedVbl ? vb-s_pedVbl : 1;
					const u32 ticks=scm_host::vm().presentation().scaled(scm::Presentation::Actors,elapsed>6 ? 6 : elapsed);
					if (ticks) peds::update(ticks);
				}
				s_pedVbl = vb;
			} else s_pedVbl = timing::vblanks();
		}
		const u32 at = timing::ticks();
		audio::service();   // CAudioEngine::Service: entities, bank reads, channels, ambience stream
		timing::setSection(timing::SEC_AUDIO, timing::usSince(at));
		timing::setSection(timing::SEC_SIM, timing::usSince(t));
		// bottom screen renders into a RAM backbuffer (safe mid-frame), then
		// DMA copies the dirty HUD regions to VRAM C during VBlank
		t = timing::ticks();
		hud::draw();
		if (render) scriptsprites::service();
		timing::setSection(timing::SEC_HUD, timing::usSince(t));
		if (streamed) world::finishFrame();
		timing::frameEnd(render);
		if (render) {
			video::endFrame();
			scriptsprites::vblank();
			world::vblank();
			vehmdl::vblank();
			peds::vblank();
		} else {
			// Keep the previous polygon list, fog and texture contents together.
			// The bottom screen still needs its normal VBlank transfer.
			swiWaitForVBlank();
		}
		hud::present();
		if (openingSave) scm_host::vm().saveMenuShown();
	}
	return 0;
}
