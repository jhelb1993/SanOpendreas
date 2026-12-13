#pragma once

#include <nds/ndstypes.h>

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
	CMD_VTX_XY = 0x25,
	CMD_VTX_XZ = 0x26,
	CMD_VTX_YZ = 0x27,
	CMD_POLYGON_ATTR = 0x29,
	CMD_TEXIMAGE_PARAM = 0x2A,
	CMD_PLTT_BASE = 0x2B,
	CMD_DIF_AMB = 0x30,
	CMD_SPE_EMI = 0x31,
	CMD_BEGIN_VTXS = 0x40,
};

class ListBuilder {
public:
	ListBuilder(u32* buf, u32 capWords);
	void cmd(u8 id);
	void cmd(u8 id, u32 a);
	void cmd(u8 id, u32 a, u32 b);
	// Common skinned vertex pair. Keep the command stream identical even
	// when the texture coordinate fills the last slot of a command word.
	void texturedVertex(u32 uv, u32 xy, u32 z) {
		if (m_overflow || m_n + 3u + (m_slot >= 3) > m_cap) {
			m_overflow = true;
			return;
		}
		if (m_slot == 3) {
			m_buf[m_hdr] |= (u32)CMD_TEXCOORD << 24;
			m_buf[m_n++] = uv;
			m_hdr = m_n++;
			m_buf[m_hdr] = CMD_VTX_16;
			m_slot = 1;
		} else {
			constexpr u32 pair = CMD_TEXCOORD | (CMD_VTX_16 << 8);
			if (m_slot == 4) {
				m_hdr = m_n++;
				m_buf[m_hdr] = pair;
				m_slot = 2;
			} else {
				m_buf[m_hdr] |= pair << (8 * m_slot);
				m_slot += 2;
			}
			m_buf[m_n++] = uv;
		}
		m_buf[m_n++] = xy;
		m_buf[m_n++] = z;
	}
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

// GX tracks the last object-space coordinates. The first vertex of
// each independent list must initialise all three, even after a DMA split.
struct VertexState {
	s32 x = 0, y = 0, z = 0;
	bool valid = false;

	void emit(ListBuilder& dl, s32 a, s32 b, s32 c) {
		const u32 xy = (u16)a | ((u32)(u16)b << 16);
		if (valid && c == z) dl.cmd(CMD_VTX_XY, xy);
		else if (valid && b == y) dl.cmd(CMD_VTX_XZ, (u16)a | ((u32)(u16)c << 16));
		else if (valid && a == x) dl.cmd(CMD_VTX_YZ, (u16)b | ((u32)(u16)c << 16));
		else dl.cmd(CMD_VTX_16, xy, (u16)c);
		x = a;
		y = b;
		z = c;
		valid = true;
	}
};

// DMA a finished list into the geometry FIFO and wait for it to drain into
// the FIFO. The list must already be flushed from the D-cache (flushList).
void callList(const u32* list);
void flushList(const u32* list);

}
