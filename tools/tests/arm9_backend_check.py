"""Run linked DS routines against scalar oracles. Requires Python unicorn 2.1+."""
import os
import random
import struct
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM
from unicorn import arm_const as arm

elf = Path(sys.argv[1] if len(sys.argv) > 1 else "build/tmp/ds-rom/sanopendreas.elf")
prefix = Path(os.getenv("WONDERFUL_TOOLCHAIN", "/opt/wonderful")) / "toolchain/gcc-arm-none-eabi/bin"
cpu = Uc(UC_ARCH_ARM, UC_MODE_ARM)
cpu.ctl_set_cpu_model(arm.UC_CPU_ARM_946)
symbols = {}
for line in subprocess.check_output([prefix / "arm-none-eabi-nm", elf], text=True).splitlines():
    parts = line.split()
    if len(parts) == 3 and parts[1] == "T":
        symbols[parts[2]] = int(parts[0], 16)
cpu.mem_map(0x1ff0000, 0x410000)
with TemporaryDirectory() as work:
    for section in (".text", ".itcm", ".rodata"):
        raw = Path(work) / section
        subprocess.run([prefix / "arm-none-eabi-objcopy", "-O", "binary", "-j", section, elf, raw], check=True)
        table = subprocess.check_output([prefix / "arm-none-eabi-size", "-A", elf], text=True)
        address = next(int(row.split()[2]) for row in table.splitlines() if row.startswith(section + " "))
        cpu.mem_write(address, raw.read_bytes())

cpu.mem_map(0x100000, 0x100000)
A, B, C, D, E, SP, END = range(0x100000, 0x1e0000, 0x20000)
rng = random.Random(946)
calls = set()


def pack(fmt, *args):
    return struct.pack("<" + fmt, *args)


def put(address, fmt, *args):
    cpu.mem_write(address, pack(fmt, *args))


def call(name, *args):
    calls.add(name)
    for i, value in enumerate(args[:4]):
        cpu.reg_write(arm.UC_ARM_REG_R0 + i, value & 0xffffffff)
    for i in range(4, 12):
        cpu.reg_write(arm.UC_ARM_REG_R0 + i, 0xcafe0000 + i)
    cpu.reg_write(arm.UC_ARM_REG_SP, SP)
    cpu.reg_write(arm.UC_ARM_REG_LR, END)
    for i, value in enumerate(args[4:]):
        put(SP + 4*i, "I", value & 0xffffffff)
    cpu.emu_start(symbols[name], END, count=2000000)
    assert cpu.reg_read(arm.UC_ARM_REG_PC) == END, name
    assert cpu.reg_read(arm.UC_ARM_REG_SP) == SP, name
    for i in range(4, 12):
        assert cpu.reg_read(arm.UC_ARM_REG_R0 + i) == 0xcafe0000 + i, name
    return cpu.reg_read(arm.UC_ARM_REG_R0)


def blend(dst, src, a):
    if a == 0 or a == 255:
        return src if a else dst
    return 32768 | sum(((((dst >> k & 31)*(256-a) + (src >> k & 31)*a) >> 8) << k)
                       for k in (0, 5, 10))


def pixels():
    for width in (1, 2, 3, 4, 7, 8, 9, 15, 16, 31, 46, 127, 255, 256):
        for start in (0, 1):
            if start + width > 256:
                continue
            old = [rng.randrange(65536) for _ in range(768)]
            src = [rng.randrange(65536) for _ in range(512)]
            alpha = bytes([0, 255, 1, 254] + [rng.randrange(256) for _ in range(764)])
            put(B, "512H", *src)
            cpu.mem_write(C, alpha)
            for name, params in (("hudFill16", (width, 3, 0xfa23)),
                                 ("hudBlend16", (width, 3, 0xfa23, 211)),
                                 ("hudMask16", (C, width, 3, 256, 0xfa23, 255)),
                                 ("hudBlit16", (B, C, width)),
                                 ("hudScale16", (B, C, width, 131072, 71234))):
                put(A, "768H", *old)
                call(name, A + start * 2, *params)
                ref = old.copy()
                for i in range(3 if name in ("hudFill16", "hudBlend16", "hudMask16") else 1):
                    for x in range(width):
                        j = 256*i + x
                        k = (131072 + 71234*x) >> 16 if name == "hudScale16" else j
                        a = {"hudFill16": 255, "hudBlend16": 211, "hudMask16": alpha[k]*255 >> 8}.get(name, alpha[k])
                        c = src[k] if name in ("hudBlit16", "hudScale16") else 0xfa23
                        ref[j+start] = blend(old[j+start], c, a)
                assert cpu.mem_read(A, 1536) == pack("768H", *ref), (name, start, width)


def fonts():
    data = Path("nitrofs/models/fonts.txd").read_bytes()
    for entry in range(2):
        offset, = struct.unpack_from("<I", data, 40 + entry*40)
        tex = data[offset+16:offset+16+65536]
        color, = struct.unpack_from("<H", data, offset+16+65536)
        lum = sum(color >> k & 31 for k in (0, 5, 10)) // 3
        lut = bytes((i*255//7)*lum//31 for i in range(8))
        cpu.mem_write(A, tex)
        cpu.mem_write(B, lut)
        call("hudPackFont", C, A, 8192)
        assert cpu.mem_read(C, 32768) == bytes((a >> 5) | ((b >> 5) << 4) for a,b in zip(tex[::2], tex[1::2]))
        for glyph in range(208):
            x, y = glyph%16 * 16, glyph//16 * 20
            for w,h,edge in ((16,20,1), (13,14,2), (23,11,3)):
                exact = w == 16 and y + h <= 256
                sx = x if exact else x + 1
                dx = 65536 if exact else (15 << 16)//w
                dy = 65536 if exact else (min(19,256-y) << 16)//h
                call("hudSampleFont", D, C+y*128, B, w, h, sx, dx, dy)
                ref = bytes(lut[tex[(y+(j*dy >> 16))*256+sx+(i*dx >> 16)] >> 5] for j in range(h) for i in range(w))
                assert cpu.mem_read(D, w*h) == ref, (entry, glyph)
                if glyph % 17:
                    continue
                call("hudDilate", E, D, w, h, edge)
                sw, sh = w+2*edge, h+2*edge
                stamp = bytearray(sw*sh)
                for j in range(h):
                    for i in range(w):
                        for yy in range(j,j+2*edge+1):
                            for xx in range(i,i+2*edge+1):
                                k = yy*sw+xx
                                stamp[k] = max(stamp[k],ref[j*w+i])
                assert cpu.mem_read(E, sw*sh) == stamp, (glyph, w, h, edge)


def textures():
    pal = [rng.randrange(32768) for _ in range(256)]
    put(A, "256H", *pal)
    for blocks in range(1, 33):
        cpu.mem_write(B, bytes(512))
        call("opaquePaletteBlocks", B, A, blocks)
        count = blocks * 8
        assert cpu.mem_read(B, 512) == pack("256H", *([c|32768 for c in pal[:count]] + [0]*(256-count)))
    for fmt,bits,abits in (("Pal4",2,0), ("Pal16",4,0), ("Pal256",8,0), ("A3I5",5,3), ("A5I3",3,5), ("Direct",16,0)):
        data = bytes(range(256)) * 2
        cpu.mem_write(B,data)
        pixels = int.from_bytes(data,"little")
        n = len(data)*8//(bits+abits)
        for zero in (0,255):
            cols, alpha = [], []
            for i in range(n):
                x = pixels >> (i*(bits+abits))
                ix = x & ((1<<bits)-1)
                cols.append((ix if bits == 16 else pal[ix]) | 32768)
                if abits:
                    alpha.append((x >> bits & ((1<<abits)-1))*255//((1<<abits)-1))
                elif bits == 16:
                    alpha.append(255 if ix & 32768 else 0)
                else:
                    alpha.append(255 if ix else zero)
            for dst in (D,0):
                cpu.mem_write(C, bytes(2*n))
                call("decode"+fmt, C, dst, B, A, n, zero)
                assert cpu.mem_read(C, 2*n) == pack(str(n)+"H", *cols), fmt
                assert not dst or cpu.mem_read(D,n) == bytes(alpha), fmt


def world():
    def vec(n, limit=32768):
        return [rng.randrange(-limit,limit) for _ in range(n)]

    def rotate(x, r):
        return [sum(x[k]*r[3*k+c] for k in range(3)) >> 12 for c in range(3)]

    for i in range(512):
        m, r, t = vec(12), vec(9), vec(3)
        put(A, "12i", *m)
        put(B, "9h", *r)
        put(C, "3i", *t)
        call("worldCompose", A, B, C)
        rows = sum((rotate(m[j:j+3],r) for j in range(0,12,3)), [])
        assert cpu.mem_read(A,48) == pack("12i", *(a+b for a,b in zip(rows,[0]*9+t)))
        pos, exp = vec(3), i%17-6
        put(A+2, "3h", *pos)
        put(B+9, "b", exp)
        put(B+12, "3i", *t)
        put(C, "12i", *m)
        call("worldPosition", A+2, B, C, D, i%2)
        xyz = [(p << exp if exp>=0 else p >> -exp)+o for p,o in zip(pos,t)]
        if not i%2:
            xyz = rotate(xyz,m)
        assert cpu.mem_read(D,12) == pack("3i", *(a+b for a,b in zip(xyz,m[9:])))
        uv, ids = vec(24), rng.sample(range(12),3)
        su, sv = 1 << (11+i%20), 1 << (30-i%20)
        put(A, "24h", *uv)
        put(B, "3i", *ids)
        low = call("worldTriangleUV", A, B, su, sv, C, D)
        assert low == min(uv[j*2]*su >> 16 for j in ids) & 0xffffffff
        assert cpu.reg_read(arm.UC_ARM_REG_R1) == min(uv[j*2+1]*sv >> 16 for j in ids) & 0xffffffff
        for k,(scale,out) in enumerate(((su,C),(sv,D))):
            assert cpu.mem_read(out,12) == pack("3i", *(uv[j*2+k]*scale >> 16 for j in ids))
        axes, delta, radius = vec(12,4097), vec(3,24576), rng.randrange(16384)
        limits = [rng.randrange(1000,8000) for _ in range(4)]
        put(A+12, "12h", *axes)
        put(A+44, "4h", *limits)
        z,x,y = [sum(v*w for v,w in zip(delta,axes[j:j+3])) >> 12 for j in (0,4,8)]
        ok = z > -radius and all(abs(v) <= (z*limits[j] >> 12)+(radius*limits[j+2] >> 12) for j,v in enumerate((x,y)))
        assert call("worldInFrustum", A, *delta, radius) == ok, i


def sound():
    steps = sorted(rng.sample(range(8, 32767), 87))
    steps = [7] + steps + [32767]
    delta = [-1]*4 + [2, 4, 6, 8]
    put(D, "89h", *steps)
    put(E, "8b", *delta)
    for hi in (0, 1):
        for n in (0, 1, 2, 7, 128, 4095):
            raw = rng.randbytes((n + hi + 1)//2 + 1)
            cpu.mem_write(B, raw)
            pred, idx = (32767, 88) if hi else (-32767, 0)
            put(C, "ii", pred, idx)
            call("audioDecodeIma", A, B, n, hi, C, D, E)
            samples = []
            for i in range(hi, hi+n):
                code = raw[i//2] >> (4*(i % 2)) & 15
                step = steps[idx]
                diff = (step >> 3) + sum(step >> j for j in range(3) if code & (4 >> j))
                pred = max(-32767, min(32767, pred + (-diff if code & 8 else diff)))
                idx = max(0, min(88, idx + delta[code & 7]))
                samples.append(pred)
            assert cpu.mem_read(A, 2*n) == pack(f"{n}h", *samples)
            assert cpu.mem_read(C, 8) == pack("ii", pred, idx)
            initial = (32767, 88) if hi else (-32767, 0)
            put(C, "ii", *initial)
            call("audioDecodeIma", 0, B, n, hi, C, D, E)
            assert cpu.mem_read(C, 8) == pack("ii", pred, idx)


def sound_channels():
    for k in range(512):
        ids, scores = [], []
        count = k % 33
        for i in range(count):
            slot = A + 84*i
            vol = rng.choice([-60., -60.01, -59.99, -100., -3., -0., 0., 12., rng.uniform(-150, 24)])
            vol = struct.unpack("<f", pack("f", vol))[0]
            flags = rng.getrandbits(16)
            channel = rng.choice([-1, -1, rng.randrange(14)])
            active = rng.randrange(2) if k % 3 else 1
            loop, started, delay = rng.randrange(2), rng.randrange(2), int(rng.randrange(7) == 0)
            if k % 7 == 0:
                active, delay, loop, flags, vol = 1, 0, 1, 2, -3.
            put(slot+32, "H", flags)
            put(slot+36, "B", delay)
            put(slot+52, "f", vol)
            put(slot+74, "bBBB", channel, active, loop, started)
            if not active or delay or (channel < 0 and (vol <= -60 or (started and not loop))):
                continue
            ids.append(i)
            score = int(vol*16) + (48 if channel >= 0 else 0)
            if channel >= 0 and not flags & 2:
                score += 16000
            scores.append(score + (8000 if flags & 16 else 0))
        n = call("audioCandidates", A, count, B, C)
        assert n == len(ids)
        assert cpu.mem_read(B, n) == bytes(ids)
        assert cpu.mem_read(C, n*4) == pack(f"{n}i", *scores)
        keep = min(n, rng.choice([0, 1, 12, 14]))
        for i in range(keep):
            j = max(range(i, n), key=scores.__getitem__)
            ids[i], ids[j] = ids[j], ids[i]
            scores[i], scores[j] = scores[j], scores[i]
        assert call("audioSelect", B, C, n, keep) == sum(1 << i for i in ids[:keep])
        assert cpu.mem_read(B, n) == bytes(ids)
        assert cpu.mem_read(C, n*4) == pack(f"{n}i", *scores)


def images():
    for w in (1, 7, 32, 128, 168, 255, 256, 511, 1024):
        rgb = [rng.randrange(65536) for _ in range(w)]
        put(B, f"{w}H", *rgb)
        call("menuRgbRow", A, B, 256, w << 8)
        assert cpu.mem_read(A, 512) == pack("256H", *(rgb[i*w//256] for i in range(256)))
        indices = rng.randbytes(w)
        cpu.mem_write(C, indices)
        colors = min(220, w)
        call("menuMapRow", A, C, 168, ((w << 16)+167)//168, B, colors)
        result = [32768 | (rgb[j] if j < colors else 0) for j in (indices[x*w//168] for x in range(168))]
        assert cpu.mem_read(A, 336) == pack("168H", *result)
        mask = bytes(v & 1 for v in indices)
        cpu.mem_write(C, mask)
        for width in (w, 17, 128, 257):
            base = [rng.randrange(65536) for _ in range(width)]
            put(A, f"{width}H", *base)
            if width == w:
                call("outfitRow", A, B, C, width)
            else:
                call("outfitScaledRow", A, B, C, width, w)
            result = [32768 | (rgb[x*w//width] if mask[x*w//width] else base[x]) for x in range(width)]
            assert cpu.mem_read(A, 2*width) == pack(f"{width}H", *result)
    for t in range(257):
        a, b = rng.randbytes(48), rng.randbytes(48)
        cpu.mem_write(A, a)
        cpu.mem_write(B, b)
        call("timeBlendColours", A, A, B, t)
        assert cpu.mem_read(A, 48) == bytes(x + ((y-x)*t >> 8) for x, y in zip(a, b))


def poses():
    for _ in range(256):
        w = rng.randrange(1, 4096)
        v = 4096-w
        a, b = [[rng.randint(-4096, 4096) for _ in range(4)] +
                [rng.randint(-20000000, 20000000) for _ in range(3)] for _ in range(2)]
        put(A, "7i", *a)
        put(B, "7i", *b)
        sign = -1 if sum(x*y for x, y in zip(a[:4], b[:4])) < 0 else 1
        call("animBlendPair", C, A, B, w)
        result = [(x*w >> 12) + (sign*y*v >> 12) if i < 4 else (x*w+y*v) >> 12
                  for i, (x, y) in enumerate(zip(a, b))]
        assert cpu.mem_read(C, 28) == pack("7i", *result)
        call("animOverlay", A, B, w)
        result = [x + ((sign*y-x)*w >> 12) for x, y in zip(a[:4], b[:4])]
        assert cpu.mem_read(A, 28) == pack("7i", *result, *a[4:])
        shift = rng.randint(2, 6)
        put(A+2, "3h", *a[:3])
        put(B+2, "3h", *b[:3])
        call("animTransKeys", C, A+2, B+2, w, shift)
        result = [(x << shift) + (((y-x)*w << shift) >> 12) for x, y in zip(a[:3], b[:3])]
        assert cpu.mem_read(C, 12) == pack("3i", *result)
    scale = [4096, 2048, 5000, 0, 4096]
    mats = [rng.randint(-20000000, 20000000) for _ in range(60)]
    put(A, "60i", *mats)
    put(B, "5i", *scale)
    call("animScaleBones", A, B, len(scale))
    expected = [x*scale[i//12] >> 12 if i % 12 < 9 else x for i, x in enumerate(mats)]
    assert cpu.mem_read(A, 240) == pack("60i", *expected)


def skin():
    from unicorn import UC_HOOK_MEM_WRITE
    nodes = [2, 5, 1, 8, 0]
    remap = list(reversed(range(16)))
    cpu.mem_write(C, bytes(nodes))
    cpu.mem_write(D, bytes(remap))
    put(A, "192I", *range(192))
    put(B, "192I", *range(200, 392))
    port = E + 64
    writes = []

    def record(cpu, access, address, size, value, data):
        writes.append((address-port, size, value))

    hook = cpu.hook_add(UC_HOOK_MEM_WRITE, record, begin=E, end=E+256)
    for name in ("gxSkinParts", "gxSkinPeds", "gxRemapPeds"):
        writes.clear()
        call(name, A, B, C, 0, port, D)
        assert not writes
        call(name, A, B, C, len(nodes), port, D)
        expected = []
        for k, node in enumerate(nodes):
            world = remap[node] if name == "gxRemapPeds" else node
            inv = k if name == "gxSkinParts" else node
            expected.append((-20, 4, 14 if name == "gxSkinParts" else 6))
            for base in (world*12, 200 + inv*12):
                expected.extend((0, 4, base+i) for i in range(12))
            expected.append((-24, 4, 30-k))
        assert writes == expected, name
        if name in ("gxSkinPeds", "gxRemapPeds"):
            writes.clear()
            put(C+512, "I", 0)
            for j in range(2):
                put(C+128+32*j, "IB5B20xH", C+512, len(nodes), *nodes, 14+j)
            assert call("gxSubmitPedSegments", C+128, 2, A, B, port,
                        D if name == "gxRemapPeds" else 0, E+512, 0) == 29
            assert writes == expected*2
    cpu.hook_del(hook)


def collisions():
    def xyz(lo=-32768, hi=32767):
        return [rng.randint(lo, hi) for _ in range(3)]

    def dot(a, b):
        return sum(x*y for x, y in zip(a, b))

    def diff(a, b):
        return [x-y for x, y in zip(a, b)]

    def inside(tri, n, point):
        for p, q in zip(tri, tri[1:] + tri[:1]):
            x, y, z = diff(q, p)
            u, v, w = diff(point, p)
            cross = [y*w-z*v, z*u-x*w, x*v-y*u]
            if dot(cross, n) < -4096*max(abs(x), abs(y), abs(z)):
                return False
        return True

    # Horizontal faces, exact plane contacts and distances beyond signed 32 bits.
    put(A, "3h", 8, -11, -32)
    for nz in (-4096, 4096):
        put(C, "3h", 0, 0, nz)
        for start in (-1048576, -1, 0, 1, 1048576):
            for end in (-1048576, -1, 0, 1, 1048576):
                put(D, "6i", 2, 3, start-32, -5, 6, end-32)
                hit = start*nz > 0 >= end*nz
                assert call("colRayPlane", D, D+12, A, C, E) == hit
                if hit:
                    assert cpu.mem_read(E, 16) == pack("qq", start*nz, end*nz)

    for i in range(320):
        p, q, r = xyz(), xyz(), xyz()
        a, b = xyz(-1000000, 1000000), xyz(-1000000, 1000000)
        n = xyz(-4096, 4096)
        if i < 5:
            p, q, r = [-32768, 0, 0], [32767, 0, 0], [0, 32767, 0]
            n, a = [0, 0, 4096], [0, i-2, 0]
        elif i == 5:
            q = p
        tri = [p, q, r]
        for addr, pt in zip((A, A+6, A+12), tri):
            put(addr, "3h", *pt)
        put(B, "3I", A, A+6, A+12)
        put(C, "3h", *n)
        put(D, "3i", *a)
        put(D+12, "3i", *b)
        assert call("colInside", B, C, D) == inside(tri, n, a)
        low = call("colPlane", D, A, C)
        high = cpu.reg_read(arm.UC_ARM_REG_R1)
        assert (high << 32 | low) == dot(diff(a, p), n) % (1 << 64)
        s0, s1 = dot(diff(a, p), n), dot(diff(b, p), n)
        assert call("colRayPlane", D, D+12, A, C, E) == (s0 > 0 >= s1)
        if s0 > 0 >= s1:
            assert cpu.mem_read(E, 16) == pack("qq", s0, s1)
        call("colProject", A, A+6, D, E)
        edge = diff(q, p)
        assert cpu.mem_read(E, 16) == pack("qq", dot(diff(a, p), edge), dot(edge, edge))
        t = rng.choice([0, 65536, rng.randrange(65536)])
        for name, src, size, u, v in (("colLerp16", A, 6, p, q), ("colLerp32", D, 12, a, b)):
            call(name, src, src+size, t, E)
            assert cpu.mem_read(E, 12) == pack("3i", *(x + ((y-x)*t >> 16) for x, y in zip(u, v)))

        lo, hi = map(list, zip(*(sorted(pair) for pair in zip(xyz(), xyz()))))
        mn, mx = map(list, zip(*(sorted(pair) for pair in zip(p, q))))
        if i % 8 == 0:
            lo = hi = mx
        put(C, "6i", *lo, *hi)
        put(D, "6i", *mn, *mx)
        put(D+24, "6h", *mn, *mx)
        expected = all(l <= y and h >= x for l, h, x, y in zip(lo, hi, mn, mx))
        assert call("colOverlap16", D+24, D+30, C, C+12) == expected
        assert call("colOverlap32", D, D+12, C, C+12) == expected
        assert call("colFaceBounds", B, C, C+12) == all(
            min(axis) <= h and max(axis) >= l for axis, l, h in zip(zip(*tri), lo, hi))
        rad = rng.randrange(16384)
        put(E, "3i", *r)
        put(D+64+40, "6i", *mn, *mx)
        miss = any(z-rad > y or z+rad < x for x, y, z in zip(mn, mx, r))
        assert call("colSphereNear", D+64, 1, E, rad) == miss
        clamped = [min(y, max(x, z)) for x, y, z in zip(mn, mx, r)]
        assert call("colClampBox", D+24, D+30, E, E+12) == (clamped == r)
        assert cpu.mem_read(E+12, 12) == pack("3i", *clamped)

        rot = [xyz(-4096, 4096) for _ in range(3)]
        pos = xyz(-10000000, 10000000)
        put(A, "3i9h", *pos, *sum(rot, []))
        put(B, "6i", *p, *q)
        # The original transform uses a 32-bit accumulator before ASR,
        # including for synthetic non-unit rows beyond the near window.
        delta = [diff(pt, [x >> 5 for x in pos]) for pt in (p, q)]
        local = [((dot(d, row) + 2**31) % 2**32 - 2**31) >> 12 for d in delta for row in rot]
        call("colLocalPair", A, B, C, B+12, C+12)
        assert cpu.mem_read(C, 24) == pack("6i", *local)
        call("colLocal", A, B, D)
        assert cpu.mem_read(D, 12) == pack("3i", *local[:3])
        call("colWorldDir", A, B, E)
        assert cpu.mem_read(E, 12) == pack("3i", *(dot(p, col) >> 12 for col in zip(*rot)))

    for count in (0, 1, 2, 7, 1024):
        points = [xyz() for _ in range(count)]
        put(A, f"{3*count}h", *(x for pt in points for x in pt))
        put(B, "6i", *range(6))
        call("modelBounds16", A, count, B, B+12)
        bounds = [f(axis) for f in (min, max) for axis in zip(*points)] if count else range(6)
        assert cpu.mem_read(B, 24) == pack("6i", *bounds)


def streaming():
    queue = []
    for i in range(1024):
        model = rng.randrange(16)
        key = rng.choice([-(1 << 31), (1 << 31)-1, rng.randint(-100, 100)]) if i % 29 == 0 else rng.randint(-100, 100)
        count = call("streamWant", A, len(queue), model, key)
        old = dict(queue).get(model)
        if old is None or key < old:
            queue = [(m, k) for m, k in queue if m != model]
            queue.append((model, key))
            queue.sort(key=lambda item: item[1])
            queue = queue[:8]
        assert count == len(queue)
        assert cpu.mem_read(A, count*8) == b"".join(pack("Ii", *item) for item in queue)
        if i % 64 == 63:
            queue.clear()

    for n in range(33):
        nodes = [(rng.randrange(4), rng.randrange(256)) for _ in range(n)]
        for i, (links, flags) in enumerate(nodes):
            put(A+i*16+12, "4B", links, 255, flags, 255)
        for name, spawn in (("trafficOpenMask", False), ("trafficSpawnMask", True)):
            expected = sum(1 << i for i, (links, flags) in enumerate(nodes)
                           if links and not flags & 7 and (not spawn or flags >> 4))
            assert call(name, A, n) == expected

    for i in range(128):
        n = rng.choice([0, 1, 2, 17, 63, 64])
        points = [[rng.randint(-32768, 32767) for _ in range(3)] for _ in range(n)]
        put(A+2, f"{n*3}h", *sum(points, []))
        exp = i % 16 - 6
        offset = [rng.randint(-200000, 200000) for _ in range(3)]
        mat = [rng.randint(-4096, 4096) for _ in range(12)]
        put(B+9, "b", exp)
        put(B+12, "3i", *offset)
        put(C, "12i", *mat)
        lo, hi = [5000]*3, [-5000]*3
        put(D, "6i", *lo, *hi)
        call("worldRotatedBounds", A+2, B, C, n, D, D+12)
        for point in points:
            xyz = [(v << exp if exp >= 0 else v >> -exp)+o for v, o in zip(point, offset)]
            for k in range(3):
                value = (sum(xyz[j]*mat[3*j+k] for j in range(3)) >> 12) + mat[9+k]
                lo[k], hi[k] = min(lo[k], value), max(hi[k], value)
        assert cpu.mem_read(D, 24) == pack("6i", *lo, *hi)


def plane():
    source = random.Random(0x0745)
    one = 1 << 24
    for i in range(512):
        speed = source.randint(-one, 3*one)
        angle = source.randint(-2*one, 2*one)
        if i < 9:
            speed = [one//8, one//4, 3*one//8][i%3]
            angle = [3*one//8, 5*one//8, 7*one//8][i//3]
        lift = max(0, min(one, (speed-one//8)*4, ((7*one//8-angle)//2)*4))
        assert call("vehPlaneLiftScale", speed, angle) == lift
        current, target = [source.randint(-4096, 204800) for _ in range(2)]
        delta = source.randint(0,4096)
        result = max(current-delta, min(target, current+delta))
        assert call("vehPlaneSlew", current, target, delta) == (result & 0xffffffff)


def hoist():
    source = random.Random(0x0788)
    for _ in range(512):
        s = [source.randint(-200000, 200000) for _ in range(4)]
        dt, spring, damping = source.randint(1,410), source.randint(0,8100), source.randint(3700,4096)
        put(A, "4i", *s)
        call("vehHoistSwing", A, dt, spring, damping)
        for k in range(2):
            s[k+2] = ((s[k+2] - ((s[k]*spring)>>12))*damping)>>12
            s[k] += (s[k+2]*dt)>>12
        assert cpu.mem_read(A,16) == pack("4i", *s)
        delta = [source.randint(-16383, 16383) for _ in range(3)]
        assert call("vehHookDistance2", *delta) == sum(n*n for n in delta)


def helicopter():
    source = random.Random(0x0727)
    for i in range(512):
        x, y, z = [source.randint(-(1<<28), 1<<28) for _ in range(3)]
        if i == 0:
            x = y = z = 0
        fraction = [0, 65536, 32768][i] if i<3 else source.randrange(65537)
        climb = source.randrange(4097)
        lo = call("vehHeliRange2", x, y)
        hi = cpu.reg_read(arm.UC_ARM_REG_R1)
        assert (hi << 32) | (lo & 0xffffffff) == x*x+y*y
        put(A, "3i", x, y, z)
        call("vehHeliAdvance", A, fraction, climb)
        def advance(n):
            return (abs(n)*fraction >> 16) * (-1 if n<0 else 1)
        assert cpu.mem_read(A, 12) == pack("3i", advance(x), advance(y), min(climb,max(-climb,z)))


def train_track():
    import bisect
    source = random.Random(0x06D8)
    for count in (1, 2, 3, 7, 32, 100):
        distances = [0] + sorted(source.randrange(65536) for _ in range(count-1))
        for i, d in enumerate(distances):
            put(A+8*i, "3hH", 10, -10, 4, d)
        for d in distances + [0, 65535] + [source.randrange(65536) for _ in range(100)]:
            assert call("vehRailSegment", A, count, d) == bisect.bisect_right(distances, d)-1
    for i in range(512):
        a, b = [[source.randint(-32768,32767) for _ in range(3)] for _ in range(2)]
        f = [0, 65536, 32768][i] if i<3 else source.randrange(65537)
        put(A, "3h", *a)
        put(B, "3h", *b)
        call("vehRailLerp", A, B, f, C)
        assert cpu.mem_read(C, 12) == pack("3i", *(x*65536+(y-x)*f for x,y in zip(a,b)))


def hydraulics():
    source = random.Random(0x07F5)
    for i in range(512):
        manual = i % 16
        rate = 85 if i & 16 else 32
        current = [source.randrange(256) for _ in range(4)]
        script = [source.randrange(256) for _ in range(4)]
        put(A, "4B", *current)
        put(B, "4B", *script)
        goal = [255 if manual & (1 << j) else 0 for j in range(4)] if manual else script
        actual = [min(max(g, c-rate), c+rate) for c,g in zip(current,goal)]
        flags = sum(((v != 0) + 16*(v != current[j])) << j for j,v in enumerate(actual))
        assert call("vehHydraulicStep", A, B, manual, rate) == flags
        assert cpu.mem_read(A, 4) == bytes(actual)
        assert cpu.mem_read(B, 4) == bytes(script)


def prop_motion():
    randomizer = random.Random(0x0392)
    for i in range(384):
        steps = i % 6 + 1
        pos = [randomizer.randint(-13000000, 13000000) for _ in range(3)]
        vel = [randomizer.randint(-30000, 30000) for _ in range(3)]
        put(A, "3i", *pos)
        put(B, "3i", *vel)
        call("propIntegrate", A, B, steps)
        vel[2] -= 42 * steps
        assert cpu.mem_read(B, 12) == pack("3i", *vel)
        assert cpu.mem_read(A, 12) == pack("3i", *(p + (v*1092*steps >> 12) for p,v in zip(pos,vel)))
        normal = [(0,0,4096), (-4096,0,0), (0,4096,0), (2458,0,3277)][i % 4]
        damping = 3328 if i % 3 else 3776
        put(A, "3i", *normal)
        speed = max(0, -sum(n*v for n,v in zip(normal,vel)) >> 12)
        assert call("propBounce", B, A, damping) == speed
        if speed:
            impulse = speed * (damping + (1536 if speed > 320 else 0)) >> 12
            vel = [(v*damping+n*impulse+2048) >> 12 for n,v in zip(normal,vel)]
        assert cpu.mem_read(B, 12) == pack("3i", *vel)


def traffic_paths():
    # Scalar PathSwitches::apply oracle. Include signed bounds, nested
    # restoration, untouched bytes, and both graph kinds on the same data.
    gen = random.Random(0x91D)
    for cars in (0, 1):
        for count in range(25):
            boxes = []
            for i in range(count):
                lo = tuple(gen.randint(-32768, 0) for _ in range(3))
                hi = tuple(gen.randint(0, 32767) for _ in range(3))
                kind, mode = gen.randrange(2), gen.randrange(3)
                boxes.append((lo, hi, kind, mode))
                put(B + i*14, "6hBB", *lo, *hi, kind, mode)
            nodes = [(0, 0, 0), (-32768, 0, 32767)]
            nodes.extend(edge for box in boxes for edge in box[:2])
            nodes.extend(tuple(gen.randint(-32768, 32767) for _ in range(3)) for _ in range(64))
            expected = bytearray()
            for i, pt in enumerate(nodes):
                flags = gen.randrange(256)
                raw = pack("3hHI4B", *pt, 3, i, 4, 7, flags ^ 255, flags)
                cpu.mem_write(A+16*i, raw)
                for lo, hi, kind, mode in reversed(boxes):
                    if kind == cars and all(a <= p <= b for a,p,b in zip(lo,pt,hi)):
                        mask = 2-cars
                        if mode == 1:
                            flags &= ~mask
                        if mode == 2:
                            flags |= mask
                        break
                expected.extend(raw[:14] + bytes([flags, raw[15]]))
            call("trafficApplyPaths", A, len(nodes), B, count*2+cars)
            assert cpu.mem_read(A, len(expected)) == expected
    call("trafficApplyPaths", 0, 0, 0, 0)


def traffic_signals():
    for x, y in ((0, 0), (-24120, 20160), (32760, -32760)):
        put(B, "3h", x, y, 0)
        assert not call("trafficSignalNear", A, 0, B)
        for dx, dy in ((0, 0), (160, 0), (-161, 0), (96, 128), (96, 129), (0, -159)):
            for z in (7, 8, 46, 72, 73):
                a, b = ((k + 32768) % 65536 - 32768 for k in (x+dx, y+dy))
                put(A, "8h", x, y, -20, 0, a, b, z, 0)
                expected = 8 <= z <= 72 and (a-x)**2+(b-y)**2 <= 160**2
                assert call("trafficSignalNear", A, 2, B) == expected


def vehicle_route_filters():
    for n in range(65):
        queue = rng.sample(range(65536), n)
        put(A, f"{n}H", *queue)
        for target in [0, 65535, rng.randrange(65536)] + queue:
            assert call("pedRouteSeen", A, n, target) == (target in queue)

    def floats(values):
        return struct.unpack("<%df" % len(values), pack(f"{len(values)}f", *values))

    bounds = floats([-1.1, -2.7, -.7, 1.3, 2.4, 1.1])
    put(B, "6f", *bounds)
    for k in range(2500):
        pos = floats([rng.uniform(-3100, 3100), rng.uniform(-3100, 3100), rng.uniform(-100, 100)])
        axes = floats([rng.uniform(-1, 1) for _ in range(6)]) if k % 2 else (1,0,0,0,1,0)
        point = floats([p + rng.uniform(-5, 5) for p in pos])
        radius = rng.choice([0, .35, .5, 1, 1.1])
        if k % 11 == 0:
            point = (pos[0]+150, pos[1], pos[2])
        put(A, "9f", *pos, *axes)
        put(C, "3f", *point)
        result = call("pedVehicleCandidate", A, B, C, struct.unpack("<I", pack("f", radius))[0])
        delta = [int(q*64)-int(p*64) for p,q in zip(pos,point)]
        if radius > 1 or max(map(abs,delta)) > 8192:
            assert result
            continue
        keep = contact = True
        for i in range(2):
            axis = axes[3*i:3*i+3]
            dot = sum(d*int(a*1024) for d,a in zip(delta,axis))
            keep &= int(bounds[i]*64)*1024-131072 <= dot <= int(bounds[i+3]*64)*1024+131072
            exact = sum((q-p)*a for p,q,a in zip(pos,point,axis))
            contact &= bounds[i]-radius <= exact <= bounds[i+3]+radius
        assert result == keep and (not contact or result)


def agent_perception():
    import math

    def f(x):
        return struct.unpack("<f", pack("f", x))[0]

    for distance in (0., 12., 13., 20., 25., 26., 127., 129.):
        for offset in (-.1, -.001, 0., .001, .1):
            put(A, "2f", -1.375, 0.)
            put(B, "2f", -1.375, distance + offset)
            period = call("agentThinkPeriod", A, B)
            if not offset and distance in (13., 25., 129.):
                assert period == 0
            if abs(offset) == .1 and distance < 128:
                assert period == (1 if distance+offset < 13 else 2 if distance+offset < 25 else 4)
    for k in range(3000):
        x, y = (f(rng.uniform(-3000, 3000)) for _ in range(2))
        angle = rng.uniform(-math.pi, math.pi)
        sn, cs = round(4096*math.sin(angle)), round(4096*math.cos(angle))
        radius = f(rng.choice([0, .02, 9, 10, 26, 30, 127, 128, 200, rng.uniform(.1, 60)]))
        distance = rng.choice([radius, radius + rng.uniform(-.1,.1), rng.uniform(0, 140), 3])
        direction = angle + rng.choice([0, .0001, math.pi, rng.uniform(-3,3)])
        a, b = f(x + distance*math.cos(direction)), f(y + distance*math.sin(direction))
        put(A, "2f", x, y)
        put(B, "2f", a, b)
        dx, dy = int(a*64)-int(x*64), int(b*64)-int(y*64)
        rr = int(radius*64)
        d2 = dx*dx + dy*dy
        code = call("agentRangeXY", A, B, struct.unpack("<I", pack("f", radius))[0])
        packed = cpu.reg_read(arm.UC_ARM_REG_R1)
        if radius >= 128 or max(abs(dx),abs(dy)) > 8192:
            assert code == 0
        else:
            assert code == (0xffffffff if d2 > (rr+4)**2 else int(rr > 4 and d2 < (rr-4)**2))
        exact = f(f(f(a-x)**2) + f(f(b-y)**2))
        period = call("agentThinkPeriod", A, B)
        assert period in (0, 1 if exact < 13**2 else 2 if exact < 25**2 else 4)
        if code == 1:
            assert exact < f(radius*radius)
            assert packed == (dx & 65535) | ((dy & 65535) << 16)
            facing = call("agentFacing", packed, sn, cs)
            dot = dy*cs - dx*sn
            assert facing == (0xffffffff if dot < -20480 else int(dot > 20480))
            if facing:
                assert (f(f(b-y)*cs) > f(f(a-x)*sn)) == (facing == 1)
        elif code:
            assert exact > f(radius*radius)

        speed = rng.choice([0., .07499, .075, .09, .11999, .12, .12001, .3, rng.uniform(.1, 1.9)])
        mx, my = f(speed*math.cos(angle)), f(speed*math.sin(angle))
        put(C, "2f", mx, my)
        candidate = call("pedThreatCandidate", A, C, B)
        u, v = int(mx*16384), int(my*16384)
        assert candidate == (u*u+v*v >= 0x160000 and (
            max(abs(dx),abs(dy)) > 8192 or
            (dx*u+dy*v >= -0x40000 and abs(dx*v-dy*u) <= 0x40000+128*(abs(u)+abs(v)))))
        if speed >= .075:
            along = ((a-x)*mx + (b-y)*my)/speed
            side = ((a-x)*my - (b-y)*mx)/speed
            if 0 <= along <= 4+speed*50 and abs(side) <= 1.8:
                assert candidate


def pedestrian_render():
    import math

    def f(x):
        return struct.unpack("<f", pack("f", x))[0]

    def bits(x):
        return struct.unpack("<I", pack("f", x))[0]

    for i in range(500):
        d = rng.choice([0., 100., 400., 900., rng.uniform(1, 3600)])
        value = bits(d) + (i % 3 - 1 if d else 0)
        x = struct.unpack("<f", pack("I", value))[0]
        assert call("pedPoseRateSquared", value) == 1 + (x >= 100) + (x >= 400) + (x >= 900)
        if i % 12 == 0:
            entries = []
        call("pedVisibleInsert", A, len(entries), i, value)
        entries.append((i, x))
        entries.sort(key=lambda e: e[1])
        assert cpu.mem_read(A, len(entries)*8) == b"".join(pack("If", *e) for e in entries)

        weights = []
        mask = 0
        for j in range(4):
            w = f(rng.choice([0, -1, 1, 2**-13, 2**-13-2**-37, rng.random(), rng.random()*1023]))
            live = rng.randrange(2)
            put(B+j*32, "fB", w, live)
            if live and w > 0:
                mask |= 1 << j
                weights.append(int(f(w*4096 + .5)))
        assert call("pedAnimWeights", B, 32, C) == mask
        assert cpu.reg_read(arm.UC_ARM_REG_R1) == len(weights)
        if weights:
            assert cpu.mem_read(C, len(weights)*4) == pack(f"{len(weights)}i", *weights)
    put(B, "fB", 1024., 1)
    assert call("pedAnimWeights", B, 32, C) == 0xffffffff

    for i in range(2400):
        yaw, pitch = rng.uniform(-math.pi, math.pi), rng.uniform(-1.5, 1.5)
        sy, cy, sp, cp = math.sin(yaw), math.cos(yaw), math.sin(pitch), math.cos(pitch)
        axes = list(map(f, [-cp*sy, cp*cy, -sp, cy, sy, 0, -sp*sy, sp*cy, cp]))
        put(A, "9f", *axes)
        call("pedCameraAxes", A, B)
        fixed = [int(v*4096) for v in axes]
        assert cpu.mem_read(B, 18) == pack("9h", *fixed)
        eye = [f(rng.uniform(-3000, 3000)) for _ in range(3)]
        r = f(rng.choice([0, 1.2, 2.5, 7.9, 8]))
        depth = rng.uniform(-5, 100)
        offsets = [depth, rng.uniform(-70, 70), rng.uniform(-70, 70)]
        if i % 3:
            k = i % 3
            offsets[3-k] = 0
            offsets[k] = (depth*(.7698 if k == 1 else .57735) + r*(1.27 if k == 1 else 1.16)
                          + rng.uniform(-.6, .6)) * rng.choice([-1,1])
        point = [f(eye[k]+sum(offsets[j]*axes[j*3+k] for j in range(3))) for k in range(3)]
        put(C, "3f", *eye)
        put(D, "3f", *point)
        result = call("pedCull", C, B, bits(r), D)
        delta = [int(b*64)-int(a*64) for a,b in zip(eye,point)]
        if r >= 8 or max(map(abs,delta)) > 8192:
            assert result == 0
            continue
        z,x,y = [sum(d*a for d,a in zip(delta, fixed[j:j+3])) >> 10 for j in (0,3,6)]
        radius = int(r*256)
        margin = min((z+radius)*4096, z*3153+radius*5202-abs(x)*4096, z*2365+radius*4751-abs(y)*4096)
        assert result == (0xffffffff if margin < -524288 else int(margin > 524288))
        z,x,y = [sum((b-a)*v for a,b,v in zip(eye,point,axes[j:j+3])) for j in (0,3,6)]
        visible = z >= -r and abs(x) <= z*.7698+r*1.27 and abs(y) <= z*.57735+r*1.16
        if result:
            assert (result == 1) == visible


def agent_proximity():
    def f32(x):
        return struct.unpack("<f", pack("f", x))[0]

    def bits(x):
        return struct.unpack("<I", pack("f", x))[0]

    def q(x):
        return max(-32767, min(32767, int(x * 8)))

    def key(x, y):
        return (q(x) & 65535) | ((q(y) & 65535) << 16)

    edges = [-8192, -4096, -4095.875, -.125, -1e-38, -0., 0., .125, 4096, 1e20]
    for k in range(330):
        x, y = (rng.choice(edges) if k < 66 else f32(rng.uniform(-3000, 3000)) for _ in range(2))
        origin = call("agentXY", bits(x), bits(y))
        assert origin == key(x, y)
        reach = rng.choice([0, 6, 8, 16, 80])
        mask = 0
        n = k % 33
        for i in range(n):
            a, b = (f32(v + rng.uniform(-2, 2)) for v in (x, y))
            inside = max(abs(q(a)-q(x)), abs(q(b)-q(y))) <= reach
            put(A + i*4, "I", key(a, b))
            mask |= int(inside) << i
            assert call("agentInBox", origin, bits(a), bits(b), reach) == inside
        assert call("agentNearMask", A, n, origin, reach) == mask

    for k in range(3000):
        x, y = (f32(rng.uniform(-3100, 3100)) for _ in range(2))
        if k % 19 == 0:
            x = 8192
        fx, fy = (f32(rng.uniform(-1.1, 1.1)) for _ in range(2))
        if k % 7 == 0:
            fx, fy = 0., 1.
        a = f32(x + rng.choice([3.1999, -3.2, 3.75, rng.uniform(-140, 140)]))
        b = f32(y + rng.choice([-.5, .001, rng.uniform(-130, 130)]))
        for ptr, pair in ((A, (x,y)), (B, (fx,fy)), (C, (fy,-fx)), (D, (a,b))):
            put(ptr, "2f", *pair)
        dx, dy = int(a*64)-int(x*64), int(b*64)-int(y*64)
        u, v = int(fx*1024), int(fy*1024)
        keep = (max(map(abs, (x,y,a,b))) >= 8192 or max(abs(dx),abs(dy)) > 8192
                or (abs(dx*v-dy*u) <= 0x3c000 and dx*u+dy*v >= -0x8000))
        assert call("trafficLaneCandidate", A, B, C, D) == keep
        if (a-x)*fx + (b-y)*fy > 0 and abs((a-x)*fy - (b-y)*fx) < 3.2:
            assert keep


def drivetrain():
    one = 1 << 24
    mask = 0xffffffff

    def mul(a, b):
        return a*b >> 24

    # The digital ramp must keep its exact Q24 steps through centre,
    # countersteer and the 45/90 km/h lock transitions in either direction.
    for speed in (0, one//4-1, one//4, one//4+1, one//2-1, one//2, one, -one//3):
        raw = 0
        lock = rng.randint(one//3, one)
        for target in [one]*16 + [-one]*20 + [0]*8 + [one//3]*6 + [0]*6:
            rate = 3355443 if not target or raw*target < 0 else (
                one//8 - mul(1677722, min(max(abs(speed)-one//4, 0), one//2)))
            want = raw + min(max(target-raw, -rate), rate)
            boost = mul(min(one//4, max(0, one//2-abs(speed))), 13421773)
            angle = mul(lock + mul(min(lock, 10066330), boost), want)
            assert call("vehCarSteer", raw, target, speed, lock) == want & mask
            assert cpu.reg_read(arm.UC_ARM_REG_R1) == angle & mask
            raw = want

    for _ in range(256):
        f, r = [[rng.randint(-one, one) for _ in range(3)] for _ in range(2)]
        sn, cs = rng.randint(-one, one), rng.randint(-one, one)
        put(A, "6i", *f, *r)
        call("vehSteerAxes", A, A+12, sn, cs)
        wf = [mul(x, cs)-mul(y, sn) for x, y in zip(f, r)]
        wr = [mul(x, sn)+mul(y, cs) for x, y in zip(f, r)]
        assert cpu.mem_read(A, 24) == pack("6i", *wf, *wr)

    for n in range(1, 7):
        up = [-167772] + [i*one//n for i in range(1, n+1)]
        down = [-one//4, -167772] + [up[i]-one//(3*n) for i in range(1, n)]
        for i in range(n+1):
            put(A+16*i, "4i", 0, up[i], down[i], 0)
        for v in up + down:
            for vel in (v-1, v, v+1):
                for gas in (-one, 0, one):
                    for start in (0, 1, n):
                        gear = start
                        for _ in range(16):
                            if vel > up[gear]:
                                if gear == n or (not gear and gas <= 0):
                                    break
                                gear += 1
                            elif vel >= down[gear] or not gear or (gear == 1 and gas >= 0):
                                break
                            else:
                                gear -= 1
                        else:
                            gear |= 256
                        assert call("vehSelectGear", A, start, gas, vel, n) == gear
    # Inconsistent thresholds cannot spin forever.
    put(A+16, "8i", 0, -1, -2, 0, 0, 2, 1, 0)
    assert call("vehSelectGear", A, 1, one, 0, 2) == 257

    last, smooth = 0, one
    for i in range(512):
        gas = rng.choice([-one, 0, one, rng.randrange(-one, one)])
        ratio = rng.randrange(-one, 2*one)
        base, inertia = rng.randrange(one//4), rng.randrange(30*one)
        put(A, "2i", last, smooth)
        a = mul(base, mul(gas, 13981013))
        if i % 4:
            response = min(one, max(1677722, one-mul(ratio-last, inertia)))
            smooth = mul(response, one-14260634) + mul(smooth, 14260634)
            last = ratio
            a = mul(a, smooth)
        assert call("vehDriveAcceleration", base, gas, ratio, A if i % 4 else 0, inertia) == a & mask
        assert cpu.mem_read(A, 8) == pack("2i", last, smooth)


def wheel_forces():
    one = 1 << 24
    def mul(x, y):
        return x*y >> 24

    def project(a, b):
        return sum(x*y for x, y in zip(a, b)) >> 24

    def share(speed, n):
        magnitude = abs(speed)//max(n, 1)
        return magnitude if speed < 0 else -magnitude

    for i in range(512):
        down, normal = [[rng.randint(-one, one) for _ in range(3)] for _ in range(2)]
        stress = rng.randint(-one, 2*one)
        force = rng.randint(0, 3*one)
        bias = rng.randint(0, one)
        put(A, "3i", *down)
        put(B, "3i", *normal)
        limit = mul(mul(mul(mul(stress, 13981013), force), bias), 268435)
        assert call("vehSpringImpulse", A, B, stress, force, bias, C) == limit & 0xffffffff
        sign = -1 if project(down, normal) > 0 else 1
        assert cpu.mem_read(C, 12) == pack("3i", *(mul(sign*x, limit) for x in normal))
        load, surface, traction = rng.randint(0, 8*one), rng.randint(0, 2*one), rng.randint(0, one)
        put(A, "3i", traction, load, bias)
        grip = mul(mul(surface, traction), min(mul(load, stress), 2*one))
        burst = (1 << (i % 4)) if i & 4 else 0
        if burst:
            grip = mul(grip, 6710886)
        grip = mul(mul(grip, bias), 13981013)
        assert call("vehTyreGrip", A, surface, stress, burst) == grip & 0xffffffff

    for i in range(1024):
        count = i % 5
        if i < 100:
            wf, wr = [one, 0, 0], [0, one, 0]
            speed = [0, 1, -1, 83885, 83886, 83887, -83885, -83886, -83887, -7][i//10]
            cs = [speed, -speed, 0]
            drive, grip, brake = 0, 300, 300 + (i//5 % 2)
        else:
            wf, wr, cs = [[rng.randint(-one, one) for _ in range(3)] for _ in range(3)]
            drive = rng.randint(-one, one) if i % 3 else 0
            grip = rng.randint(0, one)
            brake = 0 if drive else rng.randint(0, one)
        put(A, "3i", *wf)
        put(B, "3i", *wr)
        put(C, "3i", *cs)
        put(D, "4i", drive, brake, grip, count)
        speed = project(wf, cs)
        right = share(project(wr, cs), count)
        fwd, locked = drive, False
        if drive:
            right = min(max(right, -grip), grip)
        elif speed:
            fwd = share(speed, count)
            if brake > grip:
                locked = abs(speed) > 83886
            else:
                fwd = min(max(fwd, -brake), brake)
        assert call("vehWheelDemand", A, B, C, D) == locked
        assert cpu.mem_read(D, 28) == pack("7i", drive, brake, grip, count, speed, fwd, right)


def wheel_rays():
    # Signed Q24 products round independently before vector addition.
    def rotate(point):
        return [sum(x*y >> 24 for x, y in zip(col, point)) for col in zip(*basis)]

    for i in range(512):
        basis = [[rng.randint(-2**24, 2**24) for _ in range(3)] for _ in range(3)]
        xyz = [rng.randint(-2**27, 2**27) for _ in range(3)]
        end_z = rng.randint(-2**27, 2**27)
        if i % 4 == 0:
            pos = [(rng.randint(-16, 16) << 32) + rng.choice([-1, 0, 1]) for _ in range(3)]
        else:
            pos = [rng.randint(-2**36, 2**36) for _ in range(3)]
        put(A, "9i", *sum(basis, []))
        put(B, "3q", *pos)
        put(C, "3i", *xyz)
        put(D, "14I", *([0xdeadbeef]*14))
        call("vehWheelRay", A, B, C, end_z, D+4)
        a, b = rotate(xyz), rotate([*xyz[:2], end_z])
        units = [(x+y) >> 17 for rel in (a, b) for x, y in zip(pos, rel)]
        assert cpu.mem_read(D, 56) == pack("I12iI", 0xdeadbeef, *a, *b, *units, 0xdeadbeef)

        count = i % 11
        points = [[rng.randint(-2**27, 2**27) for _ in range(3)] for _ in range(count)]
        if count:
            put(C, f"{3*count}i", *sum(points, []))
        cpu.mem_write(D, b"guard123" + bytes(12*count) + b"tail")
        call("vehRotateMany", A, C, D+8, count)
        expected = b"".join(pack("3i", *rotate(p)) for p in points)
        assert cpu.mem_read(D, 12+12*count) == b"guard123" + expected + b"tail"


def imported_motion():
    samples = random.Random(241)
    for scale in [0, 1e-12, 1/2**24, .1, 1, 125]:
        for _ in range(140):
            pos = [samples.uniform(-4000, 4000) for _ in range(3)]
            axes = [samples.uniform(-scale, scale) for _ in range(12)]
            raw = pack("15f", *pos, *axes)
            cpu.mem_write(A, raw)
            assert call("vehImportMotion", A, B, C) == 1
            fixed = [int(v * 2**24) for v in struct.unpack("<15f", raw)]
            assert cpu.mem_read(B, 24) == pack("3q", *fixed[:3])
            assert cpu.mem_read(C, 48) == pack("12i", *fixed[3:])
    for k, value in [(0, 2**39), (1, float("nan")), (3, 128), (14, -128)]:
        values = [0.] * 15
        values[k] = value
        put(A, "15f", *values)
        assert call("vehImportMotion", A, B, C) == 0


def motion():
    def vector():
        return [rng.randint(-2**26, 2**26) for _ in range(3)]

    def add(a, b):
        return [x+y for x, y in zip(a, b)]

    def scale(a, k):
        return [x*k >> 24 for x in a]

    def cross(a, b):
        x, y, z = a
        u, v, w = b
        return [(y*w-z*v) >> 24, (z*u-x*w) >> 24, (x*v-y*u) >> 24]

    for i in range(256):
        rows = [vector() for _ in range(3)]
        p, u, move, turn = [vector() for _ in range(4)]
        k = rng.randint(0, 2**25)
        put(A, "9i", *sum(rows, []))
        put(B, "3i", *p)
        put(C, "3i", *u)
        call("vehRotate", A, B, D)
        out = [sum(x*y >> 24 for x, y in zip(col, p)) for col in zip(*rows)]
        assert cpu.mem_read(D, 12) == pack("3i", *out)
        call("vehUnrotate", A, B, D)
        out = [sum(x*y for x, y in zip(row, p)) >> 24 for row in rows]
        assert cpu.mem_read(D, 12) == pack("3i", *out)
        w = [x >> 3 for x in p]
        factor = (1 << 48) // ((1 << 24) + (sum(x*x for x in w) >> 26))
        put(B, "3i", *w)
        call("vehSpinAxes", A, B, factor)
        result = []
        for row in rows:
            mid = add(row, scale(cross(w, row), 1 << 23))
            result.extend(add(row, scale(cross(w, mid), factor)))
        assert cpu.mem_read(A, 36) == pack("9i", *result)
        put(A, "9i", *sum(rows, []))
        put(B, "3i", *p)
        call("vehTurnAxes", A, B)
        assert cpu.mem_read(A, 36) == pack("9i", *sum([add(r, cross(p, r)) for r in rows], []))
        put(A, "6i", *move, *turn)
        call("vehSpeedAt", A, B, D)
        assert cpu.mem_read(D, 12) == pack("3i", *add(move, cross(turn, p)))
        for name in ("vehApplyForce", "vehApplyTurn", "vehApplyTurnRaw"):
            put(A, "6i", *move, *turn)
            combined = name == "vehApplyForce"
            call(name, A if combined else A+12, B, C, k)
            torque = cross(p, u)
            if name != "vehApplyTurnRaw":
                torque = scale(torque, k)
            expected = (add(move, u) if combined else move) + add(turn, torque)
            assert cpu.mem_read(A, 24) == pack("6i", *expected)
        pos = [rng.randint(-2**36, 2**36) for _ in range(3)]
        put(A, "3q", *pos)
        call("vehPositionCu", A, B, D)
        assert cpu.mem_read(D, 12) == pack("3i", *(x >> 17 for x in add(pos, p)))
        call("vehMovePosition", A, B, C, k)
        assert cpu.mem_read(A, 24) == pack("3q", *add(add(pos, scale(p, k)), u))
        if i < 3:
            move, turn = [100+i, 0, 0], [0, 0, 0]
            l, t = 101, 1
        else:
            l, t = rng.randrange(2**27), rng.randrange(2**27)
        put(A, "6i", *move, *turn)
        slow = sum(x*x for x in move) < l*l and sum(x*x for x in turn) < t*t
        assert call("vehBelowLimits", A, l, t) == slow


def ped_paths():
    zones = [(-500, -500, 500, 500), (-10, -10, 10, 10), (0, 0, 20, 20), (-5, -2, 5, 2)]
    for i, zone in enumerate(zones):
        put(A+24*i, "4h", *zone)
    for n in range(len(zones)+1):
        for x in (-8001, -8000, -159, -1, 0, 160, 321):
            for y in (-8000, -33, 0, 80, 160, 8001):
                hits = [((r-l)*(t-b), i) for i, (l, b, r, t) in enumerate(zones[:n])
                        if l*16 <= x <= r*16 and b*16 <= y <= t*16]
                expected = A+24*min(hits)[1] if hits else 0
                assert call("pedZoneAt", A, n, x, y) == expected
    for n in range(33):
        nodes = [(rng.randrange(4), rng.randrange(256)) for _ in range(n)]
        for i, (links, flags) in enumerate(nodes):
            put(A+i*16+12, "4B", links, 255, flags, 255)
        for name in ("pedOpenMask", "pedSpawnMask"):
            expected = sum(1 << i for i, (links, flags) in enumerate(nodes)
                           if not flags & 2 and (name == "pedOpenMask" or links))
            assert call(name, A, n) == expected


def skin_build():
    cpu.mem_write(A, bytes([14])*256)
    used = []
    for ids in ([7, 2, 7, 3], [1, 2, 3, 4], list(range(16))):
        cpu.mem_write(B, bytes(ids))
        count = call("skinCollectSlots", C, A, B, len(ids), len(used), 64)
        used = list(dict.fromkeys(used+ids))
        assert count == len(used) and cpu.mem_read(C, count) == bytes(used)
        assert cpu.mem_read(A, 256) == bytes(30-used.index(i) if i in used else 14 for i in range(256))
    for invalid in (16, 64, 255):
        put(B, "B", invalid)
        assert call("skinCollectSlots", C, A, B, 1, 16, 64) == 0xffffffff
    matrices = rng.randbytes(16*48)
    cpu.mem_write(B, matrices)
    call("skinCopyBinds", D, B, C, 16)
    assert cpu.mem_read(D, 768) == b"".join(matrices[i*48:i*48+48] for i in used)
    for nt in (0, 1, 3, 57, 2048):
        bones = rng.randbytes(170)
        cpu.mem_write(B, bones)
        indices = [rng.randrange(180) for _ in range(nt*3)]
        put(A+2, f"{nt*3}H", *indices)
        for bone_ptr in (0, B):
            call("skinSortTriangles", A+2, bone_ptr, len(bones), nt, C)
            keys = [bones[v] if bone_ptr and v < len(bones) and bones[v] < 64 else 0 for v in indices[::3]]
            assert cpu.mem_read(C, 2*nt) == pack(f"{nt}H", *sorted(range(nt), key=keys.__getitem__))
    for i in range(128):
        count = rng.choice([1, 3, 17, 64])
        xyz = [[rng.randint(-32768, 32767) for _ in range(3)] for _ in range(count)]
        shift = i % 16 - 6
        offset = [rng.randint(-8000, 8000) for _ in range(3)]
        put(A+2, f"{3*count}h", *sum(xyz, []))
        put(B, "H", count)
        put(B+9, "b", shift)
        put(B+12, "3i", *offset)
        points = [[o+(v << shift if shift >= 0 else v >> -shift) for o, v in zip(offset, row)] for row in xyz]
        x, y, z = points[0]
        assert call("skinPosition", A+2, B) == (x & 65535) | ((y & 65535) << 16)
        assert cpu.reg_read(arm.UC_ARM_REG_R1) == z & 65535
        call("vehiclePosition", A+2, B, i % 8, E)
        assert cpu.mem_read(E, 12) == pack("3i", *(v >> (i % 8) for v in points[0]))
        assert call("skinBindLowestZ", A+2, B, -12) == min([-12]+[pt[2] for pt in points]) & 0xffffffff
        bones = [rng.randrange(6) for _ in points]
        cpu.mem_write(C, bytes(bones))
        mats = [[rng.randint(-4096, 4096) for _ in range(12)] for _ in range(5)]
        put(D, "60i", *sum(mats, []))
        for ptr in (C, 0):
            lowest = -10
            for pt, bone in zip(points, bones):
                mat = mats[bone if ptr and bone < 5 else 0]
                lowest = min(lowest, mat[11]+sum(pt[k]*mat[3*k+2] >> 12 for k in range(3)))
            assert call("skinLowestZ", A+2, B, ptr, D, -10, 5) == lowest & 0xffffffff
        w, h, bits = 64, 128, i % 18 - 4
        def tex(v):
            return max(-32768, min(32767, v >> bits if bits >= 0 else v << -bits)) & 65535
        assert call("skinTexcoord", A+2, w, h, bits) == tex(xyz[0][0]*w) | (tex(xyz[0][1]*h) << 16)


def vertex_cache():
    # Collision, reuse, and identical GX streams for cached vs direct vertices.
    for n, translate in ((32, 0), (128, 0), (128, 1)):
        for shift in (-5, 0, 7):
            xyz = [[rng.randrange(-32768, 32768) for _ in range(3)] for _ in range(n+3)]
            offset = [-4211, 279, 8000]
            matrix = [0, -4096, 0, 4096, 0, 0, 0, 0, 4096, -37, 47, 900]
            put(A+2, f"{len(xyz)*3}h", *sum(xyz, []))
            put(B+9, "b", shift)
            put(B+12, "3i", *offset)
            put(B+32, "12i", *matrix)
            put(C, "6I", B+128, A+2, B, B+32 if n == 128 else 0, 3, translate)
            cpu.mem_write(C+24, bytes(n*8) + b"tail")
            call("gxResetVertexTags", C+24, n)
            assert cpu.mem_read(C+24, n*8) == pack("IHH", 0, 0, 65535)*n
            for base, state in ((D, B+128), (E, B+144)):
                put(state, "3I", 0, 65536, 0xffffffff)
                put(base, "5IB", base+32, 512, 1, 0, 4, 0)
                cpu.mem_write(base+32, bytes(2048))
            slots = {}
            for j, v in enumerate([1, 2, 1, n+1, n+1, 1, n-1, 0, n, 0]*4):
                p = [o + (x << shift if shift >= 0 else x >> -shift) for o, x in zip(offset, xyz[v])]
                if n == 128:
                    if not translate:
                        p = [p[1], -p[0], p[2]]
                    p = [a+b for a, b in zip(p, matrix[9:])]
                x, y, z = [(q >> 3) & 65535 for q in p]
                xy = x | (y << 16)
                args = (rng.getrandbits(32), j//3, j % 2)
                # A hit must not decode the position again.
                hit = slots.get(v % n) == v
                if hit:
                    put(C+4, "I", 0)
                call("gxCachedLitVertex", C, v, n-1, D, *args, B+136 if n == 128 else 0)
                if hit:
                    put(C+4, "I", A+2)
                slots[v % n] = v
                call("gxLitVertex", B+144, xy, z, E, *args, B+152 if n == 128 else 0)
                assert cpu.mem_read(C+24+8*(v % n), 8) == pack("IHH", xy, z, v)
                assert cpu.mem_read(B+128, 12) == cpu.mem_read(B+144, 12)
                assert cpu.mem_read(D+4, 17) == cpu.mem_read(E+4, 17)
                assert cpu.mem_read(D+32, 2048) == cpu.mem_read(E+32, 2048)
            assert cpu.mem_read(C+24+n*8, 4) == b"tail"
    for i in range(256):
        uv = [rng.randrange(-32768, 32768) for _ in range(16)]
        ids = [rng.randrange(8) for _ in range(3)]
        w, h = 8 << (i % 8), 8 << (i//8 % 8)
        su, sv = w << (8+i%13), h << (8+i%13)
        put(A, "16h", *uv)
        put(B, "3I", *ids)
        put(C, "4i", su, sv, -16*w, -16*h)
        put(D, "4I", 0, 0, 0, 0xdeadbeef)
        call("vehicleTriangleUV", A, B, C, D)
        u = [uv[2*j]*su >> 16 for j in ids]
        v = [uv[2*j+1]*sv >> 16 for j in ids]
        ou, ov = min(u) & (-16*w), min(v) & (-16*h)
        packed = [min(32767, a-ou) | (min(32767, b-ov) << 16) for a, b in zip(u, v)]
        assert cpu.mem_read(D, 16) == pack("4I", *packed, 0xdeadbeef)


def vertex_command(prev, xyz):
    x, y, z = xyz
    xy = x | (y << 16)
    if prev is not None:
        if z == prev[2]:
            return 0x25, xy
        if y == prev[1]:
            return 0x26, x | (z << 16)
        if x == prev[0]:
            return 0x27, y | (z << 16)
        if all(v % 64 == 0 for v in xyz):
            return 0x24, sum((v >> 6) << (10*k) for k,v in enumerate(xyz))
        signed = lambda v: v if v < 32768 else v-65536
        delta = [signed(v)-signed(u) for v,u in zip(xyz,prev)]
        if all(-512 <= d <= 511 for d in delta):
            return 0x28, sum((d & 1023) << (10*k) for k,d in enumerate(delta))
    return 0x23, xy, z


def lit_vertices():
    # Check each possible command split, including full XYZ after a cache reset.
    for prefix in range(5):
        before = [0xdeadbeef]
        if prefix:
            before += [int.from_bytes(b"\x20"*prefix, "little")] + list(range(prefix))
        for mode in ("normal", "changed", "same"):
            for textured in (0, 1):
                for old_z, xyz in [(65536, (1, 2, 3)), (3, (1, 2, 3)), (3, (1, 4, 5)),
                                   (3, (7, 2, 5)), (3, (65535, 32768, 3)), (3, (4, 5, 65535)),
                                   (3, (64, 32768, 65472)), (3, (513, 5, 4))]:
                    x, y, z = xyz
                    xy = x | y << 16
                    uv, shade = rng.getrandbits(32), rng.getrandbits(15)
                    last = shade if mode == "same" else 0xffffffff
                    commands = [(0x22, uv)] if textured else []
                    if mode == "normal":
                        shade = rng.getrandbits(30)
                        commands.append((0x21, shade))
                    elif mode == "changed":
                        commands.extend([(0x30, shade << 16), (0x21, 0x1ff << 10)])
                    commands.append(vertex_command(None if old_z == 65536 else (1, 2, old_z), xyz))
                    after = before.copy()
                    slot, hdr = prefix or 4, int(bool(prefix))
                    for op, *params in commands:
                        if slot == 4:
                            slot, hdr = 0, len(after)
                            after.append(0)
                        after[hdr] |= op << (slot*8)
                        after.extend(params)
                        slot += 1
                    for cap, failed in ((len(after), 0), (len(after)-1, 0), (len(after)+1, 1)):
                        put(A, "II", 0x20001, old_z)
                        put(B, "5IB", C, cap, len(before), int(bool(prefix)), prefix or 4, failed)
                        put(C, "16I", *(before + [0xfeedbeef]*(16-len(before))))
                        put(D, "I", last)
                        call("gxLitVertex", A, xy, z, B, uv, shade, textured, D if mode != "normal" else 0)
                        assert cpu.mem_read(A, 8) == pack("II", xy, z)
                        overflow = failed or cap < len(after)
                        expected = before if overflow else after
                        state = (int(bool(prefix)), prefix or 4) if overflow else (hdr, slot)
                        assert cpu.mem_read(B, 21) == pack("5IB", C, cap, len(expected), *state, overflow)
                        assert cpu.mem_read(C, 64) == pack("16I", *(expected + [0xfeedbeef]*(16-len(expected))))
                        assert cpu.mem_read(D, 4) == pack("I", last if overflow or mode == "normal" else shade)


def gx_lists():
    # Build a separate scalar command stream, including split headers.
    for capacity in range(1, 65):
        put(A, "5IB", B, capacity, 1, 0, 4, 0)
        put(B, "65I", *([0xdeadbeef]*65))
        words = [0xdeadbeef]
        header, slot = 0, 4
        for i in range(64):
            uv, xy, z = rng.getrandbits(32), rng.getrandbits(32), rng.getrandbits(16)
            kind = rng.randrange(4)
            if kind == 0:
                call("gxCommand1", A, 0x20, uv)
                cmds = [(0x20, [uv])]
            elif kind == 1:
                call("gxCommand2", A, 0x23, xy, z)
                cmds = [(0x23, [xy, z])]
            elif kind == 3:
                cmd = rng.randrange(0x25, 0x28)
                call("gxTexturedShort", A, uv, xy, cmd)
                cmds = [(0x22, [uv]), (cmd, [xy])]
            else:
                call("gxTexturedVertex", A, uv, xy, z)
                cmds = [(0x22, [uv]), (0x23, [xy, z])]
            prev = words.copy()
            for op, params in cmds:
                if slot == 4:
                    header, slot = len(words), 0
                    words.append(0)
                words[header] |= op << (8*slot)
                slot += 1
                words.extend(params)
            assert cpu.mem_read(B+capacity*4, 4) == pack("I", 0xdeadbeef)
            if len(words) > capacity:
                assert cpu.mem_read(A+20, 1) == b"\x01"
                assert cpu.mem_read(B, 4*len(prev)) == pack(f"{len(prev)}I", *prev)
                break
            assert cpu.mem_read(A, 21) == pack("5IB", B, capacity, len(words), header, slot, 0)
            assert cpu.mem_read(B, 4*len(words)) == pack(f"{len(words)}I", *words)


def texture_cache():
    # Skip a free slot and a different dictionary before the first live hit.
    for hit in range(2, 12):
        for i in range(hit+2):
            put(A+28*i, "IHHB", 77 if i < 2 or i >= hit else 42,
                8 if i == 1 else 7, 0, 3 if i else 0)
        assert call("worldTextureIndex", A, hit, 7, 77) == 0xffffffff
        assert call("worldTextureIndex", A, hit+1, 7, 77) == hit
        assert call("worldTextureIndex", A, hit+2, 7, 77) == hit

    names = [b"Glass", b"glass", b"Wall02", b"Road_009", b"Q"*31, b"\xe0Hi", b""]
    for i, name in enumerate(names):
        put(A+40*i, "32sII", name, i, 1024)
    for name in names + [b"roof", b"RoAd", b"glaSS_2", b"Q"*32]:
        cpu.mem_write(B, name.swapcase()+b"\0")
        expected = 0x811c9dc5
        for ch in name.lower():
            expected = ((expected ^ ch)*0x01000193) & 0xffffffff
        assert call("textureHash", B) == expected
        first = next((j for j, v in enumerate(names) if v.lower() == name.lower()), -1)
        assert call("textureDirectoryIndex", A, len(names), B) == first & 0xffffffff
    for size in (0, 1, 8, 64, 320, 512):
        for trial in range(16):
            pool = []
            for i in range(size):
                state = 3 if trial == 0 else rng.randrange(5)
                refs = 0 if trial == 0 else rng.randrange(3)
                age = 0xffffffff if trial == 0 else rng.randrange(16)
                name, txd = rng.randrange(9), rng.randrange(5)
                put(A+28*i, "IHHB15xI", name, txd, refs, state, age)
                pool.append((name, txd, refs, state, age))
            counts = sum((s == 3) + ((s == 4) << 16) for _, _, _, s, _ in pool)
            assert call("worldTextureCounts", A, size) == counts
            choices = [(t, i) for i, (_, _, refs, state, t) in enumerate(pool) if state == 3 and not refs]
            assert call("worldTextureLru", A, size) == (min(choices)[1] if choices else 0xffffffff)
            name, txd = rng.randrange(10), rng.randrange(5)
            match = next((i for i, (h, d, _, s, _) in enumerate(pool) if s and h == name and d == txd), -1)
            assert call("worldTextureIndex", A, size, txd, name) == match & 0xffffffff
            ids = [rng.choice([65535, rng.randrange(size)]) for _ in range(14)] if size else []
            put(B, f"{len(ids)}H", *ids)
            for limit in (1, 2):
                pending = next((i for i in ids if i != 65535 and 1 <= pool[i][3] <= limit), -1)
                assert call("worldTexturePending", A, B, len(ids), limit) == pending & 0xffffffff

    for kind, stride, offset, state_off, sentinel in (
            ("world", 28, 0, 8, 65535), ("vehicle", 24, 4, 10, 65535), ("ped", 20, 0, 4, 255)):
        for trial in range(100):
            states = [rng.randrange(1 if trial % 3 else 0, 4) for _ in range(40)]
            hashes = [rng.randrange(8) for _ in states]
            txds = [rng.randrange(5) for _ in states]
            for i, (state, name, txd) in enumerate(zip(states, hashes, txds)):
                put(A+i*stride, "I", txd)
                put(A+i*stride+offset, "I", name)
                put(A+i*stride+state_off, "B", state)
            free = states.index(0) if 0 in states else -1
            assert call("textureStateIndex", A+state_off, 40, stride, 0) == free & 0xffffffff
            ids = [rng.choice([sentinel, rng.randrange(40)]) for _ in range(trial % 17)]
            put(B, str(len(ids))+("B" if sentinel == 255 else "H"), *ids)
            h = rng.randrange(9)
            for wanted in (0, 3 if kind == "world" else 2):
                result = next((A+i*stride for i in ids if i != sentinel and hashes[i] == h and
                               (not wanted or states[i] == wanted)), 0)
                assert call(kind+"Material", A, B, len(ids), h, wanted) == result
            if kind == "vehicle":
                expected = next((i for i in range(40) if states[i] and hashes[i] == h and txds[i] in (2, 4)),
                                ~(free if free >= 0 else 40))
                assert call("vehicleTextureIndex", A, 40, h, 2, 4) == expected & 0xffffffff


def lighting():
    from unicorn import UC_HOOK_MEM_WRITE
    for n in range(9):
        for _ in range(32):
            light = rng.randrange(32768)
            base = [rng.randrange(65536) for _ in range(n)]
            words = [C+4*i for i in range(n)]
            put(A, f"{n}I", *words)
            put(B, f"{n}H", *base)
            result = [sum((((v >> k & 31)*((light >> k & 31)+1)) >> 5) << k
                          for k in (0, 5, 10)) for v in base]
            mask = rng.randrange(1 << n)
            for i, addr in enumerate(words):
                put(addr, "I", result[i] ^ (mask >> i & 1))
            assert call("gxTintWords", A, B, n, light) == mask
            assert cpu.mem_read(C, n*4) == pack(f"{n}I", *result)
            kinds = [rng.randrange(7) for _ in range(n)]
            colours = [rng.randrange(32768) for _ in range(5)]
            put(A, f"{n}H", *(i*3+1 for i in range(n)))
            cpu.mem_write(B, bytes(kinds))
            put(D, "5H", *colours)
            for i, kind in enumerate(kinds):
                c = colours[kind-1 if 1 <= kind <= 4 else 4]
                ambient = sum(((c >> k & 31)*5 >> 3) << k for k in (0, 5, 10))
                result[i] = c | (ambient << 16)
                put(C+i*12+4, "I", result[i] ^ (mask >> i & 1))
            assert call("gxPaintWords", C, A, B, n, D) == mask
            for i, value in enumerate(result):
                assert cpu.mem_read(C+i*12+4, 4) == pack("I", value)
    writes = []

    def record(cpu, access, address, size, value, data):
        writes.append((address-E, size, value & 0xffffffff))

    hook = cpu.hook_add(UC_HOOK_MEM_WRITE, record, begin=E, end=E+31)
    for _ in range(64):
        points = [[rng.randint(-32768, 32767) for _ in range(3)] for _ in range(4)]
        put(A+2, "12h", *sum(points, []))
        u, v = rng.randint(0, 16384), rng.randint(0, 16384)
        writes.clear()
        call("gxSpriteQuad", E, A+2, u, v)
        expected = []
        for (x, y, z), uv in zip(points, (v << 16, u | v << 16, u, 0)):
            expected.extend([(0, 4, uv), (4, 4, (x & 65535) | (y & 65535) << 16), (4, 4, z & 0xffffffff)])
        assert writes == expected
    cpu.hook_del(hook)


def water_camera():
    for n in (0, 1, 37, 307):
        boxes = []
        for i in range(n):
            x, y = (rng.randint(-3000, 3000) for _ in range(2))
            box = (x, y, x + rng.randrange(512), y + rng.randrange(512))
            put(A+i*8, "4h", *box)
            put(B+i*28+25, "B", i % 2)
            boxes.append(tuple(v*128 for v in box))
        for _ in range(64):
            x, y = rng.choice(boxes)[:2] if n else (0, 0)
            x += rng.randint(-1, 1)
            y += rng.randint(-1, 1)
            put(C, "4i", x, y, x+512, y+1024)
            point = next((i for i, (l,b,r,t) in enumerate(boxes) if l <= x <= r and b <= y <= t), n)
            view = next((i for i, (l,b,r,t) in enumerate(boxes)
                         if i % 2 and x <= r and y <= t and x+512 >= l and y+1024 >= b), n)
            assert call("waterFindPoint", A, n, x, y) == point
            assert call("waterFindVisible", A, n, C, B) == view
    for k in range(256):
        xs, ys, z = [[rng.randint(-32768, 32767) for _ in range(4)] for _ in range(3)]
        put(A, "12h", *xs, *ys, *z)
        x, y = (xs[0]*128, ys[0]*128) if k % 4 == 0 else (rng.randrange(-384000, 384001), 0)
        cross = [(xs[j]-xs[i])*(y-128*ys[i]) - (ys[j]-ys[i])*(x-128*xs[i])
                 for i, j in ((0, 1), (1, 2), (2, 0))]
        assert call("waterTriangle", A, x, y) == (min(cross) >= 0 or max(cross) <= 0)
        u, v = rng.randrange(4097), rng.randrange(4097)
        a, b = [z[i]+((z[i+1]-z[i])*u >> 12) for i in (0, 2)]
        assert call("waterQuadHeight", A+16, u, v) == (a+((b-a)*v >> 12)) & 0xffffffff
        sy, cy, sp, cp = [rng.randint(-4096, 4096) for _ in range(4)]
        cam = bytearray(rng.randbytes(56))
        cpu.mem_write(A, bytes(cam))
        call("worldCameraBasis", A, sy, cy, sp, cp)
        cam[12:18] = pack("3h", -cp*sy >> 12, cp*cy >> 12, -sp)
        cam[20:26] = pack("3h", cy, sy, 0)
        cam[28:34] = pack("3h", -sp*sy >> 12, sp*cy >> 12, cp)
        assert cpu.mem_read(A, 56) == cam
        j = k % 56
        cam[j] ^= 1
        cpu.mem_write(B, bytes(cam))
        assert call("worldCameraEqual", A, B) == (18 <= j < 20 or 26 <= j < 28 or
                                                   34 <= j < 40 or 48 <= j < 52)


def weather():
    from unicorn import UC_HOOK_MEM_WRITE
    writes = []

    def record(cpu, access, address, size, value, data):
        writes.append((address-E, size, value & 0xffffffff))

    def vertex(x, y, z):
        return [(12, 4, ((x-cx)*4 & 65535) | ((z-cz)*4 & 65535) << 16),
                (12, 4, (((cy-y)*4 + 32768) % 65536 - 32768) & 0xffffffff)]

    hook = cpu.hook_add(UC_HOOK_MEM_WRITE, record, begin=E, end=E+15)
    for n in (0, 1, 24, 72):
        for width in (3584, 5120):
            cx, cy, cz = -57021, 3201, 432
            left, bottom = cx-1280, cy-2048
            put(C, "6i", -30, 4, -80, left, bottom, width)
            drops = []
            for i in range(n):
                x, y, z = [rng.randint(-90000, 90000) for _ in range(3)]
                put(A+i*12, "3i", x, y, z)
                drops.append(((x-30-left) % width+left, (y+4-bottom) % width+bottom, z-80))
            call("weatherDrift", A, n, C)
            put(C, "8i", cx, cy, cz, -60, 8, -160, 1234, 321)
            expected = []
            for i, (x, y, z) in enumerate(drops):
                assert cpu.mem_read(A+i*12, 12) == pack("3i", x, y, z)
                expected += [(0, 4, 1234)] + vertex(x,y,z) + [(0, 4, 321)] + vertex(x+60,y-8,z+160)*2
            writes.clear()
            call("weatherStreaks", E+12, A, n, C)
            assert writes == expected
            put(C, "7i", cx, cy, cz, left, bottom, width, 3)
            expected = []
            after = bytearray()
            for i, (x, y, z) in enumerate(drops):
                age = i % 10
                if i % 3 == 0:
                    x = left + width
                put(B+i*16, "3iB3x", x, y, z, age)
                if age < 8 and x < left + width:
                    r, h = 12+age*5, 20+age*3
                    expected += vertex(x,y,z) + vertex(x-r,y,z+h)*2
                    expected += vertex(x,y,z) + vertex(x+r,y+r//2,z+h)*2
                    age += 3
                elif age < 8:
                    age = 8
                after += pack("3iB3x", x, y, z, age)
            writes.clear()
            call("weatherSplashes", E+12, B, n, C)
            assert writes == expected
            if n:
                assert cpu.mem_read(B, len(after)) == after
    cpu.hook_del(hook)


def radar_rows():
    for width in (32, 64):
        put(A, "144I", *[B if i % 3 else 0 for i in range(144)])
        put(B, f"{width**2}H", *range(width**2))
        for du, dv in ((2097, 0), (-3456, 812), (741, -2391)):
            for _ in range(40):
                u, v = [rng.randint(-width, 13*width)*4096 for _ in range(2)]
                call(f"radarRow{width}", C, 256, u, v, du, dv, A, 65535)
                expected = []
                for i in range(256):
                    tx, x = divmod((u+i*du) >> 12, width)
                    ty, y = divmod((v+i*dv) >> 12, width)
                    expected.append(y*width+x if 0 <= tx < 12 and 0 <= ty < 12 and tx % 3 else 65535)
                assert cpu.mem_read(C, 512) == pack("256H", *expected)


def contact_queries():
    for k in range(256):
        limit = rng.choice((12, 32)) << 24
        pos = [rng.randrange(-3000 << 24, 3000 << 24) for _ in range(3)]
        delta = [rng.randint(-limit, limit) for _ in range(3)]
        delta[k % 3] = rng.choice((-limit, limit, limit+1, -limit-1, 1 << 32, -(1 << 32)))
        put(A, "3q", *pos)
        put(B, "3q", *[p-d for p, d in zip(pos, delta)])
        ok = max(map(abs, delta)) <= limit
        assert call("vehPairDelta", A, B, limit, C) == ok
        if ok:
            assert cpu.mem_read(C, 12) == pack("3i", *delta)

        n = k % 11
        base = [rng.randint(-2**26, 2**26) for _ in range(3)]
        put(A, "3i", *base)
        radius = rng.randint(1, 2**24)
        gaps = []
        for i in range(n):
            r = rng.randint(1, 2**24)
            off = [rng.randint(-2**26, 2**26) for _ in range(3)]
            if i == n//2:
                off = [radius+r+k%3-1, 0, 0]
            put(B+i*12, "3i", *[a+b for a,b in zip(base, off)])
            put(C+i*4, "i", r)
            gaps.append(sum(v*v for v in off) - (radius+r)**2)
        for name, inclusive in (("vehSphereTouch", True), ("vehSphereOverlap", False)):
            first = next((i for i,g in enumerate(gaps) if g < int(inclusive)), n)
            assert call(name, A, radius, B, C, n) == first

        end = [rng.randint(-2**26, 2**26) for _ in range(3)]
        put(B, "3i", *end)
        t = rng.randrange(65537)
        call("vehWheelContact", A, B, t, C)
        assert cpu.mem_read(C, 12) == pack("3i", *[a+((b-a)*t >> 16) for a,b in zip(base,end)])
        normal = [rng.randint(-4096,4096) for _ in range(3)]
        point = [base[0]+k-128, base[1]-64, 0]
        put(C, "3i", *point)
        put(D+2, "3h", *normal)
        near = abs(k-128)+64 < 192
        assert call("vehWheelPlane", A, B, C, D+2, E) == near
        if near:
            terms = [sum((b-a)*v for a,b,v in zip(base, p, normal)) for p in (point,end)]
            assert cpu.mem_read(E, 16) == pack("2q", *terms)
        call("colPlanePoint", A, D+2, k, C)
        assert cpu.mem_read(C, 12) == pack("3i", *[a-(v*k >> 12) for a,v in zip(base,normal)])
        diffs = [a-b for a,b in zip(base,end)]
        for out in (C, 0):
            assert call("colDeltaSquared", A, B, out) == sum(d*d for d in diffs) & 0xffffffff
            high = cpu.reg_read(arm.UC_ARM_REG_R1)
            assert high == sum(d*d for d in diffs) >> 32
        assert cpu.mem_read(C, 12) == pack("3i", *diffs)

        mask = rng.getrandbits(k%33)
        put(C, "4i", -300, 150, 500, 400)
        expected = 0
        for i in range(32):
            x = rng.choice((-301,-300,200,201))
            y = rng.choice((149,150,550,551))
            put(A+i*16, "2h", x, y)
            if -300 <= x <= 200 and 150 <= y <= 550:
                expected |= 1 << i
        assert call("pedNearMask", A, mask, C) == mask & expected


def animation_tracks():
    for stride in (10, 16):
        for frames in (1, 2, 17, 255, 300):
            for final in (0, 2048, 4096, 8192, 8193, -32768):
                times = [i*3-5 for i in range(frames)]
                if frames > 1:
                    times[-1] = times[-2]
                for i, t in enumerate(times):
                    q = [final]*4 if final == -32768 else [0, 0, 0, final]
                    put(A+stride*i, "5h", *q, t)
                n = frames - int(frames > 1 and not 2048 <= final <= 8192)
                for cursor, time in ((0, -10), (1, 0), (255, 121), (0, 1000)):
                    put(B, "B", cursor)
                    i = cursor if cursor < n else 0
                    while i+1 < n and times[i+1] <= time:
                        i += 1
                    assert call("animKeyPair", A, frames, stride, B, time) == A+i*stride
                    assert cpu.reg_read(arm.UC_ARM_REG_R1) == A+min(i+1,n-1)*stride
                    assert cpu.mem_read(B, 1) == bytes([i & 255])
    for n in (0, 1, 16, 64):
        tags = [rng.randint(-1, 7) for _ in range(n)]
        mapped = []
        for i in range(n):
            parent, tag = rng.randint(-1, i), rng.randint(-1, 12)
            put(A+i*4, "2h", parent, tag)
            put(B+i*4, "2h", -1, tags[i])
            fallback = mapped[parent] if 0 <= parent < i else 0
            mapped.append(tags.index(tag) if tag >= 0 and tag in tags else fallback)
        cpu.mem_write(C, bytes(65))
        call("skinRemapNodes", A, n, B, n, C)
        assert cpu.mem_read(C, n+1) == bytes(mapped+[0])
        cpu.mem_write(D, bytes(260))
        for t in range(8):
            call("animMapTrack", B, n, t, D, A+t*4)
        assert cpu.mem_read(D, 4*n+4) == pack(f"{n+1}I", *[A+4*t if t >= 0 else 0 for t in tags], 0)


def animation_world():
    def product(a, b):
        return [sum(a[3*r+k]*b[3*k+c] >> 12 for k in range(3)) + (b[9+c] if r == 3 else 0)
                for r in range(4) for c in range(3)]

    def check(addr, mats):
        for i, mat in enumerate(mats):
            assert cpu.mem_read(addr+i*48, 48) == pack("12i", *mat)

    for n in (0, 1, 12, 64):
        parents = [-1 if i % 11 == 0 else rng.randrange(i) for i in range(n)]
        local, world, poses = [], [], []
        for i, parent in enumerate(parents):
            put(A+4*i, "2h", parent, i)
            m = [rng.randint(-2400, 2400) for _ in range(12)]
            local.append(m)
            put(B+48*i, "12i", *m)
            world.append(m if parent < 0 else product(m, world[parent]))
        call("animBindWorld", A, n, C, B)
        check(C, world)
        call("animSkinWorld", B, C, D, n)
        check(D, [product(m,w) for m,w in zip(local,world)])
        for i in range(n):
            axis = i % 4
            q = [4096 if k == axis else 0 for k in range(4)]
            a, b = [[rng.randint(-8192, 8192) for _ in range(3)] for _ in range(2)]
            put(B+i*28, "7i", *q, *a)
            put(D+i*28, "7i", *[-v for v in q], *b)
            rot = [(4096 if axis in (3, k//3) else -4096) if k % 4 == 0 else 0 for k in range(9)]
            poses.append((rot, a, b))
        for w in (4096, 1234):
            expected = []
            for parent, (rot, a, b) in zip(parents, poses):
                m = rot + [(x*w+y*(4096-w)) >> 12 for x,y in zip(a,b)]
                expected.append(m if parent < 0 else product(m, expected[parent]))
            call("animPoseWorld", A, n, E, B, 0 if w == 4096 else D, w)
            check(E, expected)


def skin_vertices():
    put(A, "2I", 0, 65536)
    prev = None
    for i in range(512):
        xyz = [rng.getrandbits(16) for _ in range(3)]
        if i % 4:
            xyz[i%4-1] = prev[i%4-1]
        x,y,z = xyz
        xy = x | y << 16
        pair = call("gxSkinEncode", A, xy, z)
        cmd = cpu.reg_read(arm.UC_ARM_REG_R1)
        assert (cmd, pair) == vertex_command(prev, xyz)[:2]
        assert cpu.mem_read(A, 8) == pack("2I", xy, z)
        prev = xyz

    # Reconstruct coordinates from the actual FIFO word at signed boundaries.
    local = random.Random(512)
    for i in range(1024):
        prev = [local.randrange(-32000, 32000) for _ in range(3)]
        delta = [local.choice([-513, -512, -1, 1, 511, 512]) for _ in range(3)]
        xyz = [(v+d) & 65535 for v,d in zip(prev, delta)]
        if i % 4 == 0:
            xyz = [local.randrange(1024)*64 for _ in range(3)]
        prev = [v & 65535 for v in prev]
        put(A, "2I", prev[0] | prev[1] << 16, prev[2])
        xy, z = xyz[0] | xyz[1] << 16, xyz[2]
        word = call("gxSkinEncode", A, xy, z)
        cmd = cpu.reg_read(arm.UC_ARM_REG_R1)
        assert (cmd, word) == vertex_command(prev, xyz)[:2]
        values = [(word >> shift) & 1023 for shift in (0,10,20)]
        if cmd == 0x24:
            assert [v*64 for v in values] == xyz
        elif cmd == 0x28:
            assert [(v + ((d+512) % 1024 - 512)) & 65535 for v,d in zip(prev,values)] == xyz
        assert cpu.mem_read(A, 8) == pack("2I", xy, z)


def model_slots():
    mask = 0xffffffff
    for n in (0, 1, 2, 8, 192, 320):
        for k in range(16):
            frame = 2 if k % 2 else 123456
            drawn = (frame - 2) & mask
            steady = k % 3 != 0
            states = [rng.randrange(5) for _ in range(32)]
            for i, state in enumerate(states):
                put(B+28*i+8, "B", state)
            free, read, parse, evict, queued = [], [], [], [], []
            ready = loading = 0
            for i in range(n):
                state = rng.randrange(5)
                age = rng.randrange(8)
                last = (frame-age) & mask
                priority = rng.choice((-2**31, -4, 0, 1023, 1024, 2**31-1))
                ids = [rng.choice((65535, rng.randrange(32))) for _ in range(rng.randrange(13))]
                done = rng.choice((0, 8, 16))
                addr = A+72*i
                put(addr+2, "BB", state, len(ids))
                put(addr+24, "Ii", last, priority)
                put(addr+36, "II", 16, done)
                put(addr+48, "12H", *ids, *([65535]*(12-len(ids))))
                ready += state == 3
                loading += state in (1, 2)
                if state == 0:
                    free.append(i)
                if state == 1:
                    (parse if done == 16 else read).append((priority, i))
                if state == 2 and priority < 2**31-1:
                    for tex in ids:
                        if tex != 65535 and states[tex] == 1:
                            queued.append((priority, i, tex))
                            break
                if state == 3 and (last == drawn or (steady and age <= 3 and priority < 1024)):
                    continue
                if state in (3, 4) and age > 1:
                    evict.append((last, -priority, i))
            assert call("worldFreeSlot", A, n) == min(free, default=mask)
            assert call("worldSlotCounts", A, n) == ready + (loading << 16)
            assert call("worldReadSlot", A, n) == min(read, default=(mask,))[-1]
            assert call("worldParseSlot", A, n) == min(parse, default=(mask,))[-1]
            assert call("worldEvictionSlot", A, n, frame, drawn, steady) == min(evict, default=(mask,))[-1]
            assert call("worldQueuedTexture", A, n, B) == min(queued, default=(mask,))[-1]


def map_geometry():
    def rotation(first, second, count):
        if len(set(first)) != 3:
            return -1, -1
        for r in range(3):
            for j in range(3):
                if second[j] == first[(r+2)%3] and second[(j+1)%3] == first[(r+1)%3]:
                    d = second[(j+2)%3]
                    return (r, d) if d < count and d not in first else (-1, -1)
        return -1, -1

    # Every cyclic rotation, reversed edge, degenerate and out-of-range tip.
    for edge in [(1, 2), (2, 1)]:
        for i in range(6**3):
            face = [i % 6, i // 6 % 6, i // 36]
            tip = next((face[j-1] for j in range(3)
                        if (face[j], face[(j+1) % 3]) == edge), -1)
            want = tip if tip < 5 and tip not in edge else -1
            put(B+2, "3H", *face)
            assert call("worldStripNext", B+2, *edge, 5) == want & 0xffffffff

    for i in range(768):
        first = [rng.randrange(5) for _ in range(3)]
        second = [rng.randrange(6) for _ in range(3)]
        if i % 2:
            first = [1, 2, 3]
            second = [first[(i+2)%3], first[(i+1)%3], 4]
            j = (i//3) % 3
            second = second[j:] + second[:j]
        put(A, "4i", *first, -1)
        put(B+2, "3H", *second)
        r, d = rotation(first, second, 5)
        assert call("worldStripPair", A, B+2, 5) == r & 0xffffffff
        assert cpu.mem_read(A, 16) == pack("4i", *first, d)
        n = i % 5
        u, v = [[rng.randint(-80000, 80000) for _ in range(4)] for _ in range(2)]
        su, sv = min(u) & -1024, min(v) & -2048
        put(A, "4i", *u)
        put(B, "4i", *v)
        call("worldPackUV", A, B, su, sv, n)
        expected = [min(x-su, 32767) | min(y-sv, 32767) << 16 for x,y in zip(u[:n],v[:n])]
        assert cpu.mem_read(A, 16) == pack(f"{n}I{4-n}i", *expected, *u[n:])
        assert cpu.mem_read(B, 16) == pack("4i", *v)


def visibility_history():
    # Deliberately collide in the last bucket to exercise wrapping.
    drawn = [0]*512
    cpu.mem_write(A, bytes(2048) + b"tail")
    pointers = [B+40*i for i in range(382)]
    last = [p for p in range(B+16000, B+65536, 4)
            if (((p >> 2)*2654435761 & 0xffffffff) >> 23) == 511][:2]
    assert len(last) == 2
    for p in last + last + pointers:
        assert call("worldWasDrawn", A, p) == (p in drawn)
        slot = ((p >> 2)*2654435761 & 0xffffffff) >> 23
        while drawn[slot] not in (0, p):
            slot = (slot+1) % 512
        drawn[slot] = p
        call("worldMarkDrawn", A, p)
        assert call("worldWasDrawn", A, p)
    assert cpu.mem_read(A, 2052) == pack("512I", *drawn) + b"tail"
    assert not call("worldWasDrawn", A, D)
    for p in pointers:
        assert call("worldWasDrawn", A, p)

    entries = bytearray(8192)
    cpu.mem_write(A, bytes(entries))
    for generation in (65535, 1, 2):
        keys = set()
        for i in range(384):
            pos = (i*4096, -i*256, i % 7)
            model = i % 41
            put(B, "3i", *pos)
            assert not call("worldHdDrawn", A, B, model, generation)
            h = ((pos[0]*73856093 ^ pos[1]*19349663 ^ pos[2]*83492791 ^
                  model*2654435761) & 0xffffffff) >> 23
            while h in keys:
                h = (h+1) % 512
            keys.add(h)
            entries[16*h:16*h+16] = pack("3i2H", *pos, model, generation)
            call("worldMarkHd", A, B, model, generation)
            call("worldMarkHd", A, B, model, generation)
            assert call("worldHdDrawn", A, B, model, generation)
            assert not call("worldHdDrawn", A, B, model+1, generation)
        assert cpu.mem_read(A, len(entries)) == entries
    for n in (1, 2, 19, 384):
        keys = [rng.randint(0, 20) for _ in range(n)]
        for i, key in enumerate(keys):
            put(C+8*i+4, "I", key | ((i % 12) << 18) | ((7-i % 8) << 29))
        assert call("worldWeakestVisible", C, n) == keys.index(min(keys))


def ground_queries():
    from unicorn import UC_HOOK_MEM_WRITE

    def record(cpu, access, address, size, value, data):
        writes.append((address, size, value & 0xffffffff))

    writes = []
    hook = cpu.hook_add(UC_HOOK_MEM_WRITE, record, begin=E, end=E+31)
    for k in range(320):
        xyz = [rng.uniform(-3200, 3200) for _ in range(6)]
        if k % 2:
            xyz[3:5] = xyz[:2]
        if k % 5 == 0:
            xyz[:3] = [0., -1/128, -1e-38]
        if k == 0:
            xyz[3:] = [16777215., -16777216., .0078125]
        raw = pack("6f", *xyz)
        cpu.mem_write(A, raw)
        call("colRayCu", A, A+12, B, B+12)
        assert cpu.mem_read(B, 24) == pack("6i", *(int(x*128) for x in struct.unpack("<6f", raw)))

        put(A, "3I", B, B+6, B+12)
        writes.clear()
        expected = []
        for i in range(3):
            x,y,z = [rng.randrange(-32768, 32768) for _ in range(3)]
            put(B+6*i, "3h", x,y,z)
            expected.extend([(E,4,(x&65535) | ((y&65535)<<16)), (E,4,z & 0xffffffff)])
        call("gxGroundFace", E, A)
        assert writes == expected

        lo = [-10, -50, -12]
        hi = [10, 50, 12]
        put(C, "6i", *lo, *hi)
        count = k % 33
        mask = 0
        for i in range(count):
            low = [rng.choice([a-10, b, b+1, -2147483648]) for a,b in zip(lo,hi)]
            high = [max(x,rng.choice([a-1, a, b+1, 2147483647])) for x,a,b in zip(low,lo,hi)]
            put(A+64*i+40, "6i", *low, *high)
            if all(x <= b and y >= a for x,y,a,b in zip(low,high,lo,hi)):
                mask |= 1 << i
        assert call("colNearMask", A, count, C, C+12) == mask
        # Focused lists may skip records. Push-out moves the query before
        # the next search, so a mask computed at the start would be stale.
        for name, indices in (("colSphereNear", range(count)),
                              ("colSphereFocus", range(0, count, 2))):
            for j, index in enumerate(indices):
                put(B+4*j, "I", A+64*index)
            start = 0
            while start <= len(indices):
                centre = [start-10, 50-start, start]
                radius = k % 13
                put(E, "3i", *centre)
                expected = len(indices)
                for j in range(start, len(indices)):
                    box = struct.unpack("<6i", cpu.mem_read(A+64*indices[j]+40, 24))
                    if all(x-radius <= h and x+radius >= l for x,l,h in zip(centre,box,box[3:])):
                        expected = j
                        break
                ptr = A+64*start if name == "colSphereNear" else B+4*start
                assert call(name, ptr, len(indices)-start, E, radius) == expected-start
                start = expected+1

        # Include a 51-level chain to exercise the original 48-slot stack limit.
        deep = k % 11 == 0
        tree = []
        for i in range(103 if deep else 63):
            if deep:
                a,b = (i+1, i+52) if i < 51 else (i, 0x8001)
            else:
                a,b = (2*i+1, 2*i+2) if i < 31 else (rng.randrange(65536), 0x8000 | rng.randrange(7))
            low = [-12,-50,-12]
            high = [12,50,12]
            if not deep and rng.randrange(4) == 0:
                j = rng.randrange(3)
                low[j] = hi[j] + rng.choice([0,1])
                high[j] = low[j]+1
            put(A+16*i, "6h2H", *low, *high, a,b)
            tree.append((all(x <= y for x,y in zip(low,hi)),a,b))
        stack = [0]
        put(D, "IH", 1, 0)
        cpu.mem_write(D+100, b"tail")
        while stack:
            leaf = 0
            while stack:
                overlap,a,b = tree[stack.pop()]
                if not overlap:
                    continue
                if b & 0x8000:
                    leaf = a | (b << 16)
                    break
                if len(stack) <= 46:
                    stack.extend([b,a])
            assert call("colNextLeaf", A, C, C+12, D) == leaf
            assert cpu.mem_read(D,4+len(stack)*2) == pack(f"I{len(stack)}H", len(stack), *stack)
        assert call("colNextLeaf", A, C, C+12, D) == 0
        assert cpu.mem_read(D+100,4) == b"tail"
    cpu.hook_del(hook)


def sector_visibility():
    local = random.Random(946)
    for i in range(240):
        eye = [local.randint(-50000, 50000) for _ in range(3)]
        axes = [local.randint(-4096, 4096) for _ in range(12)]
        limits = [3153, 2365, 5170, 4730]
        view = local.choice([0, 640, 2240, 32768, 60000])
        enabled = i % 3 != 0
        put(A, "3i12hII4h", *eye, *axes, enabled, view, *limits)
        visible = []
        for j in range(24):
            delta = [local.randint(-18000, 18000) for _ in range(3)]
            radius = local.choice([0, 800, 4000, 18000, 32128, 65535])
            if j < 6:
                delta = [0, [16384, -16384, 16385, -16385, view, 640][j], 0]
                radius = 0
            center = [x+y for x,y in zip(eye,delta)]
            count, used = local.randrange(4), local.randrange(2)
            put(B+j*28+4, "HBBI4i", count, used, 255, 0, *center, radius)
            d2 = sum(v*v for v in delta)
            if not used or not count or max(map(abs,delta)) > 16384 or d2 > (view+radius)**2:
                continue
            z,x,y = [sum(v*w for v,w in zip(delta,axes[k:k+3])) >> 12 for k in (0,4,8)]
            inside = z > -radius and all(abs(v) <= (z*limits[k] >> 12)+(radius*limits[k+2] >> 12)
                                         for k,v in enumerate((x,y)))
            if not enabled or d2 <= (640+radius)**2 or inside:
                visible.append(j)
        for stride in (1,4):
            start = i % stride
            for j in [n for n in visible if n % stride == start] + [None]:
                if start >= 24:
                    assert j is None
                    break
                found = call("worldNextVisibleSector", A, B+28*start, B+28*24, 28*stride)
                assert found == (B+28*j if j is not None else 0), (i, start, stride, j, found)
                if j is not None:
                    start = j + stride


def world_display_lists():
    local = random.Random(702)
    for count in (*range(18), 31, 4095):
        words = [local.getrandbits(32) for _ in range(count)]
        put(A, f"{count}I", *words)
        seed = 0x4c584744 ^ local.randrange(65536)
        value = seed
        for word in words:
            value = ((value << 5) & 0xffffffff) ^ (value >> 27) ^ word
        assert call("worldGxChecksum", A, count, seed) == value
    for size in (1, 2, 255, 256, 257, 1023, 1024, 1025, 4096):
        group = 4 if size <= 256 else 3 if size <= 1024 else 2
        table = [local.getrandbits(32) for _ in range(size)]
        put(A, f"{size}I", *table)
        for count in (0, 1, 2, 3, 4, 5, 11, 4096):
            indices = [local.randrange(size) for _ in range(count)]
            if count:
                indices[-1] = size-1
            codes = [0]*((count+group-1)//group)
            for k, index in enumerate(indices):
                codes[k//group] |= index << ((k%group)*(32//group))
            if codes:
                put(A+size*4, f"{len(codes)}I", *codes)
            put(B+count*4, "I", 0xdeadbeef)
            assert call("worldExpandGx", B, A, count, size)
            expected = [table[index] for index in indices]+[0xdeadbeef]
            assert cpu.mem_read(B, 4*len(expected)) == pack(f"{len(expected)}I", *expected)
        if size < (1 << (32//group)):
            for lane in range(group):
                put(A+size*4, "I", size << (lane*(32//group)))
                put(B, "I", 0xdeadbeef)
                assert not call("worldExpandGx", B, A, group, size)
                assert cpu.mem_read(B, 4) == pack("I", 0xdeadbeef)
                # The same invalid index in unused padding must be ignored.
                assert call("worldExpandGx", B, A, lane, size)
            put(A+size*4, "I", size)
            put(B, "I", 0xdeadbeef)
            assert not call("worldExpandGx", B, A, 1, size)
            assert cpu.mem_read(B, 4) == pack("I", 0xdeadbeef)


def stream_submission():
    from unicorn import UC_HOOK_MEM_WRITE

    for i in range(200):
        left, top = rng.randint(-120, 120), rng.randint(-120, 120)
        put(B, "2i", left, top)
        rows = [0]*32
        totals = 0
        count = i % 97
        for k in range(count):
            x, y, used = rng.randint(-6, 36), rng.randint(-6, 36), rng.randrange(2)
            instances = rng.randrange(100) + (65500 if k % 7 == 0 else 0)
            instances &= 0xffff
            put(A+28*k, "hhHBB", x+left, y+top, instances, used, 0xff)
            if used:
                totals += 1 + (instances << 16)
            if used and 0 <= x < 32 and 0 <= y < 32:
                rows[y] |= 1 << x
        cpu.mem_write(C, bytes(128))
        assert call("worldSectorRows", A, count, B, C) == (totals & 0xffffffff)
        assert cpu.mem_read(C, 128) == pack("32I", *rows)

        # Compare the full order including empty, full and partly resident rings.
        radius = i % 16
        if i % 3 == 0:
            rows = [0xffffffff if (y+i) % 3 else 0x55555555 for y in range(32)]
            put(C, "32I", *rows)
        for ring in range(radius+1):
            low, high = radius-ring, radius+ring
            expected = [(x, y) for y in range(low, high+1) for x in range(low, high+1)
                        if max(abs(x-radius), abs(y-radius)) == ring and not rows[y] & (1 << x)]
            actual, first = [], low
            while True:
                mask = call("worldSectorNextRow", C, radius, ring, first)
                if not mask:
                    break
                y = cpu.reg_read(arm.UC_ARM_REG_R1)
                assert first <= y <= high
                actual.extend((x, y) for x in range(32) if mask & (1 << x))
                first = y+1
            assert actual == expected

        words = rng.choice([0, 1, 10, 16])
        staged = sorted(rng.sample(range(words*32), min(words*32, i % 9)))
        masks = [0]*words
        for n in staged:
            masks[n//32] |= 1 << (31-n%32)
        if words:
            put(A, f"{words}I", *masks)
        for start in [0, 1, 31, 32, 33, words*32, rng.randrange(514)] + staged:
            expected = next((n for n in staged if n >= start), 0xffffffff)
            assert call("worldNextUpload", A, words, start) == expected

        area, active, legacy, models = rng.randrange(4), rng.randrange(256), i%2, rng.randrange(1, 500)
        put(B, "4I", area, active, legacy, models)
        expected = bytearray()
        ipls = height = 0
        for k in range(count):
            pos = [rng.randrange(-100000, 100000) for _ in range(3)]
            matrix = [rng.randrange(-32768, 32768) for _ in range(9)]
            if not k:
                matrix[1] = -32768
            model, lod, link = rng.randrange(600), rng.randrange(65536), rng.randrange(65536)
            region, flag = rng.choice([area, 13, 9]), rng.choice([0, 1, 16, 128, 255])
            put(A+40*k, "3i9h5H", *pos, *matrix, model, lod, link, region, flag)
            flag = 0 if legacy else flag
            ipls |= flag
            if region not in (area, 13) or (flag and not flag & active):
                continue
            for j in range(0,9,3):
                matrix[j+1], matrix[j+2] = matrix[j+2], (-matrix[j+1]+32768)%65536-32768
            height += pos[2] >> 8
            expected += pack("3i9h5H", *pos, *matrix, model if model < models else 0, lod, link, region, flag)
        summary = ipls << 16 | len(expected)//40
        cpu.mem_write(C+len(expected), b"stop")
        assert call("worldSectorInstances", A, count, 0, B) == summary
        assert cpu.reg_read(arm.UC_ARM_REG_R1) == 0
        assert call("worldSectorInstances", A, count, C, B) == summary
        assert cpu.reg_read(arm.UC_ARM_REG_R1) == (height & 0xffffffff)
        assert cpu.mem_read(C, len(expected)+4) == expected+b"stop"

    writes = []

    def record(cpu, access, address, size, value, data):
        writes.append((address, size, value & 0xffffffff))

    hook = cpu.hook_add(UC_HOOK_MEM_WRITE, record, begin=E, end=E+63)
    for i in range(150):
        values = [rng.getrandbits(32) for _ in range(12)]
        put(A, "12I", *values)
        writes.clear()
        call("gxMultiply43", E, A)
        assert writes == [(E, 4, v) for v in values]
        axis, sn, cs = i%3, rng.randint(-4096,4096), rng.randint(-4096,4096)
        u, v = (axis+1)%3, (axis+2)%3
        m = [0]*9
        m[axis*4] = 4096
        m[u*4] = m[v*4] = cs
        m[u*3+v], m[v*3+u] = sn, -sn
        writes.clear()
        call("gxAxisRotation", E, axis, sn, cs)
        assert writes == [(E, 4, x & 0xffffffff) for x in m]
    cpu.hook_del(hook)


def render_submission():
    # Flags must travel with the instance without affecting sort order.
    for n in (0, 1, 2, 4, 5, 10, 11, 23, 24, 57, 58, 132, 133, 301, 302, 384):
        for mode in range(4):
            rows = [(i, rng.randrange(65536), rng.randrange(12), rng.randrange(8),
                     rng.randrange(1 << 18)) for i in range(n)]
            if mode == 1:
                rows = [(i, i, 0, 7, 32) for i in range(n)]
            if mode >= 2:
                rows.sort(key=lambda r: (r[2], r[4]), reverse=mode == 3)
            data = b"".join(pack("2I", i, k | (band << 18) | (flags << 29))
                            for i, _, band, flags, k in rows)
            cpu.mem_write(B-4, b"left" + data + b"tail")
            call("worldSortVisible", B, n)
            assert cpu.mem_read(B-4, 4) == b"left" and cpu.mem_read(B+8*n, 4) == b"tail"
            got = list(struct.iter_unpack("<2I", cpu.mem_read(B, 8*n)))
            assert sorted(got) == sorted(struct.iter_unpack("<2I", data))
            keys = [rank & 0x1fffffff for _, rank in got]
            assert keys == sorted(keys, reverse=True)
    for flags in range(8):
        for margin in (48, 96, 192):
            for tris in (0, 1, 95, 96, 97, 384, 1984, 2048, 65535):
                for budget in (0, 1600, 2000):
                    limit = budget-65 if flags & 2 else min(
                        budget-tris//2-(0 if flags & 1 else margin), 1984-tris)
                    assert call("worldPolygonLimit", budget, tris, flags, margin) == limit & 0xffffffff

    # Simulate busy DMA channels and completion, recording all register writes.
    from unicorn import UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE
    fifo = 0xbc400000
    for counts in ([0], [1], [1024, 0, 9, 23], [0, 8, 0]):
        writes, expected = [], []
        busy = {E+8+12*i: 2 for i in range(4)}

        def read(uc, access, addr, size, value, user):
            assert addr in busy and size == 4
            put(addr, "I", 0x80000000 if busy[addr] else 0)
            if busy[addr]:
                busy[addr] -= 1

        def write(uc, access, addr, size, value, user):
            assert size == 4 and not any(busy.values())
            writes.append((addr-E, value))
            if addr == E+8:
                busy[addr] = 3

        for i, count in enumerate(counts):
            base = A + 8192*i
            put(base, "II", base+8192 if i+1 < len(counts) else 0, count)
            if count:
                expected.extend([(0, base+8), (4, 0x4000400), (8, fifo | count)])
        rh = cpu.hook_add(UC_HOOK_MEM_READ, read, begin=E, end=E+47)
        wh = cpu.hook_add(UC_HOOK_MEM_WRITE, write, begin=E, end=E+47)
        call("gxSubmitLists", A+4, A+8192 if len(counts) > 1 else 0, E, fifo)
        assert writes == expected
        writes.clear()
        segmented = len(counts) > 1
        call("gxSubmitWorld", A if segmented else A+4, segmented, E, fifo)
        cpu.hook_del(rh)
        cpu.hook_del(wh)
        assert writes == expected and (not expected or not any(busy.values()))


def render_visibility():
    from unicorn import UC_HOOK_MEM_WRITE
    writes = []

    def record(cpu, access, address, size, value, data):
        writes.append((address, size, value & 0xffffffff))

    def inside(delta, r):
        z, x, y = [sum(a*b for a,b in zip(axis, delta)) >> 12 for axis in axes]
        return (z > -r and abs(x) <= (z*tx >> 12)+(r*sx >> 12)
                and abs(y) <= (z*ty >> 12)+(r*sy >> 12))

    hook = cpu.hook_add(UC_HOOK_MEM_WRITE, record, begin=E, end=E+63)
    for i in range(1024):
        eye = [rng.randint(-48000, 48000) for _ in range(3)]
        axes = [[rng.randint(-4096, 4096) for _ in range(3)] for _ in range(3)]
        tx, ty, sx, sy = [rng.randint(1000, 6000) for _ in range(4)]
        view, hour = rng.randint(1000, 5000), i % 24
        frustum = i % 4 != 0
        put(A, "3i", *eye)
        for j, axis in enumerate(axes):
            put(A+12+8*j, "4h", *axis, 32767)
        delta = [rng.randint(-2500, 2500) for _ in range(3)]
        radius, draw = rng.randrange(140), rng.randrange(240)
        lod, switch, linked = i % 2, rng.randrange(256), rng.choice((1, 3, 65535))
        on, off = rng.choice(((0, 0), (6, 18), (18, 6)))
        if i < 96:
            # Either side of the linked switch, view range and maximum reach.
            on = off = 0
            linked, switch, draw = 1, 100, 30
            view = (140, 70, 1536, 1537)[i//24]*16
            radius = 0
            delta = [min(view, (draw if lod else switch)*16)+i%3-1, 0, 0]
        put(A+36, "B3xi4hi", frustum, view, tx, ty, sx, sy, hour)
        pos = [(a+b)*256+rng.randrange(256) for a,b in zip(eye,delta)]
        basis = [rng.randint(-4096,4096) for _ in range(9)]
        put(B, "3i9h3H", *pos, *basis, 77, switch | lod << 15, linked)
        put(C, "2H2B", draw, radius, on, off)
        r = radius*16
        reach = view+r
        dd = min(24576, r+16*(max(draw,switch) if not lod and linked < 3 else draw))
        d2 = sum(x*x for x in delta)
        visible = (on <= hour < off if on < off else hour >= on or hour < off)
        expected = 0xffffffff
        if visible and reach <= 24576 and d2 <= min(reach, dd)**2:
            expected = d2 | (0 if not frustum or inside(delta,r) else 1 << 31)
        actual = call("worldInstanceTest", A, B, C, 3)
        assert actual == expected, (i, delta, expected, actual, view, pos, eye, frustum, on, off, hour)

        center = [rng.randint(-8000000,8000000) for _ in range(3)]
        put(C, "3i", *center)
        call("worldSphereCenter", A, B, C, D)
        dots = [sum(a*b for a,b in zip(center,basis[j::3])) for j in range(3)]
        shifted = [a+(b >> 20) for a,b in zip(delta,(dots[0],-dots[2],dots[1]))]
        assert cpu.mem_read(D, 12) == pack("3i", *shifted)
        assert call("worldWideFrustum", A, *shifted, r) == inside(shifted,r)
        lo = call("worldCenterD2", C)
        assert lo + (cpu.reg_read(arm.UC_ARM_REG_R1) << 32) == sum(v*v for v in center)
        e = i % 14
        writes.clear()
        call("worldSubmitMatrix", E, B, e, A)
        matrix = [b << e for b in basis] + [pos[0]-eye[0], pos[2]-eye[2], eye[1]-pos[1]]
        assert writes == [(E, 4, x & 0xffffffff) for x in matrix]
        writes.clear()
        cs, sn = basis[:2]
        call("worldDoorMatrix", E, B, e, A, cs, sn)
        for k in range(0, 9, 3):
            x, y, z = basis[k:k+3]
            matrix[k] = ((x*cs+z*sn) >> 12) << e
            matrix[k+2] = ((z*cs-x*sn) >> 12) << e
        assert writes == [(E, 4, x & 0xffffffff) for x in matrix]
    cpu.hook_del(hook)


def driving_kernels():
    def bits(x):
        return struct.unpack("<I", pack("f", x))[0]

    def single(x):
        return struct.unpack("<f", pack("f", x))[0]

    for i in range(256):
        a, b = [[rng.randint(-32768, 32767) for _ in range(3)] for _ in range(2)]
        if i < 4:
            a, b = [0]*3, [8, 0, i+3]
        put(A, "3h", *a)
        put(B, "3h", *b)
        call("routePosition", A, C)
        assert cpu.mem_read(C, 12) == pack("3f", *(x/8 for x in a))
        dx, dy, dz = (x-y for x, y in zip(a, b))
        for limit in (64, 4096):
            assert call("routeLink", A, B, limit) == (dx*dx+dy*dy >= max(limit, 4*dz*dz))
        data = sorted((rng.randrange(8), j) for j in range(i % 16))
        d = rng.randrange(8)
        for j, row in enumerate(data):
            put(A+8*j, "fI", *row)
        call("routeInsert", A, len(data), bits(d), 99)
        expected = sorted(data + [(d, 99)])
        assert cpu.mem_read(A, 8*len(expected)) == b"".join(pack("fI", *row) for row in expected)
        stop = (3, 4, 6, 7)[i % 4]
        gap = single(rng.choice([stop, stop+2, rng.uniform(0, 15)]))
        cruise = single(rng.uniform(0, .4))
        turn = single(rng.uniform(0, .1))
        speed = single(rng.uniform(-.1, .3))
        target = min(turn, cruise, 0 if gap < stop else single(.025) if gap < stop+2 else cruise)
        assert call("trafficTarget", *map(bits, (gap, stop, turn, cruise))) == bits(target)
        assert call("trafficBrake", *map(bits, (gap, stop, speed, target))) == (gap < stop or speed > target)
        assert call("trafficSteer", bits(speed), bits(turn)) == bits(max(-turn, min(speed, turn)))
        delta = single(target-speed)
        cap = single(.006)
        signed = single(speed + max(-cap, min(cap, delta)))
        assert call("trafficSignedAdvance", bits(speed), bits(delta), bits(cap)) == bits(signed)
        step = max(single(-.005), min(single(.003), delta))
        expected = max(0, min(single(speed+step), cruise))
        assert call("trafficAdvance", bits(speed), bits(delta), bits(cruise)) == bits(expected)


def batch_queries():
    for count in range(33):
        for _ in range(6):
            a, b = [[rng.randint(-600, 600) for _ in range(3)] for _ in range(2)]
            lo, hi = [list(map(op, a, b)) for op in (min, max)]
            put(A, "3i", *a)
            put(B, "3i", *b)
            call("colSegmentBounds", A, B, C, D)
            assert cpu.mem_read(C, 12) == pack("3i", *lo)
            assert cpu.mem_read(D, 12) == pack("3i", *hi)
            for kind in ("Boxes", "Spheres", "Focus", "Buildings"):
                first = count
                for i in range(count):
                    xyz = [rng.randint(-900, 900) for _ in range(3)]
                    radius = rng.randrange(200)
                    if i == count-1:
                        xyz = [h+radius for h in hi]
                    low = [n-radius for n in xyz]
                    high = [n+radius for n in xyz]
                    obj = rng.randrange(2)
                    if kind == "Boxes":
                        put(A+i*16, "6h", *low, *high)
                    elif kind == "Spheres":
                        put(A+i*12, "3hH", *xyz, radius)
                    else:
                        put(B+i*4, "I", A+i*64)
                        put(A+i*64+38, "H6i", obj, *low, *high)
                    if kind == "Buildings" and obj:
                        continue
                    if all(x <= h and y >= l for x, y, l, h in zip(low, high, lo, hi)):
                        first = min(first, i)
                assert call("colSkip"+kind, B if kind == "Focus" else A, count, C, D) == first, kind


def radar_transforms():
    for count in range(64):
        put(B, "3i", -10, 50, 250)
        first = count
        for i in range(count):
            x, y = rng.randint(-900, 900), rng.randint(-900, 900)
            put(A+6*i, "hhBB", x, y, 0, 0)
            if (x+10)**2 + (y-50)**2 < 250**2:
                first = min(first, i)
        assert call("radarSkipPoints", A, count, B) == first
        x, y, c, s = (rng.randint(-2000, 2000) for _ in range(4))
        put(A, "4i", x*256+30, y*256-7, c, s)
        u = call("radarPoint", A, x+220, y-121)
        dx, dy = 220*256-30, -121*256+7
        assert u == int((dx*c+dy*s)/2**24) & 0xffffffff
        assert cpu.reg_read(arm.UC_ARM_REG_R1) == int((dy*c-dx*s)/2**24) & 0xffffffff
    # Feed the actual ITCM row kernels and check untouched pixels too.
    for width, tex in ((32, 4194), (64, 8388)):
        put(A, "144I", *([B]*144))
        put(B, f"{width**2}H", *range(width**2))
        half = [int((2500-y*y)**.5) for y in range(51)]
        put(D, "51B", *half)
        for cos, sin in [(4096, 0), (-3100, 2677), (0, -4096)]:
            k, x, y = 42000, 1350000, -1800000
            du, dv = ((k*cos >> 12)*tex >> 16), (-(k*sin >> 12)*tex >> 16)
            put(E, "8i3I", x, y, k, cos, sin, tex, du, dv, A, 65535, symbols[f"radarRow{width}"])
            expected = bytearray([255])*(512*101)
            cpu.mem_write(C, bytes(expected))
            call("radarDisc", C+116, D, E, 50)
            for row in range(101):
                v = 50-row
                h = half[abs(v)]
                wx = x + (k*(-cos*h-sin*v) >> 12)
                wy = y + (k*(-sin*h+cos*v) >> 12)
                u0, v0 = ((3000*4096+wx)*tex >> 16), ((3000*4096-wy)*tex >> 16)
                for j in range(2*h+1):
                    tx, ty = ((u0+du*j) >> 12) % width, ((v0+dv*j) >> 12) % width
                    struct.pack_into("<H", expected, row*512+2*(58-h+j), ty*width+tx)
            assert cpu.mem_read(C, len(expected)) == expected


def movement_camera_mix():
    def bits(x):
        return struct.unpack("<I", pack("f", x))[0]

    def f(x):
        return struct.unpack("<f", pack("f", x))[0]

    def approach(x, target, step):
        return min(f(x+step), target) if x < target else max(f(x-step), target)

    def wrap(x):
        while x > f(3.14159265):
            x = f(x-f(6.2831853))
        while x < -f(3.14159265):
            x = f(x+f(6.2831853))
        return x

    def gain(db):
        return min(448, max(0, int(f(f(db+100)*4+.5))))

    for invalid in (float("inf"), float("nan"), 2**28):
        assert call("pedTurn", bits(0), bits(invalid), bits(.25)) == 0
    put(E, "449H", *range(449))
    for k in range(449):
        db = f((k-.5)/4-100)
        for d in (db, f(db-.00001), f(db+.00001)):
            assert call("audioDbGain", bits(d), E) == gain(d), d
    for k in range(256):
        weights = [f(rng.choice([0, 1, .01, .05, rng.random()])) for _ in range(7)]
        targets = [f(rng.choice([0, 1, rng.random()])) for _ in range(7)]
        step = f(rng.choice([0, .035, 8/60, .7]))
        put(A, "7f", *weights)
        put(B, "7f", *targets)
        expected = [approach(x, t, step) for x, t in zip(weights, targets)]
        assert call("pedApproach", bits(weights[0]), bits(targets[0]), bits(step)) == bits(expected[0])
        lead = max(range(3), key=lambda i: weights[i+1])
        assert call("pedCycle", A+4) == lead + 4*(weights[lead+1] > f(.05))
        assert call("pedWeights", A, B, bits(step)) == sum(1 << i for i, x in enumerate(expected) if x > f(.01))
        assert cpu.mem_read(A, 28) == pack("7f", *expected)
        heading = f(rng.uniform(-10, 10))
        target = heading if k % 5 == 0 else f(rng.uniform(-10, 10))
        delta = wrap(f(target-heading))
        wanted = wrap(f(heading+max(-step, min(step, delta))))
        assert call("pedTurn", bits(heading), bits(target), bits(step)) == bits(wanted)
        q = [rng.choice([0, 4096, -4096, rng.randint(-4096, 4096)]) for _ in range(4)]
        put(A, "4i", *q)
        sy, cy, sp, cp = (v/4096 for v in q)
        call("cameraTrig", A, B)
        assert cpu.mem_read(B, 16) == pack("4f", sy, cy, sp, cp)
        axes = [(cy, sy, 0), (-sp*sy, sp*cy, cp), (-cp*sy, cp*cy, -sp)]
        for name in ("cameraListener", "cameraSky"):
            call(name, A, B)
            expected = axes if name == "cameraListener" else [(x, z, -y) for x, y, z in axes]
            assert struct.unpack("<9f", cpu.mem_read(B, 36)) == sum(expected, ()), name
        xyz = [f(rng.uniform(-8000, 8000)) for _ in range(3)]
        call("cameraTranslation", A, *map(bits, xyz))
        assert cpu.mem_read(A, 12) == pack("3i", *(int(v*4096) for v in xyz))

        pan = f(rng.uniform(-16, 144))
        assert call("audioPan", bits(pan)) == min(127, max(0, int(pan)))
        mask, selected = rng.getrandbits(14), rng.getrandbits(32)
        owners = [rng.choice([-1, rng.randrange(32)]) for _ in range(14)]
        put(A, "14b", *owners)
        free, stop = mask, 0
        for i, owner in enumerate(owners):
            if owner < 0:
                continue
            if mask & (1 << i) and selected & (1 << owner):
                free &= ~(1 << i)
            else:
                stop |= 1 << i
        assert call("audioChannelMasks", A, 14, mask, selected) == free | (stop << 16)
        ids = rng.sample(range(32), k % 15)
        master, paused = f(rng.uniform(-100, 12)), k % 2
        volumes = []
        active = physical = 0
        for i in range(32):
            db, flags = f(rng.uniform(-100, 12)), rng.getrandbits(16)
            put(A+84*i+32, "H", flags)
            put(A+84*i+52, "f", db)
            channel, live = rng.choice([-1, 0, 13]), rng.randrange(2)
            put(A+84*i+74, "bB", channel, live)
            active += live
            physical += live and channel >= 0
            volumes.append(0 if paused and not flags & 16 else gain(f(db+master)))
        assert call("audioVoiceCounts", A, 32) == active + physical*256
        put(B, f"{len(ids)}B", *ids)
        expected = [volumes[i] for i in ids]
        assert call("audioMixGains", A, B, len(ids), C, bits(master), paused, E) == sum(expected)
        assert cpu.mem_read(C, len(ids)*2) == pack(f"{len(ids)}H", *expected)


def world_batches():
    def high():
        return cpu.reg_read(arm.UC_ARM_REG_R1)

    # A sector includes hidden details, moving gates, a resident, a distant
    # instance and both missing-slot sentinels. Count only eligible details.
    put(A, "56x")
    put(A+40, "I", 2400)
    for i, slot in enumerate([510, 511, 510, 511, 509, 511, 510, 511]):
        put(B+40*i, "3i18x3H4x", (3000 if i == 5 else i)*256, 0, 0, i, 0, 65535)
        put(C+8*i, "HHBBH", 150, 2, 0, 0, slot*128 + (7 if i < 4 else 0))
    for missing in (0, 1):
        put(D, "6I", C, 8, 7, missing, E, 1 | 3 << 16)
        put(E, "3H", 65535, 0, 0)
        cursor = B
        for i in ([6, 7] if missing else [4, 6, 7]):
            hit = call("worldNextCandidate", A, cursor, B+320, D)
            assert hit == B+40*i and high() == i*i
            cursor = hit+40
        assert not call("worldNextCandidate", A, cursor, B+320, D)
        assert cpu.mem_read(E, 6) == pack("3H", 1, 2, 2)

    put(D, "6I", C, 8, 0, 0, E, 0xffffffff)
    assert call("worldNextCandidate", A, B, B+320, D) == B and high() == 0
    put(D+12, "I", 1)
    assert call("worldNextCandidate", A, B+160, B+320, D) == B+240 and high() == 36
    visible = []
    for i in range(512):
        flags = i % 32
        near = rng.choice([0, 511, 512, 639, 640, 1279, 1280, 1407, 1408, 1919, 1920, 2047, 2048])
        view, apparent = rng.randrange(12000), rng.randrange(1024)
        tier = 4 if flags & 2 else sum(near < x + (flags & 1)*128 for x in (512, 1280, 1920))
        key = tier*32768 + (flags & 4)*1024 + (flags & 1)*1024 + (flags & 8)*32
        key += min(8000, max(view-near, 0))*3 + apparent
        order = (0 if flags & 16 else 2*(tier+1)) + bool(flags & 8)
        rank = call("worldVisibilityRank", near, view, apparent, flags)
        assert rank == key | (order << 18)
        item = (i, rank | ((i % 8) << 29))
        count = call("worldAdmitVisible", E, len(visible), *item)
        if len(visible) < 384:
            visible.append(item)
        else:
            j = min(range(384), key=lambda j: visible[j][1] & 0x3ffff)
            if key > (visible[j][1] & 0x3ffff):
                visible[j] = item
        assert count == len(visible)
        assert cpu.mem_read(E, 8*count) == b"".join(pack("2I", *v) for v in visible)

        x, y = (rng.randint(-1300, 1300) for _ in range(2))
        dx, dy = (rng.randint(-420, 420) for _ in range(2)) if i % 5 else (0, 0)
        d2, length = x*x+y*y, dx*dx+dy*dy
        put(A, "5i", -33, 70, dx, dy, length)
        put(B, "2i22xH", (x-33)*256+3, (y+70)*256+255, 4)
        put(C, "H6xH6xH", 1, 3, 4)
        assert call("worldFutureD2", A, B, d2) == (x-dx)**2+(y-dy)**2
        dot = x*dx+y*dy
        retain = d2 < 840**2 and (d2 < 584**2 or dot >= 0)
        assert call("worldRetain", A, B, d2, 200) == retain
        cost = min(384, abs(x*dy-y*dx) >> 10) if length > 192**2 else 0
        if dot <= 0 or i % 4 == 3:
            cost = 0xffffffff
        assert call("worldPredictionCost", A, B, C, i % 4) == cost
        states = [rng.randrange(5) for _ in range(24)]
        for j, state in enumerate(states):
            put(A+72*j+2, "B", state)
        start = i % 25
        stop = (states+[2]).index(2, start)
        assert call("worldNextLoading", A, start, 24) == stop and high() == states[start:stop].count(1)


def ped_blends():
    for i in range(240):
        weights = [rng.randint(-300, 4096) for _ in range(1+i%6)]
        if i < 16:
            weights = [0, i+1, -1]
        q, t, ref = [0]*4, [0]*3, None
        for j, w in enumerate(weights):
            local = [rng.randint(-4096, 4096) for _ in range(4)]
            trans = [rng.randint(-2000000, 2000000) for _ in range(3)]
            put(A+j*4, "I", B+512*j)
            put(B+512*j+28*(i%10), "7i", *local, *trans)
            if w <= 0:
                continue
            ref = ref or local
            sign = -1 if sum(a*b for a,b in zip(local, ref)) < 0 else 1
            q = [v+(sign*a*w >> 12) for v,a in zip(q, local)]
            t = [v+a*w for v,a in zip(t, trans)]
        put(C, f"{len(weights)}i", *weights)
        put(D, "40x")
        call("pedBlendLocal", A, C, len(weights), i%10, D, D+16)
        assert cpu.mem_read(D, 40) == pack("4i3q", *q, *t)
        inv = (1 << 36)//max(1, sum(max(w, 0) for w in weights))
        call("pedBlendTranslation", D+16, E, inv, inv >> 32)
        assert cpu.mem_read(E, 12) == pack("3i", *(v*inv >> 36 for v in t))
    for i in range(4):
        put(A+i*32, "I", B+i*2048)
    put(C, "4B4H", 3, 0, 1, 0, 77, 0, 355, 66)
    call("pedPatchWords", A, C, C+4, D, 4)
    assert cpu.mem_read(D, 16) == pack("4I", B+6144+308, B, B+2048+1420, B+264)


def collision_gather():
    # Sector traversal skips missing collision records, tangent instances
    # and reaches above 0x6000. Signed shifts must floor negative coordinates.
    for i in range(128):
        eye = [rng.randrange(-50000, 50000) for _ in range(3)]
        window = (512, 768)[i % 2]
        put(D, "4i", *eye, window)
        expected = []
        for j in range(20):
            reach = rng.choice([window, 2048, 24576, 24577, 65535])
            delta = [rng.randrange(-reach, reach+1) for _ in range(3)]
            if j < 4:
                reach = 24576
                delta = [reach + j-2, 0, 0]
            pos = [(e+d)*256+rng.randrange(256) for e,d in zip(eye, delta)]
            put(A+40*j, "3i18xH", *pos, j)
            put(B+12*j, "IIHH", j, 0, reach-window, 0)
            d2 = sum(x*x for x in delta)
            if j and reach <= 24576 and d2 < reach**2:
                expected.append((j,d2))
        start = 0
        for j,d2 in expected:
            assert call("colNextInRange", A+40*start, 20-start, B, D) == j-start
            assert cpu.reg_read(arm.UC_ARM_REG_R1) == d2
            start = j+1
        assert call("colNextInRange", A+40*start, 20-start, B, D) == 20-start

    for i in range(384):
        pos = [rng.randrange(-16000000, 16000000) for _ in range(3)]
        basis = [rng.randint(-4096,4096) for _ in range(9)]
        lo = [rng.randint(-32768,0) for _ in range(3)]
        hi = [rng.randint(0,32767) for _ in range(3)]
        if i == 0:
            lo,hi = [-32768]*3,[32767]*3
        if i == 1:
            lo,hi = [-50]*3,[50]*3
        put(A, "3i9h", *pos, *basis)
        put(B, "6h", *lo, *hi)
        cpu.mem_write(C, bytes([0x55])*64)
        call("colBuildNear", C, A, B)
        rot = [v for x,z,y in zip(*[basis[j::3] for j in range(3)]) for v in (x,-y,z)]
        centre = [int((a+b)/2) for a,b in zip(lo,hi)]
        extent = [(b-a)//2+2 for a,b in zip(lo,hi)]
        def project(v, r):
            return [sum(a*b for a,b in zip(v,r[k::3])) >> 12 for k in range(3)]
        mid = [(p >> 5)+v for p,v in zip(pos,project(centre,rot))]
        radii = [1+v for v in project(extent,list(map(abs,rot)))]
        bounds = [m+sign*r for sign in (-1,1) for m,r in zip(mid,radii)]
        assert cpu.mem_read(C,64) == pack("3i9h", *pos,*rot)+bytes([0x55])*10+pack("6i",*bounds)
        pt = [rng.randint(a,b) for a,b in zip(lo,hi)] if i > 1 else [0]*3
        distances = [v for a,b,x in zip(lo,hi,pt) for v in (x-a,b-x)]
        side = distances.index(min(distances))
        put(D,"3i",*pt)
        assert call("colBoxExit", B,D,E) == distances[side]
        assert cpu.mem_read(E,12) == pack("3i", *[(1 if side%2 else -1) if k==side//2 else 0 for k in range(3)])

        wp = [rng.randint(-(1<<36),1<<36) for _ in range(3)]
        if i < 3:
            wp = [(1<<32)-1, -(1<<32), -1]
        def vec():
            return [rng.randint(-(1<<24),1<<24) for _ in range(3)]
        vel, radius = vec(), rng.randrange(1<<27)
        put(A,"3q",*wp)
        put(B,"3i",*vel)
        call("vehSweptBounds", A,B,radius,C)
        reach = radius + sum(map(abs,vel)) + (1<<24)
        assert cpu.mem_read(C,24) == pack("6i", *[(p+sign*reach)>>17 for sign in (-1,1) for p in wp])
        for _ in range(3):
            delta,normal,rel = vec(),vec(),vec()
            put(B,"9i",*delta,*normal,*rel)
            call("vehBodyCorrection", A,B,B+12,radius,B+24,D,E)
            push = [x*15099494 >> 24 for x in delta]
            wp = [p+x for p,x in zip(wp,push)]
            point = [r-(n*radius >> 24)-x for r,n,x in zip(rel,normal,push)]
            assert cpu.mem_read(A,24) == pack("3q",*wp)
            assert cpu.mem_read(D,12) == pack("3i",*push)
            assert cpu.mem_read(E,12) == pack("3i",*point)


def vehicle_pairs():
    # The same displacement may be in range on all axes but outside
    # the joint radius. Exercise sign extension and exact tangency.
    for k in range(480):
        reach = (5, 12, 31)[k % 3] << 24
        limit = reach if k % 2 else min(reach, 12 << 24)
        delta = [rng.randint(-limit, limit) for _ in range(3)]
        if k % 5 == 0:
            delta = [0]*3
            delta[k % 3] = rng.choice([reach, -reach, limit+1, -limit-1, 1 << 32, -(1 << 32)])
        if k % 11 == 0:
            delta = [3 << 24, -(4 << 24), 0]
            limit = reach = 5 << 24
        a = [rng.randint(-(1<<36), 1<<36) for _ in range(3)]
        b = [x-y for x,y in zip(a,delta)]
        put(A, "3q", *a)
        put(B, "3q", *b)
        ok = max(map(abs, delta)) <= limit and sum(v*v for v in delta) <= reach*reach
        assert call("vehPairBounds", A, B, limit, C, reach) == ok
        if not ok:
            continue
        assert cpu.mem_read(C, 12) == pack("3i", *delta)
        for _ in range(4):
            n = [rng.randint(-(1<<24), 1<<24) for _ in range(3)]
            depth = rng.randrange(2<<24)
            sa = rng.randrange(depth+1)
            sb = depth-sa
            put(D, "3i", *n)
            call("vehPairSeparate", A, B, C, D, sa, sb)
            a = [x+(u*sa >> 24) for x,u in zip(a,n)]
            b = [x-(u*sb >> 24) for x,u in zip(b,n)]
            assert cpu.mem_read(A, 24) == pack("3q", *a)
            assert cpu.mem_read(B, 24) == pack("3q", *b)
            assert cpu.mem_read(C, 12) == pack("3i", *(x-y for x,y in zip(a,b)))

    for axis in range(3):
        for sign in (-1, 1):
            for offset in (-1, 0, 1):
                base = [0,0,0]
                base[axis] = sign*((2<<24)+offset)
                put(A, "3i", *base)
                put(B, "3i", 0,0,0)
                put(C, "i", 1<<24)
                assert call("vehSphereTouch", A, 1<<24, B, C, 1) == int(offset > 0)
                assert call("vehSphereOverlap", A, 1<<24, B, C, 1) == int(offset >= 0)


def vehicle_matrices():
    from unicorn import UC_HOOK_MEM_WRITE

    def f32(x):
        return struct.unpack("<f", pack("f", x))[0]

    def record(uc, access, addr, size, value, user):
        assert addr == E and size == 4
        writes.append(value if value < 2**31 else value-2**32)

    def packed(s, c):
        return (s & 65535) | ((c & 65535) << 16)

    hook = cpu.hook_add(UC_HOOK_MEM_WRITE, record, begin=E-64, end=E+64)
    for i in range(512):
        rows = [f32(rng.uniform(-1, 1)) for _ in range(9)]
        if i == 0:
            rows = [1, -0., 0, 1e-30, -1, 0, 0, 0, 1]
        origin = [f32(rng.uniform(-3000, 3000)) for _ in range(3)]
        pos = [f32(a+rng.uniform(-200, 200)) for a in origin]
        put(A, "9f", *rows)
        put(B, "3f", *pos)
        put(C, "3f", *origin)
        rows += [f32(x-y) for x,y in zip(pos,origin)]
        expected = [int(a*4096) for x,y,z in zip(rows[::3],rows[1::3],rows[2::3]) for a in (x,z,-y)]
        writes = []
        call("gxVehicleBody", E, A, B, C)
        assert writes == expected, (i,writes,expected)

        sx,cx,sz,cz = [rng.randint(-4096,4096) for _ in range(4)]
        if i < 8:
            sx,cx,sz,cz = 0,4096,0,(-4096 if i & 2 else 4096)
        scale = (0.5 if i & 4 else 2.0) if i < 8 else f32(rng.uniform(.5, 2))
        burst = i % 2
        sc = int(scale*(1 << 24))
        translation = [rng.randint(-65536,65536) for _ in range(3)]
        put(B, "3i", *translation)
        writes.clear()
        call("gxVehicleWheel", E, packed(sx,cx), packed(sz,cz), -sc if burst else sc, B)
        basis = [cz*4096,sz*4096,0,-cx*sz,cx*cz,sx*4096,sx*sz,-sx*cz,cx*4096]
        fixed, legacy = [], []
        for j,x in enumerate(basis):
            flat = burst and j % 3 == 2
            v = abs(x)*sc*(3 if flat else 4) >> 38
            fixed.append(-v if x < 0 else v)
            legacy.append(int(f32(f32((x/2**24)*scale)*(.75 if flat else 1))*4096))
        assert writes == fixed + translation, (i,writes,fixed,translation)
        assert all(abs(x-y) <= 1 for x,y in zip(fixed,legacy))
    cpu.hook_del(hook)


def vehicle_parts_and_lights():
    from unicorn import UC_HOOK_MEM_WRITE

    for trial in range(640):
        count = trial % 41
        extras = rng.randrange(256)
        hidden = 1 + trial % 2
        damage = [rng.randrange(3) for _ in range(16)]
        meshes = rng.getrandbits(16)
        put(B, "16B", *damage)
        cpu.mem_write(C-1, bytes([255])*42)
        expected = []
        for i in range(count):
            comp = rng.randrange(16)
            variant, speed = rng.randrange(3), rng.randrange(3)
            extra = rng.choice((0, 1, 2, 4, 8, 16, 32, 64))
            put(A+112*i+6, "2B3x2B", comp, variant, speed, extra)
            if extra and extras & 128 and not extras & extra:
                continue
            if speed == hidden or comp == 2:
                continue
            if comp > 2:
                if damage[comp] == 2:
                    continue
                damaged = damage[comp] == 1 and meshes & (1 << comp)
                if variant and variant != (2 if damaged else 1):
                    continue
            expected.append(i)
        n = call("gxVehicleParts", A, count, extras | hidden << 8, B, meshes, C)
        assert n == len(expected)
        assert cpu.mem_read(C-1,42) == bytes([255]+expected+[255]*(41-n))

    writes = []
    def record(uc, access, address, size, value, user):
        writes.append((address-E, size, value & 0xffffffff))

    def pair(x,z):
        return (x & 65535) | ((z & 65535) << 16)

    hook = cpu.hook_add(UC_HOOK_MEM_WRITE, record, begin=E, end=E+31)
    for i in range(512):
        x,z,u,v = [rng.randint(-32768,32767) for _ in range(4)]
        if i < 4:
            x,z,u,v = -32768,0,0,-32768
        tw,th = rng.randrange(65536), rng.randrange(65536)
        points = (x,0,z,u,0,v,-x,0,-z,-u,0,-v)
        put(A, "12H", *(a & 65535 for a in points))
        writes.clear()
        call("gxSpriteQuad", E, A, tw, th)
        expected = writes.copy()
        writes.clear()
        call("gxGroundQuad", E, pair(x,z), pair(u,v), pair(tw,th))
        assert writes == expected
    cpu.hook_del(hook)


def npc_transforms():
    from unicorn import UC_HOOK_MEM_WRITE
    writes = []

    def record(uc, access, address, size, value, data):
        assert address == E and size == 4
        writes.append(value & 0xffffffff)

    hook = cpu.hook_add(UC_HOOK_MEM_WRITE, record, begin=E-64, end=E+63)
    for k in range(256):
        s, c = rng.randint(-4096,4096), rng.randint(-4096,4096)
        if k < 4:
            s,c = [(0,4096),(4096,0),(0,-4096),(-4096,0)][k]
        t = [rng.randint(-500000,500000) for _ in range(3)]
        put(A, "3i", *t)
        writes.clear()
        call("gxPedMatrix", E, s, c, A)
        yaw = [[c,0,-s],[0,4096,0],[s,0,c]]
        pitch = [[1,0,0],[0,0,-1],[0,1,0]]
        expected = [sum(u*v for u,v in zip(row,col)) for row in pitch for col in zip(*yaw)]
        assert writes == [x & 0xffffffff for x in expected+t]
    cpu.hook_del(hook)

    for n in (1, 2, 3, 12, 40, 64):
        for run in range(1,n+1):
            expected = bytearray()
            for j in range(n):
                quat = [rng.randint(-4096,4096) for _ in range(4)]
                m = [rng.randint(-300000,300000) for _ in range(12)]
                put(A+16*j, "4i", *quat)
                put(B+48*j, "12i", *m)
                put(C+4*j, "I", 0 if j < run else A)
                if j < run:
                    expected += pack("7i", *quat, *m[9:])
            cpu.mem_write(D-4,b"left"+bytes(28*n)+b"tail")
            assert call("animCopyBindRun", D,A,B,C,n) == run
            assert cpu.mem_read(D-4,8+28*n) == b"left"+expected+bytes(28*(n-run))+b"tail"


if __name__ == "__main__":
    movement_camera_mix()
    driving_kernels()
    batch_queries()
    radar_transforms()
    pixels()
    fonts()
    textures()
    world()
    sound()
    images()
    poses()
    skin()
    collisions()
    streaming()
    imported_motion()
    motion()
    ped_paths()
    skin_build()
    gx_lists()
    texture_cache()
    lighting()
    water_camera()
    weather()
    radar_rows()
    contact_queries()
    animation_tracks()
    animation_world()
    skin_vertices()
    model_slots()
    map_geometry()
    visibility_history()
    render_visibility()
    render_submission()
    lit_vertices()
    vertex_cache()
    wheel_rays()
    wheel_forces()
    drivetrain()
    agent_proximity()
    vehicle_route_filters()
    plane()
    hoist()
    helicopter()
    train_track()
    hydraulics()
    prop_motion()
    traffic_paths()
    traffic_signals()
    agent_perception()
    pedestrian_render()
    sector_visibility()
    world_display_lists()
    stream_submission()
    ground_queries()
    sound_channels()
    world_batches()
    ped_blends()
    collision_gather()
    vehicle_pairs()
    vehicle_matrices()
    vehicle_parts_and_lights()
    npc_transforms()
    print(f"{len(calls)} ARM946E-S routines passed")
