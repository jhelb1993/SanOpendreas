"""Refresh compact SCM spatial metadata from the local PC installation."""
from pathlib import Path
from struct import unpack, unpack_from
import sys

game = Path(sys.argv[1] if len(sys.argv) > 1 else "game")
tags = []
for path in sorted((game / "data/maps").rglob("*.ipl")):
    for line in path.read_text(encoding="latin1").splitlines():
        parts = [v.strip() for v in line.split(",")]
        if len(parts) >= 6 and parts[1].lower().startswith("tag_"):
            tags.append(tuple(round(float(v) * 8) for v in parts[3:6]))
if len(tags) != 100:
    raise ValueError(f"Expected 100 tag locations, found {len(tags)}")

models = {}
for line in (game / "data/vehicles.ide").read_text(encoding="latin1").splitlines():
    parts = [v.strip() for v in line.split(",")]
    if len(parts) >= 2 and parts[0].isdigit():
        models[int(parts[0])] = (parts[1].split()[0].lower() + ".dff").encode()

with (game / "models/gta3.img").open("rb") as archive:
    magic, count = unpack("<4sI", archive.read(8))
    if magic != b"VER2":
        raise ValueError("Expected a VER2 archive")
    directory = {}
    for _ in range(count):
        offset, size, _, name = unpack("<IHH24s", archive.read(32))
        directory[name.split(b"\0")[0].lower()] = (offset * 2048, size * 2048)
    # GATES_SCRIPT indexes type 8 level-design points by their payload ID,
    # not their order in the RenderWare 2DFX extension.
    gate_points = []
    for name in (b"gate_autol.dff", b"gate_autor.dff"):
        offset, size = directory[name]
        archive.seek(offset)
        data = archive.read(size)
        start = data.find(b"\xf8\xf2\x53\x02")
        if start < 0:
            raise ValueError(f"Missing 2DFX in {name!r}")
        end = start + 12 + unpack_from("<I", data, start + 4)[0]
        pos = start + 16
        points = {}
        for _ in range(unpack_from("<I", data, start + 12)[0]):
            x, y, z, kind, length = unpack_from("<3fII", data, pos)
            pos += 20
            if pos + length > end or end > size:
                raise ValueError(f"Invalid 2DFX length in {name!r}")
            if kind == 8 and length == 4:
                point = unpack_from("<I", data, pos)[0]
                points[point] = tuple(round(v * 1024) for v in (x, y, z))
            pos += length
        if set(points) != {0, 1, 2, 3, 5, 6, 7}:
            raise ValueError(f"Unexpected gate points in {name!r}")
        gate_points.extend(points.get(i, (0, 0, 0)) for i in range(8))
    bounds = []
    for model in range(400, 612):
        offset, size = directory[models[model]]
        archive.seek(offset)
        data = archive.read(size)
        pos = max(data.rfind(b"COL3"), data.rfind(b"COL2"))
        if pos < 0 or pos + 56 > size:
            if model == 594:  # RC Cam lacks an embedded COL2/3 record
                bounds.append((0,) * 6)
                continue
            raise ValueError(f"No collision bounds for {model}")
        box = tuple(round(x * 256) for x in unpack_from("<6f", data, pos + 32))
        if not all(-32768 <= box[i] < box[i+3] <= 32767 for i in range(3)):
            raise ValueError(f"Invalid bounds for {model}")
        bounds.append(box)

def table(name, rows):
    lines = [f"static constexpr int16_t {name}[][{len(rows[0])}] = {{"]
    for row in rows:
        lines.append("\t{" + ", ".join(map(str, row)) + "},")
    return "\n".join(lines) + "\n};\n"

# Pack the stock negative SCM indices into one byte each. Most props
# share a small set of mass/turn-mass pairs.
scm = (game / "data/script/main.scm").read_bytes()
segment = unpack_from("<I", scm, 3)[0]
count = unpack_from("<I", scm, segment + 8)[0]
if not 1 <= count <= 512 or segment + 12 + count * 24 > len(scm):
    raise ValueError("Invalid SCM object table")
physics = {}
object_physics = {}
for line in (game / "data/object.dat").read_text(encoding="latin1").splitlines():
    parts = line.replace(",", " ").split()
    if not parts or parts[0].startswith((";", "#", "*")) or len(parts) < 3:
        continue
    name = parts[0].lower()
    physics[name] = (float(parts[1]), float(parts[2]))
    if len(parts) >= 10:
        object_physics[name] = (*map(float, parts[1:5]), float(parts[6]), int(parts[9]))
pairs = [(1.0, 1.0)]
indices = []
for i in range(count):
    start = segment + 12 + i * 24
    name = scm[start:start+24].split(b"\0")[0].decode("latin1").lower()
    pair = physics.get(name, pairs[0])
    if pair not in pairs:
        pairs.append(pair)
    indices.append(pairs.index(pair))
if len(pairs) > 256:
    raise ValueError("Too many distinct prop masses")
mass_table = f"static constexpr uint32_t objectMassSegment = {segment};\n"
mass_table += "static constexpr float objectMasses[][2] = {\n"
mass_table += "".join(f"\t{{{m}f, {t}f}},\n" for m, t in pairs)
mass_table += "};\nstatic constexpr uint8_t objectMassIndex[] = {\n"
for i in range(0, count, 24):
    mass_table += "\t" + ", ".join(map(str, indices[i:i+24])) + ",\n"
mass_table += "};\n"

Path("src/game/scm_world_data.inc").write_text(
    "// Generated by tools/scm_world_data.py from IPL, DFF, COL, main.scm and object.dat.\n"
    + table("tagXYZ8", tags) + table("vehicleBounds256", bounds) + mass_table
    + table("gatePoints1024", gate_points))

# The packed renderers have an ID catalog but no IDE names at runtime.
# CTheScripts::UpdateObjectIndices visits names in SCM order. CModelInfo::
# GetModelInfo scans upwards from the previous hit, then backwards.
ids = {}
sway = set()
for path in (game / "data").rglob("*"):
    if path.suffix.lower() != ".ide":
        continue
    section = ""
    for line in path.read_text(encoding="latin1").splitlines():
        fields = line.partition("#")[0].replace(",", " ").lower().split()
        if len(fields) == 1:
            section = fields[0]
        elif len(fields) >= 2 and section in ("objs", "tobj", "anim", "hier", "weap", "cars", "peds") and fields[0].isdigit():
            mid = int(fields[0])
            ids.setdefault(fields[1], set()).add(mid)
            if section in ("objs", "tobj", "anim"):
                flag = fields[-3] if section == "tobj" else fields[-1]
                if flag.isdigit() and int(flag) & 0x6000:
                    sway.add(mid)
bindings = []
last = 0
for i in range(count):
    start = segment + 12 + i * 24
    key = scm[start:start+24].split(b"\0")[0].decode("latin1").lower()
    matches = ids.get(key, set())
    if not matches:
        if i or key:
            raise ValueError(f"No IDE entry for SCM object {i} ({key})")
        bindings.append(0)
        continue
    last = min((mid for mid in matches if mid >= last), default=max(matches))
    bindings.append(last)
if bindings[99] != 17511:
    raise ValueError("Expected the SA 1.0 stadium binding for INTRO")
props = {}
for name, values in object_physics.items():
    for mid in ids.get(name, ()):
        props[mid] = values
prop_values = sorted({(*values, mid in sway) for mid, values in props.items()})
prop_table = "struct StockObjectPhysics { float mass, turnMass, air, elasticity, uproot; uint8_t response; bool sway; };\n"
prop_table += "static constexpr StockObjectPhysics stockObjectPhysics[] = {\n"
for mass, turn, air, elasticity, uproot, response, bends in prop_values:
    prop_table += f"    {{{mass}f, {turn}f, {air}f, {elasticity}f, {uproot}f, {response}, {str(bends).lower()}}},\n"
prop_table += "};\nstatic constexpr uint16_t stockObjectPhysicsIds[][2] = {\n"
for mid, values in sorted(props.items()):
    prop_table += f"    {{{mid}, {prop_values.index((*values, mid in sway))}}},\n"
prop_table += "};\n"
Path("platform/pc/scm_model_ids.inc").write_text(
    "// Generated by tools/scm_world_data.py from main.scm and IDE files. Zero means unresolved.\n"
    f"static constexpr unsigned scriptModelSegment = {segment};\n"
    "static constexpr uint16_t scriptModelIds[] = {\n"
    + "".join("    " + ", ".join(map(str, bindings[i:i+16])) + ",\n" for i in range(0, count, 16))
    + "};\n" + prop_table)
