"""Fetch the optional FAAD2 decoder into the build tree."""
import hashlib
import io
from pathlib import Path
import sys
import tarfile
import urllib.request

root = Path(sys.argv[1])
url = "https://codeload.github.com/knik0/faad2/tar.gz/refs/tags/2.11.2"
with urllib.request.urlopen(url, timeout=45) as response:
    data = response.read(1024 * 1024)
if hashlib.sha256(data).hexdigest() != "3fcbd305e4abd34768c62050e18ca0986f7d9c5eca343fb98275418013065c0e":
    sys.exit("Unexpected FAAD2 archive")
with tarfile.open(fileobj=io.BytesIO(data)) as archive:
    for entry in archive:
        path = Path(entry.name).relative_to("faad2-2.11.2")
        if entry.isfile() and ".." not in path.parts and path.parts[0] in ("include", "libfaad", "COPYING"):
            target = root / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(archive.extractfile(entry).read())
