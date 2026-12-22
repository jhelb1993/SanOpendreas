#pragma once

#include <stdint.h>

#include "game/anim_clip.h"

// CAnimManager-lite over platform-provided animation blocks. A block (ped.ifp, fat.ifp, ...)
// keeps only its directory resident (12 bytes per clip); a clip record is
// read from the cart the first time someone plays it (one ~2-8 KB read) and
// shared by every player of that clip. Clips are refcounted; unreferenced
// clips stay cached until the ANIM budget (mem/budget.h) needs the room,
// then go least-recently-used first. Pinned clips (the player's on-foot set,
// preloaded under the loading bar) never leave.
namespace animstore {

constexpr int NO_BLOCK = -1;

void init();
// Loose DANM file ("game:/anim/ped.ifp"); the file stays open.
int openFile(const char* path);
// A named animation in the target's archive (DS: anim.dspk, PC: originals).
int openArchive(const char* entry);
int findBlock(const char* name);     // by DANM block name ("ped", "fat")
// SCM requests are idempotent. Service at most one archive directory per frame.
void requestScriptBlock(const char* name);
void requestGreeting();
void serviceScriptBlocks();
int scriptBlock(const char* name);
bool scriptBlockPending(const char* name);
// Translate SCM styles 4..7 to available combo indices 0..3.
int readyFightStyle(int style);
int fightBlock(const char* clip);
void removeScriptBlock(const char* name);
void clearScriptBlocks();
bool hasClip(int block, const char* name);

// Uncached scene data. The caller owns the allocated storage for playback.
anim::Clip readSceneClip(int block, const char* name, void* (*allocate)(uint32_t));
struct Clip;
// Loads (if needed) and references a clip. nullptr when missing/out of RAM.
Clip* acquire(int block, const char* name);
void release(Clip* c);
// Loads and keeps one permanent reference (resident set).
bool pin(int block, const char* name);
anim::Clip entry(const Clip* c);
bool matches(anim::Clip clip,const char* name);

// Drops unreferenced clips until the cache fits `budget` bytes.
void trim(uint32_t budget);
uint32_t residentBytes();
int residentClips();

}
