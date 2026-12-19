"""Invalidate complete world packs at conversion boundaries, never at link time."""
import hashlib
from pathlib import Path
import subprocess
import sys


def inputs(root, stage):
    if stage == 'ds':
        yield from (p for p in sorted(root.rglob('*')) if p.is_file())
        return
    if stage == 'vita':
        yield Path('build/pc-lowend.pak')
        return
    # pc_source_id samples IMG archives and omits loose map files.
    yield root / 'anim/ped.ifp'
    for folder in ('data', 'models'):
        for path in sorted((root / folder).rglob('*')):
            if path.suffix.lower() in ('.img', '.ide', '.ipl', '.col', '.txd', '.dff', '.dat') and path.is_file():
                yield path


def convert(stage, source):
    root = Path(source).resolve()
    if stage == 'pc':
        tool, target = Path('build/pc_lowend'), Path('build/pc-lowend.pak')
    else:
        tool, target = Path('build/vita/convert'), Path('build/vita/world.vw')
    stamp = target.with_suffix(target.suffix + '.inputs')
    key = hashlib.sha256(b'' if stage == 'ds' else tool.read_bytes())
    for path in inputs(root, stage):
        stat = path.stat()
        key.update(f'{path}\0{stat.st_size}\0{stat.st_mtime_ns}\n'.encode())
    digest = key.hexdigest()
    if stage == 'ds':
        stamp = Path('build/ds.inputs')
        if not stamp.exists() or stamp.read_text() != digest:
            stamp.parent.mkdir(exist_ok=True)
            stamp.write_text(digest)
        return
    if target.is_file() and stamp.is_file():
        stat = target.stat()
        if stamp.read_text() == f'{digest} {stat.st_size} {stat.st_mtime_ns}':
            print(f'[cache] {target}')
            return
    print(f'[convert] {target}', flush=True)
    args = [str(tool), str(root)]
    if stage == 'pc':
        args.append('--force')
    subprocess.run(args, check=True)
    stat = target.stat()
    stamp.write_text(f'{digest} {stat.st_size} {stat.st_mtime_ns}')


if __name__ == '__main__':
    convert(sys.argv[1], sys.argv[2])
