"""Fetch pinned Mbed TLS sources and the handheld Mozilla trust store."""
import hashlib
import os
from pathlib import Path
import sys
import tarfile
import tempfile
import urllib.request

root = Path('build/tls')
root.mkdir(parents=True, exist_ok=True)


def fetch(name, url, digest):
    path = root / name
    if not path.exists():
        if os.environ.get('TLS_DOWNLOAD') == '0':
            raise SystemExit(f'Offline build requires {path}')
        with urllib.request.urlopen(url, timeout=45) as response:
            data = response.read(32 << 20)
        if hashlib.sha256(data).hexdigest() != digest:
            raise SystemExit(f'Checksum mismatch for {url}')
        with tempfile.NamedTemporaryFile(dir=root, delete=False) as tmp:
            tmp.write(data)
        os.replace(tmp.name, path)
    if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
        raise SystemExit(f'Checksum mismatch for {path}')
    return path


if sys.argv[1] == 'roots':
    pem = fetch('cacert-2026-12-03.pem', 'https://curl.se/ca/cacert-2026-12-03.pem',
                'e356a5219f234da64b8589947e3a6f1ed9fc0906358c8d354d804bf3c0ff2f12')
    with tempfile.NamedTemporaryFile(dir=root, mode='w', delete=False) as tmp:
        tmp.write('static const unsigned char roots[] = {\n')
        for line in pem.read_bytes().splitlines(keepends=True):
            tmp.write(','.join(map(str, line)) + ',\n')
        tmp.write('0};\n')
    os.replace(tmp.name, root / 'roots.h')
else:
    version = 'mbedtls-3.6.8'
    archive = fetch(version + '.tar.bz2',
                    f'https://github.com/Mbed-TLS/mbedtls/releases/download/{version}/{version}.tar.bz2',
                    'bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b')
    with tempfile.TemporaryDirectory(dir=root) as directory:
        with tarfile.open(archive) as source:
            for member in source:
                if member.isfile() and member.name.startswith(version + '/') and '..' not in Path(member.name).parts:
                    source.extract(member, directory)
        dest = root / version
        # Independent platform builds can share the same immutable source.
        try:
            os.rename(Path(directory) / version, dest)
        except OSError:
            if not (dest / 'include/mbedtls/ssl.h').is_file():
                raise
        (dest / '.ready').touch()
