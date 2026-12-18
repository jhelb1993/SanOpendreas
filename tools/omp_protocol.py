"""Extract public legacy wire constants from a local openmultiplayer/RakNet checkout."""
import pathlib
import re
import sys

source = pathlib.Path(sys.argv[1])
if not source.is_file():
    print("// Query-only build")
    sys.exit()
data = source.read_text()
values = re.findall(r'0x([0-9a-fA-F]{2})', data.split('key[256]', 1)[1].split('}', 1)[0])
pairs = re.findall(r'\{\s*"([0-9A-F]+)",\s*"([0-9A-F]{40})"\s*\}', data)
if len(values) != 256 or len(set(values)) != 256 or len(pairs) != 256:
    sys.exit("Unsupported open.mp RakNet tables")
print("// Generated from openmultiplayer/RakNet SAMPRakNet.cpp")
print("#define MP_LEGACY 1")
print("constexpr unsigned char encodeByte[] = {", ','.join(str(values.index(f'{i:02X}')) for i in range(256)), "};")
print("constexpr struct {char challenge[20], reply[41];} replies[] = {")
for a, b in pairs:
    print('{"%s","%s"},' % (a, b))
print("};")

# Build the wire decoder at compile time. Equal weights are inserted first.
import heapq
compressor = source.parent / "Source" / "StringCompressor.cpp"
if compressor.exists():
    table = compressor.read_text().split("englishCharacterFrequencies", 1)[1].split("{", 1)[1].split("}", 1)[0]
    frequencies = list(map(int, re.findall(r"\b\d+\b", re.sub(r"//.*", "", table))))
    if len(frequencies) != 256:
        sys.exit("Invalid RakNet string frequency table")
    nodes = [(max(1, weight), -i) for i, weight in enumerate(frequencies)]
    heapq.heapify(nodes)
    print("#define MP_STRINGS 1\nconstexpr unsigned short mpTree[][2]={")
    for index in range(256, 511):
        a, left = heapq.heappop(nodes)
        b, right = heapq.heappop(nodes)
        print(f"{{{-left},{-right}}},")
        heapq.heappush(nodes, (a + b, -index))
    print("};")

# Packet 207 identifies an animation by its position in the SDK table.
import json
animations = source.parents[2] / "SDK/include/anim.hpp"
if animations.is_file():
    body = animations.read_text().split("AnimationNames[]", 1)[1].split("}", 1)[0]
    body = re.sub(r"//.*", "", body)
    names = re.findall(r'"([^"]*)"', body)
    if not names or names[0] or any(len(n) >= 80 for n in names):
        sys.exit("Unsupported open.mp animation table")
    print("#define MP_ANIMATIONS 1\nconstexpr const char *mpAnimations[]={")
    for name in names:
        print(json.dumps(name.upper()) + ",")
    print("};")
