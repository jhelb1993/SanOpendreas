#pragma once

#include <stdint.h>
#include <string.h>
#include <math.h>

namespace scm {

// CSetPieces and CStuntJumpManager. Keep the stock tables in eighths of
// a metre so only the player's position needs converting during a scan.
struct WorldEvents {
	struct Piece {
		int16_t xy[12];
		// eSetPieceType. The eighth type also occurs in the stock MAIN.
		enum : uint8_t { AlleySlow=1, Block, Intercept, Officer, Officers, BlockPair, InterceptPair, AlleyMedium };
		uint8_t type, cooldown; // tenths of a second, occupies the former padding
		bool foot() const { return type==Officer || type==Officers; }
		int units() const { return type==Block || type==Intercept || type==Officer ? 1 : 2; }
		bool eligible(int stars,bool driving) const {
			if (stars<=0) return false;
			if (foot()) return true;
			if (type==AlleySlow || type==AlleyMedium) return !driving;
			return driving && stars>=2;
		}
		bool contains(int x, int y) const {
			return x >= xy[0] && y >= xy[1] && x <= xy[2] && y <= xy[3];
		}
	};
	struct Jump {
		int16_t xyz[15];
		int reward;
		bool contains(int offset, const int pos[3]) const {
			for (int a = 0; a < 3; ++a) {
				const int delta = pos[a] - xyz[offset+a];
				if (delta < -xyz[offset+3+a] || delta > xyz[offset+3+a]) return false;
			}
			return true;
		}
	};
	struct Brain {
		int16_t model;
		int16_t group;
		int id, priority;
		float radius;
		bool object, disabled;
	};
	struct Name { char key[17]; int id; bool attractor; };
	Piece pieces[216]{};
	Jump jumps[76]{};
	Brain brains[48]{};
	Name names[28]{};
	int pieceCount = 0, jumpCount = 0, brainCount = 0, nameCount = 0;
	bool indexed = false;
	uint8_t done[10]{};
	int jumping = -1, vehicle = -1;
	bool reached = false;
	uint32_t started = 0, nextPiece = 0, nextBrain = 0, pieceClock = 0;
	void agePieces(uint32_t now) {
		const uint32_t ticks=(now-pieceClock)/100;
		pieceClock+=ticks*100;
		for (int i=0;i<pieceCount;++i) {
			auto& t=pieces[i].cooldown;
			t=ticks>=t ? 0 : t-ticks;
		}
	}
	int brainThread = -1, owner = 0, script = -1;
	int pairThread = -1, pairOwner = 0;
	int parkingLevel=-1, customer=0;
	uint32_t nextParking=0, nextCustomer=0;
	bool object = false, borrowed = false;

	void reset() {
		pieceCount = indexed ? 209 : 0;
		pieceClock=0;
		for (int i=0;i<pieceCount;++i) pieces[i].cooldown=0;
		jumpCount = indexed ? 70 : 0;
		brainCount = indexed ? 40 : 0;
		nameCount = indexed ? 22 : 0;
		for (int i=0; i<brainCount; ++i) brains[i].disabled=false;
		if (!indexed) memset(done, 0, sizeof done);
		jumping = vehicle = brainThread = pairThread = -1;
		owner = pairOwner = 0;
		nextPiece = nextBrain = nextParking = nextCustomer = 0;
		parkingLevel=-1;
		customer=0;
	}
	static int fixed(float f) {
		if (!(f >= -4095 && f <= 4095)) return 0;
		return (int)(f*8 + (f < 0 ? -.5f : .5f));
	}
	bool add(bool stunt, int value, const float* coords) {
		int16_t q[15];
		for (int i = 0; i < (stunt ? 15 : 12); ++i) {
			if (!(fabsf(coords[i]) <= 4095)) return false;
			q[i] = fixed(coords[i]);
		}
		if (stunt) {
			if (value < 0) return false;
			for (int i = 0; i < jumpCount; ++i)
				if (!memcmp(jumps[i].xyz, q, sizeof q)) return true;
			if (jumpCount >= 76) return false;
			auto& j = jumps[jumpCount++];
			memcpy(j.xyz, q, sizeof q);
			j.reward = value;
		} else {
			if (value < 1 || value > 8) return false;
			for (int k = 0; k < 2; ++k) if (q[k] > q[k+2]) {
				const int16_t temp = q[k]; q[k] = q[k+2]; q[k+2] = temp;
			}
			for (int i = 0; i < pieceCount; ++i)
				if (pieces[i].type == value && !memcmp(pieces[i].xy,q,sizeof pieces[i].xy)) return true;
			if (pieceCount >= 216) return false;
			auto& p = pieces[pieceCount++];
			memcpy(p.xy,q,sizeof p.xy);
			p.type = value;
			p.cooldown=0;
		}
		return true;
	}
	int updateJump(int id, bool airborne, const int pos[3], uint32_t now) {
		if (jumping >= 0 && (id != vehicle || now-started > 15000)) {
			jumping = -1;
			return 0;
		}
		if (id < 0) return 0;
		if (jumping < 0 && airborne) {
			for (int i = 0; i < jumpCount; ++i) {
				if ((done[i/8] & (1u << (i%8))) || !jumps[i].contains(0,pos)) continue;
				jumping = i; vehicle = id; started = now; reached = false;
				break;
			}
		}
		if (jumping < 0) return 0;
		const int i = jumping;
		reached |= jumps[i].contains(6,pos);
		if (airborne) return 0;
		jumping = -1;
		if (!reached) return 0;
		done[i/8] |= 1u << (i%8);
		return jumps[i].reward;
	}
	void registerName(int id, const char* key, bool attractor) {
		if (id < 0 || !key[0]) return;
		int i = 0;
		while (i < nameCount && (names[i].attractor != attractor || strncmp(names[i].key,key,16))) ++i;
		if (i == 28) return;
		if (i == nameCount) ++nameCount;
		auto& n = names[i];
		n.id = id; n.attractor = attractor;
		int k = 0;
		for (; k < 16 && key[k]; ++k) n.key[k] = key[k];
		n.key[k] = 0;
	}
	int named(const char* key, bool attractor) const {
		for (int i = 0; i < nameCount; ++i)
			if (names[i].attractor == attractor && !strcmp(names[i].key,key)) return names[i].id;
		return -1;
	}
	// CStreaming object brains for the static placements we can safely run.
	const Brain* shop(int model, float distance2) const {
		if (model>-14 || model<-23) return nullptr;
		const int id=model<=-21 ? 9 : 8;
		for (int i=0;i<brainCount;++i) {
			const auto& b=brains[i];
			if (b.object && !b.disabled && b.model==model && b.id==id && distance2<=b.radius*b.radius)
				return &b;
		}
		return nullptr;
	}
	void allocate(int id, int model, int priority, bool obj, float radius, int group) {
		if (id < 0 || model < -32768 || model > 32767 || !(radius > 0) || !isfinite(radius)) return;
		int i = 0;
		while (i < brainCount && (brains[i].object != obj || brains[i].model != model || brains[i].id != id)) ++i;
		if (i == 48) return;
		if (i == brainCount) ++brainCount;
		bool disabled=false;
		if (obj) for (int j=0;j<brainCount;++j)
			if (brains[j].object && brains[j].group==group && brains[j].disabled) disabled=true;
		brains[i] = {(int16_t)model,(int16_t)group,id,priority,radius,obj,disabled};
	}
};
}
