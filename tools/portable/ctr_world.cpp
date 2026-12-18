// Convert the Vita world cache on the host. All texture filtering and PICA
// tiling happen here, leaving only a direct read on the 3DS.
#include "platform/3ds/pack.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>
#include <vector>
#include <zlib.h>

namespace {
void check(bool ok, const char *why) {
    if (!ok) {
        fprintf(stderr, "ctr_world: %s\n", why);
        exit(1);
    }
}
template <typename T> unsigned bytes(const std::vector<T> &v) { return v.size() * sizeof(T); }
template <typename T> uint32_t checksum(uint32_t crc, const std::vector<T> &v) {
    return crc32(crc, reinterpret_cast<const Bytef *>(v.data()), bytes(v));
}
CtrBounds bounds(const unsigned char *p, unsigned size) {
    float lo[3] = {INFINITY, INFINITY, INFINITY}, hi[3] = {-INFINITY, -INFINITY, -INFINITY};
    unsigned off = 0;
    while (off < size) {
        pc_geometry g;
        check(size - off >= sizeof g, "short geometry");
        memcpy(&g, p + off, sizeof g);
        off += sizeof g;
        check(g.vertices && g.vertices <= (size - off) / sizeof(pc_vertex), "bad vertex count");
        for (unsigned i = 0; i < g.vertices; i++) {
            pc_vertex v;
            memcpy(&v, p + off, sizeof v);
            off += sizeof v;
            for (int j = 0; j < 3; j++) {
                check(std::isfinite(v.xyz[j]), "bad vertex");
                lo[j] = std::min(lo[j], v.xyz[j]);
                hi[j] = std::max(hi[j], v.xyz[j]);
            }
        }
        for (unsigned i = 0; i < g.batches; i++) {
            pc_batch b;
            check(size - off >= sizeof b, "short batch");
            memcpy(&b, p + off, sizeof b);
            off += sizeof b;
            check(b.count && b.count % 3 == 0 && b.count <= (size - off) / 2, "bad index count");
            off += (b.count * 2 + 3) & ~3u;
            check(off <= size, "short indices");
        }
    }
    float r = 0;
    for (int i = 0; i < 3; i++) {
        float d = hi[i] - lo[i];
        r += d * d;
    }
    return {(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2, sqrtf(r) / 2};
}
void tile(vw_record &rec, const unsigned char *src, unsigned char *dst, unsigned limit) {
    unsigned w = rec.width, h = rec.height;
    check(ctrDimension(w) && ctrDimension(h) && rec.size == w * h * 2, "bad texture");
    unsigned sx = w > limit ? 2 : 1, sy = h > limit ? 2 : 1;
    w /= sx;
    h /= sy;
    constexpr unsigned spread[] = {0, 1, 4, 5, 16, 17, 20, 21};
    for (unsigned y = 0; y < h; y++)
        for (unsigned x = 0; x < w; x++) {
            // Alpha-weight RGB so transparent borders don't darken leaves and fences.
            unsigned a = 0, r = 0, g = 0, b = 0;
            for (unsigned j = 0; j < sy; j++)
                for (unsigned i = 0; i < sx; i++) {
                    unsigned k = 2 * ((y * sy + j) * rec.width + x * sx + i);
                    unsigned v = src[k] | (src[k + 1] << 8), alpha = v & 15;
                    a += alpha;
                    r += (v >> 12) * alpha;
                    g += ((v >> 8) & 15) * alpha;
                    b += ((v >> 4) & 15) * alpha;
                }
            unsigned n = sx * sy;
            unsigned pixel = a ? (((r + a / 2) / a) << 12) | (((g + a / 2) / a) << 8) |
                                     (((b + a / 2) / a) << 4) | ((a + n / 2) / n)
                               : 0;
            if (n == 1) {
                unsigned k = 2 * (y * w + x);
                pixel = src[k] | (src[k + 1] << 8);
            }
            unsigned t = 2 * (((y / 8) * (w / 8) + x / 8) * 64 + spread[x % 8] + 2 * spread[y % 8]);
            dst[t] = pixel;
            dst[t + 1] = pixel >> 8;
        }
    rec.width = w;
    rec.height = h;
    rec.size = 2 * w * h;
}
} // namespace
int main(int argc, char **argv) {
    check(argc == 4 && (!strcmp(argv[3], "64") || !strcmp(argv[3], "128")),
          "usage: ctr_world input.vw output.tmp 64|128");
    FILE *in = fopen(argv[1], "rb");
    vw_header h;
    check(in && fread(&h, sizeof h, 1, in) == 1 && h.magic == VW_MAGIC && h.records &&
              h.records < VW_LIMIT && h.places && h.places <= VW_PLACES,
          "invalid world header");
    std::vector<vw_record> records(h.records);
    std::vector<vw_place> places(h.places);
    std::vector<CtrBounds> spheres(h.records);
    static vw_catalog catalog;
    check(!fseek(in, h.directory, SEEK_SET) &&
              fread(records.data(), 1, bytes(records), in) == bytes(records) &&
              fread(places.data(), 1, bytes(places), in) == bytes(places) &&
              fread(&catalog,sizeof catalog,1,in)==1 &&
              crc32(checksum(checksum(0, records), places),(Bytef*)&catalog,sizeof catalog)==h.checksum,
          "invalid directory");
    FILE *out = fopen(argv[2], "w+bx");
    check(out && fwrite(&h, sizeof h, 1, out) == 1, "cannot create temporary output");
    std::vector<unsigned char> compressed(VW_MAX + 65536), data(VW_MAX), tiled(VW_SIDE * VW_SIDE * 2),
        compare(tiled.size());
    std::unordered_multimap<unsigned, unsigned> known;
    unsigned textureBytes = 0, shared = 0;
    for (unsigned i = 0; i < h.records; i++) {
        auto &r = records[i];
        uLongf n = r.size;
        check(n && n <= data.size() && r.compressed <= compressed.size() && r.offset >= sizeof h &&
                  uint64_t(r.offset) + r.compressed <= h.directory && !fseek(in, r.offset, SEEK_SET) &&
                  fread(compressed.data(), 1, r.compressed, in) == r.compressed &&
                  uncompress(data.data(), &n, compressed.data(), r.compressed) == Z_OK && n == r.size,
              "bad record");
        auto payload = data.data();
        long pos = ftell(out);
        check(pos >= 0 && uint64_t(pos) + n <= UINT32_MAX, "pack too large");
        r.offset = pos;
        if (r.width || r.height) {
            tile(r, data.data(), tiled.data(), atoi(argv[3]));
            payload = tiled.data();
            unsigned hash = crc32(0, payload, r.size);
            auto range = known.equal_range(hash);
            for (auto it = range.first; it != range.second; it++) {
                const auto &prev = records[it->second];
                if (prev.width != r.width || prev.height != r.height)
                    continue;
                check(!fseek(out, prev.offset, SEEK_SET) &&
                          fread(compare.data(), 1, r.size, out) == r.size && !fseek(out, pos, SEEK_SET),
                      "dedup read");
                if (!memcmp(payload, compare.data(), r.size)) {
                    r = prev;
                    shared++;
                    break;
                }
            }
            if (r.offset != pos)
                continue;
            known.emplace(hash, i);
            textureBytes += r.size;
        } else
            spheres[i] = bounds(payload, r.size);
        r.compressed = r.size;
        check(fwrite(payload, 1, r.size, out) == r.size, "write payload");
    }
    h.magic = CTR_WORLD_MAGIC;
    h.directory = ftell(out);
    h.checksum = checksum(checksum(checksum(0, records), places), spheres);
    h.checksum=crc32(h.checksum,(Bytef*)&catalog,sizeof catalog);
    check(fwrite(records.data(), 1, bytes(records), out) == bytes(records) &&
              fwrite(places.data(), 1, bytes(places), out) == bytes(places) &&
              fwrite(spheres.data(), 1, bytes(spheres), out) == bytes(spheres) &&
              fwrite(&catalog,sizeof catalog,1,out)==1 &&
              !fseek(out, 0, SEEK_SET) && fwrite(&h, sizeof h, 1, out) == 1 && !fclose(out),
          "write directory");
    fclose(in);
    printf("CTR %s: %u unique textures, %u duplicates, %u texture bytes, %u total bytes\n", argv[3],
           unsigned(known.size()), shared, textureBytes,
           h.directory + bytes(records) + bytes(places) + bytes(spheres) + unsigned(sizeof catalog));
}
