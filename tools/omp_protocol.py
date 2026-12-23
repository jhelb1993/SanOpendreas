"""Generate SA:MP tables from a local checkout or pinned open.mp sources."""
import hashlib
import pathlib
import re
import sys
import tempfile
import urllib.error
import urllib.request

RAKNET = "RakNet/64d8ddb14d3341436217a9a8815b9511016bb2fa"
SDK = "open.mp-sdk/08cc69a32d96c0eb8fe063d26c78259e54ca853f"
FILES = (
    (RAKNET, "SAMPRakNet.cpp", "39b15fb3d8d1a8d0de61bf29d2e6607032263928ac80a3328719badd68d7c079"),
    (RAKNET, "Source/StringCompressor.cpp", "d00257c94148890fd2997b5f43060065b4f5a46bbdf6312813cef20df673a673"),
    (SDK, "include/anim.hpp", "f0e905f97a433c89092a22a4a01010599d9219077e48a69e118d90d6a30281e3"),
)


def cached_sources(offline):
    root = pathlib.Path("build/mp/open.mp")
    for repo, name, digest in FILES:
        path = root / ("lib/RakNet" if repo == RAKNET else "SDK") / name
        if path.is_file() and hashlib.sha256(path.read_bytes()).hexdigest() == digest:
            continue
        if offline:
            return None
        url = f"https://raw.githubusercontent.com/openmultiplayer/{repo}/{name}"
        print(f"Fetching {url}", file=sys.stderr)
        try:
            with urllib.request.urlopen(url, timeout=15) as response:
                data = response.read(128 * 1024)
        except (OSError, urllib.error.URLError) as exc:
            print(f"open.mp download failed: {exc}", file=sys.stderr)
            return None
        if hashlib.sha256(data).hexdigest() != digest:
            sys.exit(f"SHA-256 mismatch for {name}. Refusing unverified open.mp data.")
        path.parent.mkdir(parents=True, exist_ok=True)
        # Concurrent platform builds share this cache.
        with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as tmp:
            tmp.write(data)
        pathlib.Path(tmp.name).replace(path)
    return root / "lib/RakNet/SAMPRakNet.cpp"


source = pathlib.Path(sys.argv[1]).resolve()
if not source.is_file() and "--auto" in sys.argv[2:]:
    source = cached_sources("--offline" in sys.argv[2:])
if not source or not source.is_file():
    print("Warning: Server queries only. Joining open.mp servers requires the protocol tables.", file=sys.stderr)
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
