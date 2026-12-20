"""Stage a local SD tree and a game-data-free PortMaster archive."""
from pathlib import Path
import hashlib
import shutil
import urllib.request
import zipfile

src = Path(__file__).resolve().parent
out = Path('build/portmaster')
ports = out/'sd/ports'
game = ports/'sanopendreas'
revision = '685ccc0a6557752f54390473bc73fb13d333a4de'
url = f'https://raw.githubusercontent.com/PortsMaster/PortMaster-New/{revision}/ports/a7xpg/a7xpg/gl4es.aarch64/libGL.so.1'
digest = '37927976ab5d8fb38a8d95e15b0817699698e6b947c138090ea7d99842b71736'


def package():
    binary = out/'sanopendreas'
    with binary.open('rb') as stream:
        header = stream.read(20)
    if header[:6] != b'\x7fELF\x02\x01' or header[18:20] != b'\xb7\x00':
        raise SystemExit('PortMaster requires an AArch64 Linux binary')
    gl = out/'libGL.so.1'
    if not gl.exists():
        with urllib.request.urlopen(url, timeout=30) as response:
            data = response.read(8 * 1024 * 1024)
        if hashlib.sha256(data).hexdigest() != digest:
            raise SystemExit('Unexpected GL4ES download')
        gl.write_bytes(data)
    if hashlib.sha256(gl.read_bytes()).hexdigest() != digest:
        raise SystemExit(f'Invalid GL4ES cache at {gl}')
    # Never walk the staged tree. It may contain game assets or saved credentials.
    files = {ports/'SanOpendreas.sh': src/'SanOpendreas.sh',
             game/'sanopendreas.aarch64': binary,
             game/'gl4es.aarch64/libGL.so.1': gl,
             game/'gl4es.aarch64/LICENSE': src/'LICENSE.gl4es',
             game/'sanopendreas.port.json': src/'port.json',
             game/'gameinfo.xml': src/'gameinfo.xml',
             game/'README.md': src/'README.md'}
    archive = out/'sanopendreas.zip'
    with zipfile.ZipFile(archive.with_suffix('.tmp'), 'w', zipfile.ZIP_DEFLATED) as package_zip:
        for target, source in files.items():
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, target)
            package_zip.write(target, target.relative_to(ports))
    archive.with_suffix('.tmp').replace(archive)
    print(f'[portmaster] {archive}')


if __name__ == '__main__':
    package()
