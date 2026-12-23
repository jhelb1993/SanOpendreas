"""Cross-check TODO_SAMP.md with session dispatch and optional open.mp headers."""
import argparse
from collections import Counter
from pathlib import Path
import re

root = Path(__file__).resolve().parents[2]
doc = root / "TODO_SAMP.md"
session = root / "src/multiplayer/session.cpp"
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--write", action="store_true", help="refresh totals and diagnostic bitset")
parser.add_argument("--netcode", type=Path, help="local open.mp Shared/NetCode directory")
parser.add_argument("--clone", type=Path, help="require a local SampSourceClone checkout")
args = parser.parse_args()
source = session.read_text()
text = doc.read_text()
rows = {}
for section in ("RPCs", "Game packets"):
    part = text.split("## " + section + "\n\n")[1].split("\n## ")[0]
    counts = Counter()
    for line in part.splitlines():
        if not re.match(r"^\| \d", line):
            continue
        number, name, rx, tx, status, parity, notes = (v.strip() for v in line.strip("|").split("|"))
        key = (section, int(number))
        if key in rows or not 0 < key[1] < 256:
            raise SystemExit(f"Invalid or duplicate ID {key}")
        if rx not in ("-", "Yes", "Missing") or tx not in ("-", "Yes", "Missing"):
            raise SystemExit(f"Invalid direction for {key}")
        if parity not in ("Pending", "Partial", "Verified"):
            raise SystemExit(f"Invalid client parity for {key}")
        if status not in ("Handled", "Partial", "Open", "Separate"):
            raise SystemExit(f"Invalid status for {key}")
        if (status == "Open" and "Yes" in (rx, tx)) or (status == "Handled" and "Missing" in (rx, tx)):
            raise SystemExit(f"Inconsistent status for {key}")
        rows[key] = (name.split(" / "), rx, tx)
        counts[status] += 1
    summary = (f"{sum(counts.values())} IDs, {counts['Handled']} handled, "
               f"{counts['Partial']} partial, {counts['Open']} open, {counts['Separate']} separate.")
    print(section, summary)
    text = text.replace(part, summary + "\n" + part.split("\n", 1)[1])

if args.netcode:
    definitions = set()
    for header in args.netcode.glob("*.hpp"):
        for name, number, kind in re.findall(
                r"struct (\w+)\s*:\s*NetworkPacketBase<(\d+), NetworkPacketType::(\w+)", header.read_text()):
            if int(number):
                definitions.add(("RPCs" if kind == "RPC" else "Game packets", int(number), name))
    legacy = {97, 98, 102, 130, 161}
    listed = {(section, i, name) for (section, i), (names, _, _) in rows.items()
              for name in names if section != "RPCs" or i not in legacy}
    if listed != definitions:
        raise SystemExit(f"NetCode mismatch: {sorted(listed ^ definitions)}")

# Keep the variant registrations independent of the open.mp header inventory.
extra = {}
section = text.split("## Additional 0.3.DL registrations\n")[1].split("\n## ")[0]
for number, handler in re.findall(r"^\| (\d+) \| (\w+) \|", section, re.M):
    i = int(number)
    if i in extra or ("RPCs", i) in rows or not 0 < i < 256:
        raise SystemExit(f"Invalid or duplicate DL registration {i}")
    extra[i] = handler

clone = (args.clone or root / "third_party/SampSourceClone") / "src/client/net"
if args.clone or clone.is_dir():
    registered = {}
    symbols = {}
    for path in clone.parent.rglob("*.cpp"):
        symbols.update(re.findall(r"const int (g_\w+)\s*=\s*(\d+);", path.read_text(errors="replace")))
    for name in ("netrpc.cpp", "scriptrpc.cpp"):
        path = clone / name
        if not path.is_file():
            raise SystemExit(f"Missing reference file {path}")
        code = path.read_text()
        calls = re.findall(r"->RegisterAsRemoteProcedureCall\(const_cast<int\*>\(&(\w+)\), (\w+)\)", code)
        if not calls:
            raise SystemExit(f"No RPC registrations found in {path}")
        for key, handler in calls:
            if key not in symbols:
                raise SystemExit(f"Unknown RPC symbol {key} in {path}")
            i = int(symbols[key])
            if i in registered and registered[i] != handler:
                raise SystemExit(f"Conflicting reference handlers for {i}")
            registered[i] = handler
    additional = {i: name for i, name in registered.items() if ("RPCs", i) not in rows}
    if additional != extra:
        raise SystemExit(f"DL mismatch: {sorted(additional.items() ^ extra.items())}")
    print(f"SampSourceClone: {len(registered)} registrations, {len(extra)} additional IDs.")

# Match the literal IDs in the receive branches. A new dispatch idiom must
# be reflected here. The bitset controls diagnostics only, never routing.
ids = set(map(int, re.findall(r"\bcode\s*==\s*(\d+)", source)))
packets = set(map(int, re.findall(r"\*p==(\d+)", source.split("void Session::dispatch(")[1].split("}")[0])))
packets.update(int(i) for i in re.findall(r"case (\d+):", source.split("void Session::handle(")[1].split("void Session::datagram(")[0]) if int(i) >= 200)
for kind, actual in (("RPCs", ids), ("Game packets", packets)):
    expected = {i for (section, i), (_, rx, _) in rows.items() if section == kind and rx == "Yes"}
    if kind == "RPCs":
        expected.update(extra)
    if expected != actual:
        raise SystemExit(f"{kind} receive mismatch: {sorted(expected ^ actual)}")
mask = bytearray(32)
for i in ids:
    mask[i >> 3] |= 1 << (i & 7)
values = ",\n".join("            " + ",".join(f"0x{x:02x}" for x in mask[i:i+8]) for i in range(0, 32, 8))
source, changes = re.subn(r"handled\[32\]=\{[^}]*\}", "handled[32]={\n" + values + "\n        }", source)
if changes != 1:
    raise SystemExit("Missing diagnostic mask")
for path, data in ((doc, text), (session, source)):
    if path.read_text() != data:
        if not args.write:
            raise SystemExit(f"Stale {path.name}, run with --write")
        path.write_text(data)
