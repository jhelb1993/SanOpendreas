#pragma once

#include <nds/ndstypes.h>
#include <stdint.h>

// Packed GX display lists (GBATEK "DS 3D Geometry Commands"). Built once at
// load time, flushed from the D-cache once, then fed to the geometry FIFO by
// DMA every frame: zero CPU work per vertex. List format matches glCallList:
// word 0 = number of words that follow.
namespace gx {

enum : u8 {
	CMD_NOP = 0x00,
	CMD_MTX_RESTORE = 0x14,
	CMD_COLOR = 0x20,
	CMD_NORMAL = 0x21,
	CMD_TEXCOORD = 0x22,
	CMD_VTX_16 = 0x23,
	CMD_VTX_10 = 0x24,
	CMD_VTX_XY = 0x25,
	CMD_VTX_XZ = 0x26,
	CMD_VTX_YZ = 0x27,
	CMD_VTX_DIFF = 0x28,
	CMD_POLYGON_ATTR = 0x29,
	CMD_TEXIMAGE_PARAM = 0x2A,
	CMD_PLTT_BASE = 0x2B,
	CMD_DIF_AMB = 0x30,
	CMD_SPE_EMI = 0x31,
	CMD_BEGIN_VTXS = 0x40,
};

extern "C" void gxMultiply43(volatile s32* port, const s32* matrix);
extern "C" void gxAxisRotation(volatile s32* port, int axis, s32 sine, s32 cosine);

class ListBuilder;
extern "C" void gxCommand1(ListBuilder*, u8, u32);
extern "C" void gxCommand2(ListBuilder*, u8, u32, u32);
extern "C" void gxTexturedVertex(ListBuilder*, u32, u32, u32);

class ListBuilder {
public:
	ListBuilder(u32* buf, u32 capWords);
	void cmd(u8 id);
	void cmd(u8 id, u32 a) { gxCommand1(this, id, a); }
	void cmd(u8 id, u32 a, u32 b) { gxCommand2(this, id, a, b); }
	void texturedVertex(u32 uv, u32 xy, u32 z) { gxTexturedVertex(this, uv, xy, z); }
	// Finalizes the count word. Returns total words (incl. the count word),
	// or 0 if the buffer overflowed.
	u32 finish();
	// Words written so far (incl. the count word): right after cmd(id, a) the
	// parameter `a` sits at index words() - 1, so callers can patch it later.
	u32 words() const { return m_n; }

private:
	void open(u8 id, int params);
	u32* m_buf;
	u32 m_cap, m_n, m_hdr;
	int m_slot;
	bool m_overflow;
};

extern "C" uint64_t gxSkinEncode(u32*, u32, u32);
extern "C" void gxTexturedShort(ListBuilder*, u32, u32, u32);

// The DS retains the omitted coordinate of a short vertex. Restart with
// VTX_16 for each primitive and whenever the bone matrix changes.
struct SkinVertices {
	u32 previous[2] = {0, 65536};
	void reset() { previous[1] = 65536; }
	void emit(ListBuilder& dl, uint64_t pos, bool textured, u32 uv) {
		const u32 z = pos >> 32;
		const uint64_t encoded = gxSkinEncode(previous, (u32)pos, z);
		const u8 cmd = encoded >> 32;
		const u32 pair = (u32)encoded;
		if (cmd == CMD_VTX_16) {
			if (textured) dl.texturedVertex(uv, pair, z);
			else dl.cmd(cmd, pair, z);
		} else if (textured) gxTexturedShort(&dl, uv, pair, cmd);
		else dl.cmd(cmd, pair);
	}
};

// GX tracks the last object-space coordinates. The first vertex of
// each independent list must initialise all three, even after a DMA split.
extern "C" void gxLitVertex(u32* previous, u32 xy, u32 z, ListBuilder*, u32 uv, u32 shade,
                            unsigned textured, u32* lastColour);

struct VertexState {
	u32 previous[2] = {0, 65536};

	static u32 xy(s32 a, s32 b) { return (u16)a | ((u32)(u16)b << 16); }

	void emit(ListBuilder& dl, s32 a, s32 b, s32 c) {
		const auto encoded = gxSkinEncode(previous, xy(a,b), (u16)c);
		const u8 cmd = encoded >> 32;
		if (cmd == CMD_VTX_16) dl.cmd(cmd, (u32)encoded, (u16)c);
		else dl.cmd(cmd, (u32)encoded);
	}

	void emitPrelit(ListBuilder& dl, s32 a, s32 b, s32 c, bool textured, u32 uv, u32 colour, u32& last) {
		gxLitVertex(previous, xy(a,b), (u16)c, &dl, uv, colour, textured, &last);
	}

	void emitNormal(ListBuilder& dl, s32 a, s32 b, s32 c, bool textured, u32 uv, u32 normal) {
		gxLitVertex(previous, xy(a,b), (u16)c, &dl, uv, normal, textured, nullptr);
	}
};

struct ListBlock {
	ListBlock* next;
	u32* words() { return reinterpret_cast<u32*>(this + 1); }
	const u32* words() const { return reinterpret_cast<const u32*>(this + 1); }
};

// DMA a finished list into the geometry FIFO and wait for it to drain into
// the FIFO. The list must already be flushed from the D-cache (flushList).
void callList(const u32* list, const ListBlock* next = nullptr);
void flushList(const u32* list);

}
