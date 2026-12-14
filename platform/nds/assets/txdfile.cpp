#include "assets/txdfile.h"

#include <string.h>
#include <strings.h>

bool TxdFile::open(const char* path) {
	close();
	m_file = fopen(path, "rb");
	if (!m_file) return false;
	ds::TxdHeader th;
	if (fread(&th, sizeof th, 1, m_file) != 1 || th.magic != DS_FOURCC('D', 'T', 'X', 'D')) {
		close();
		return false;
	}
	m_dir = (ds::TxdEntry*)mem::alloc(th.count * sizeof(ds::TxdEntry), mem::TAG_TEXTURE);
	if (!m_dir || fread(m_dir, sizeof(ds::TxdEntry), th.count, m_file) != th.count) {
		close();
		return false;
	}
	m_count = th.count;
	return true;
}

void TxdFile::close() {
	if (m_file) fclose(m_file);
	mem::free(m_dir);
	m_file = nullptr;
	m_dir = nullptr;
	m_count = 0;
}

const ds::TexHeader* TxdFile::load(const char* name, mem::Scratch& scratch) const {
	for (int i = 0; i < m_count; i++) {
		if (name && strcmp(m_dir[i].name, name)) continue;
		void* buf = scratch.alloc(m_dir[i].size);
		if (!buf || fseek(m_file, m_dir[i].offset, SEEK_SET) != 0 ||
		    fread(buf, 1, m_dir[i].size, m_file) != m_dir[i].size)
			return nullptr;
		const ds::TexHeader* h = (const ds::TexHeader*)buf;
		return h->magic == DS_FOURCC('D', 'T', 'E', 'X') ? h : nullptr;
	}
	return nullptr;
}

ds::TexHeader* TxdFile::stageSprite(const char* name) const {
	for (int i = 0; i < m_count; ++i) {
		const auto& e = m_dir[i];
		if (strncasecmp(e.name, name, sizeof e.name)) continue;
		if (e.size < sizeof(ds::TexHeader) || e.size > 32 * 1024 + 528) return nullptr;
		auto* h = (ds::TexHeader*)mem::alloc(e.size, mem::TAG_TEXTURE);
		if (!h) return nullptr;
		if (!fseek(m_file, e.offset, SEEK_SET) && fread(h, e.size, 1, m_file) == 1 &&
		    h->magic == DS_FOURCC('D', 'T', 'E', 'X') && h->numColors <= 256 &&
		    h->texelBytes <= 32768 && sizeof(*h) + ((h->texelBytes + 3) & ~3u) + 2*h->numColors <= e.size) {
			const unsigned bits[] = {0, 8, 2, 4, 8, 0, 8, 16};
			auto valid = [](unsigned n) { return n >= 8 && n <= 1024 && !(n & (n-1)); };
			if (valid(h->width) && valid(h->height) && h->format < 8 && bits[h->format] &&
			    h->texelBytes == h->width * h->height * bits[h->format] / 8) return h;
		}
		mem::free(h);
		return nullptr;
	}
	return nullptr;
}
