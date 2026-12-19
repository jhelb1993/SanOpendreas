COMMON := tools/portable/vehparse.c tools/portable/vehpack.c engine/original_world.c platform/pc/world_view.c \
	tools/portable/gamefiles.c tools/portable/img.c tools/portable/ide.c \
	tools/portable/ipl.c tools/portable/enex.c tools/portable/worldplan.c tools/portable/dff_mesh.c \
	tools/portable/txd.c tools/portable/ifp.c
SHARED_CPP := platform/pc/water.cpp src/game/waterlevel.cpp src/game/weather.cpp src/game/timecycle.cpp \
	src/game/pad.cpp src/game/pedmove_core.cpp src/game/anim.cpp \
	src/game/pedanim.cpp src/game/scriptanim.cpp \
	src/game/animstore.cpp platform/pc/input_bridge.cpp \
	platform/pc/assets/anim_source.cpp platform/pc/mem/mem.cpp \
	platform/pc/platform/files.cpp platform/pc/platform/input.cpp \
	platform/pc/platform/clock.cpp \
	platform/pc/platform/log.cpp platform/pc/game_state_bridge.cpp \
	src/game/zones.cpp src/game/text/gxt.cpp
SDL_AUDIO := src/audio/aeaudio.cpp src/audio/aesoundmanager.cpp src/audio/aetwinloop.cpp \
    src/audio/aevehicleaudio.cpp src/audio/aepedaudio.cpp src/audio/aeweatheraudio.cpp
SDL_CPP := platform/pc/atmosphere.cpp platform/pc/frontend.cpp platform/pc/weapons.cpp platform/pc/heavy.cpp src/audio/aeweaponaudio.cpp $(SHARED_CPP) $(SDL_AUDIO) platform/pc/audio.cpp platform/pc/audio_stream.cpp platform/pc/audio_banks.cpp src/game/skidmarks.cpp platform/pc/tyre_effects.cpp platform/pc/car_model.cpp platform/pc/scm_vehicle.cpp platform/pc/car.cpp platform/pc/traffic.cpp platform/pc/police.cpp platform/pc/pedestrians.cpp platform/pc/population.cpp platform/pc/hud.cpp src/game/scm_vm.cpp \
	src/game/collision.cpp platform/pc/collision_source.cpp platform/pc/actor.cpp platform/pc/walk.cpp
SDL_C := tools/portable/mpeg_video.c $(COMMON) tools/portable/pedpack.c tools/portable/pedscm.c tools/portable/pedpath.c tools/portable/pedparse.c platform/pc/assets/lowend.c tools/portable/worldcol.c tools/portable/worldcol_archive.c tools/portable/cluster.c

SDL_CPP += platform/pc/directory.cpp src/multiplayer/session.cpp src/multiplayer/client.cpp platform/pc/multiplayer.cpp platform/pc/preview.cpp
