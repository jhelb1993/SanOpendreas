#include "render/scriptsprites.h"

#include <stdio.h>
#include <math.h>
#include "assets/txdfile.h"
#include "game/scm_vm.h"
#include "platform/video.h"
#include "render/sprite2d.h"

namespace scriptsprites {

scm::SpriteCommands commands;
static constexpr unsigned Budget = 64 * 1024;
struct Slot {
	tex::Texture* texture;
	bool drawn, used, needed;
	uint8_t retry;
};
static Slot slots[scm::SpriteCommands::Slots];
static unsigned bytes;
static ds::TexHeader* staged;
static int pending;

static void discard() {
	mem::free(staged);
	staged = nullptr;
}

// The geometry submitted this tick still references its texture until the
// next frame swap. Retire a binding only after a draw-free frame.
static void drop(Slot& s) {
	bytes -= s.texture->vramBytes;
	tex::unload(s.texture);
	s.texture = nullptr;
}

void service() {
	if (!bytes && !commands.count && !staged && !commands.dirty) return;
	commands.dirty = false;
	int preload = -1;
	for (int i = 0; i < scm::SpriteCommands::Slots; ++i) {
		auto& s = slots[i];
		auto& b = commands.bindings[i];
		s.needed = false;
		if (s.retry) --s.retry;
		if (b.changed) {
			if (staged && pending == i) discard();
			if (!s.drawn) {
				if (s.texture) drop(s);
				b.changed = false;
				s.retry = 0;
			}
		}
		if (b.preload) {
			commands.dirty = true;
			if (!b.changed && !s.retry && preload < 0) preload = i;
		}
		s.used = s.drawn;
		s.drawn = false;
	}
	int next = -1;
	for (int i = 0; i < commands.count; ++i) {
		const int idx = commands.draws[i].slot - 1;
		if (idx < 0) continue;
		auto& s = slots[idx];
		s.needed = true;
		if (next < 0 && !s.texture && !s.retry && !commands.bindings[idx].changed)
			next = idx;
	}
	// LOAD_SPRITE warms idle slots, but must never evict an active HUD
	// texture. A visible DRAW_SPRITE always wins the next read.
	if (staged) return;
	const bool demand = next >= 0;
	if (!demand) next = preload;
	if (next < 0) return;
	auto& b = commands.bindings[next];
	b.preload = false;
	char path[48];
	snprintf(path, sizeof path, "game:/models/txd/%s.txd", b.dictionary);
	TxdFile file;
	if (file.open(path)) staged = file.stageSprite(b.name);
	if (!staged) { slots[next].retry = 60; return; }
	pending = next;
	const unsigned size = staged->texelBytes + 2 * staged->numColors + 16;
	if (!demand && bytes + size > Budget) { discard(); return; }
	for (auto& s : slots) {
		if (bytes + size <= Budget) break;
		if (s.texture && !s.needed && !s.used) drop(s);
	}
	if (bytes + size > Budget) { slots[next].retry = 12; discard(); }
}

void vblank() {
	if (!staged || !video::textureUploadWindow()) return;
	auto& s = slots[pending];
	if (!commands.bindings[pending].changed) {
		s.texture = tex::load(staged, tex::GROUP_GAME);
		if (s.texture) bytes += s.texture->vramBytes;
		else s.retry = 12;
	}
	discard();
}

static void layer(bool before) {
	for (int i = 0; i < commands.count; ++i) {
		auto& d = commands.draws[i];
		if (d.beforeFade != before) continue;
		const float w = d.width * .5f, h = d.height * .5f;
		const sprite::Rect r{d.x-w, d.y-h, d.x+w, d.y+h};
		// Keep malformed script floats out of the fixed-point vertex conversion.
		if (!(fabsf(r.left) < 2600 && fabsf(r.right) < 2600 &&
		      fabsf(r.top) < 2000 && fabsf(r.bottom) < 2000)) continue;
		const auto& c = d.colour;
		sprite::alpha(1 + (c.a - 1) * 30 / 254);
		if (!d.slot) sprite::rect(r, {c.r, c.g, c.b});
		else {
			auto& s = slots[d.slot-1];
			if (!s.texture || commands.bindings[d.slot-1].changed) {
				d.pending = !s.retry;
				continue;
			}
			d.pending = false;
			if (d.angle) sprite::drawRotated(s.texture,r,{c.r,c.g,c.b},d.angle);
			else sprite::draw(s.texture, r, {c.r, c.g, c.b});
			s.drawn = true;
		}
	}
}

void draw(const scm::Fade& fade, const scm::WorldRules& rules, bool crosshair) {
	const int darkness=rules.darkness;
	const auto vision=rules.presentation.vision;
	if (!commands.count && !fade.alpha && !darkness && !vision && !crosshair) return;
	video::setBlend(true);
	video::setManualSort(true);
	sprite::beginOverlay();
	if (vision) {
		sprite::alpha(6);
		sprite::rect({0,0,640,480},vision==scm::Presentation::Night ?
			sprite::RGBA(36,224,64) : sprite::RGBA(36,20,148));
	}
	if (darkness) {
		sprite::alpha(darkness);
		sprite::rect({0,0,640,480},{0,0,0});
	}
	if (crosshair) {
		sprite::alpha(31);
		sprite::rect({305,238,335,243},{0,0,0});
		sprite::rect({318,225,323,255},{0,0,0});
		sprite::rect({308,240,333,242.5f},{255,255,255});
		sprite::rect({320,228,322.5f,253},{255,255,255});
	}
	layer(true);
	if (fade.alpha) {
		sprite::alpha(fade.alpha);
		sprite::rect({0, 0, 640, 480}, {fade.r, fade.g, fade.b});
	}
	layer(false);
	sprite::endFrame();
}

}
