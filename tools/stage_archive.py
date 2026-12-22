"""Select whole VER2 entries without decoding the payloads."""
from pathlib import Path
import struct
import sys


def archive(src, dest, wanted, dependency=Path(__file__)):
    if dest.exists() and dest.stat().st_mtime >= max(src.stat().st_mtime, Path(__file__).stat().st_mtime, dependency.stat().st_mtime):
        return
    include = wanted if callable(wanted) else wanted.__contains__
    dest.parent.mkdir(parents=True, exist_ok=True)
    with src.open('rb') as f:
        magic, count = struct.unpack('<4sI', f.read(8))
        if magic != b'VER2':
            raise ValueError(src)
        entries = []
        for _ in range(count):
            offset, size, packed, name = struct.unpack('<IHH24s', f.read(32))
            key = name.split(b'\0')[0].decode('latin1').lower()
            if include(key):
                entries.append((offset, size, packed, name))
        tmp = dest.with_suffix('.tmp')
        with tmp.open('wb') as out:
            out.write(struct.pack('<4sI', magic, len(entries)))
            block = (8 + 32*len(entries) + 2047)//2048
            for _, size, packed, name in entries:
                out.write(struct.pack('<IHH24s', block, size, packed, name))
                block += packed or size
            out.seek((out.tell()+2047)//2048*2048)
            for offset, size, packed, name in entries:
                f.seek(offset*2048)
                length = (packed or size)*2048
                data = f.read(length)
                if len(data) != length:
                    raise ValueError(name)
                out.write(data)
        tmp.replace(dest)


def stage_cameras(root, dest):
    src = root / 'anim/cuts.img'
    if src.is_file():
        archive(src, dest / 'anim/cuts.img', lambda key: key.endswith(('.cut', '.dat')) or key in ('prolog1.ifp', 'prolog3.ifp', 'intro1a.ifp', 'intro1b.ifp'))
    models = root / 'models/cutscene.img'
    if models.is_file():
        archive(models, dest / 'models/cutscene.img', {
            name + ext for name in ('cssuitcase', 'csstew', 'cstaxi92', 'csbogman', 'cs9mm',
                                    'cscopcarla92', 'csgizmo', 'cshandcuff', 'cshernandez',
                                    'csmoneystck', 'cspulaski', 'cstenpenny', 'csbat', 'csframe',
                                    'csmomchair', 'cssmoke', 'csflower', 'cskendl', 'csryder', 'cssweet') for ext in ('.dff', '.txd')
        })


if __name__ == '__main__':
    stage_cameras(Path(sys.argv[1]), Path(sys.argv[2]))
