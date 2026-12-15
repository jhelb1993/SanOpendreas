#include "render/gxlist.h"

#include <nds.h>
#include <stddef.h>

namespace gx {

ListBuilder::ListBuilder(u32* buf, u32 capWords)
	: m_buf(buf), m_cap(capWords), m_n(1), m_hdr(0), m_slot(4), m_overflow(false) {
	static_assert(offsetof(ListBuilder, m_buf) == 0 && offsetof(ListBuilder, m_cap) == 4 &&
	              offsetof(ListBuilder, m_n) == 8 && offsetof(ListBuilder, m_hdr) == 12 &&
	              offsetof(ListBuilder, m_slot) == 16 && offsetof(ListBuilder, m_overflow) == 20);
	static_assert(CMD_TEXCOORD == 0x22 && CMD_VTX_16 == 0x23 && CMD_DIF_AMB == 0x30 && CMD_NORMAL == 0x21);
	static_assert(CMD_VTX_XY == 0x25 && CMD_VTX_XZ == 0x26 && CMD_VTX_YZ == 0x27);
	static_assert(CMD_VTX_10 == 0x24 && CMD_VTX_DIFF == 0x28);
}

// Packed format: one word holds up to 4 command ids (unused slots = NOP),
// followed by the parameters of those commands in order.
void ListBuilder::open(u8 id, int params) {
	if (m_slot == 4) {
		if (m_n >= m_cap) { m_overflow = true; return; }
		m_hdr = m_n++;
		m_buf[m_hdr] = 0;
		m_slot = 0;
	}
	if (m_n + params > m_cap) { m_overflow = true; return; }
	m_buf[m_hdr] |= (u32)id << (8 * m_slot++);
}

void ListBuilder::cmd(u8 id) { open(id, 0); }

u32 ListBuilder::finish() {
	if (m_overflow) return 0;
	m_buf[0] = m_n - 1;
	return m_n;
}

void flushList(const u32* list) { DC_FlushRange(list, (list[0] + 1) * 4); }

extern "C" void gxSubmitLists(const u32*, const ListBlock*, volatile u32*, u32);

void callList(const u32* list, const ListBlock* next) {
	static_assert(sizeof(ListBlock) == 4 && offsetof(ListBlock, next) == 0);
	static_assert(DMA_BUSY == (1u << 31));
	gxSubmitLists(list, next, &DMA_SRC(0), DMA_FIFO);
}

}
