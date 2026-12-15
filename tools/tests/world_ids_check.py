"""Validate the SCM IDE index against the staged IDEs, DWLD and model packs."""
from pathlib import Path
from struct import unpack_from
import sys

root = Path(sys.argv[1] if len(sys.argv) > 1 else "nitrofs")
data = root / "data"
ids = (data / "world.dids").read_bytes()
magic, version, count, entries = unpack_from("<4sHHI", ids)
assert magic == b"DIDS" and version == 2 and entries <= 65536
names = 12 + entries * 4
assert names <= len(ids) and (len(ids) - names) % 24 == 0
with (data / "world.dwld").open("rb") as f:
    header = f.read(40)
    assert unpack_from("<H", header, 16)[0] == count
    f.seek(unpack_from("<I", header, 24)[0])
    models = f.read(count * 36)


def name(buf, pos):
    return buf[pos:pos+24].split(b"\0")[0].lower()


def hash16(key):
    h = 0x811c9dc5
    for byte in key:
        h = (h ^ byte) * 0x01000193 & 0xffffffff
    return h & 65535


sources = [data / "default.ide"]
for line in (data / "gta.dat").read_text(encoding="latin1").splitlines():
    fields = line.lower().replace("\\", "/").split()
    if fields[:1] == ["ide"] and fields[1].startswith("data/maps/"):
        sources.append(root / fields[1])
expected = {}
for source in sources:
    section = b""
    for line in source.read_bytes().splitlines():
        fields = line.lower().replace(b",", b" ").split()
        if not fields or fields[0].startswith(b"#"):
            continue
        if fields[0] in (b"objs", b"tobj", b"anim", b"weap", b"hier", b"end"):
            section = fields[0]
        elif section not in (b"", b"end") and fields[0].isdigit():
            expected.setdefault(int(fields[0]), set()).add(fields[1][:24])

seen = set()
loose = 0
for model in range(entries):
    slot, value = unpack_from("<HH", ids, 12+4*model)
    if slot:
        assert slot <= count
        key = name(models, 36*(slot-1))
        assert hash16(key) == value
        seen.add(slot)
    elif value:
        assert names+24*value <= len(ids)
        key = name(ids, names+24*(value-1))
        loose += 1
    else:
        continue
    assert key in expected[model], (model, key)
assert len(seen) == count
print(f"{len(seen)} DWLD models and {loose} loose IDE names verified")

# The IDE can define models omitted from a DS pack. Only packed DMDLs can load.
packed = set()
for pack in ("gta3", "gta_int"):
    with (root / "models" / (pack + ".dspk")).open("rb") as f:
        header = f.read(16)
        assert header[:4] == b"DSPK"
        size, strings = unpack_from("<II", header, 8)
        toc = f.read(size*16)
        for i in range(size):
            pos, offset, length = unpack_from("<III", toc, i*16+4)
            f.seek(strings+pos)
            key = f.read(32).split(b"\0")[0].lower()
            if key.endswith(b".dff"):
                f.seek(offset)
                if length >= 32 and f.read(6) == b"DMDL\x02\x00":
                    packed.add(key[:-4])
assert expected[352] & packed  # Standalone model requested by mission 73
print(f"{sum(bool(keys & packed) for keys in expected.values())} IDE IDs with packed DMDL data")
