"""Run from the project root. Exercise Make shortcuts in a disposable tree."""
from pathlib import Path
import shutil
import subprocess
import tempfile


def run(root, *args, success=True):
    result = subprocess.run(['make', '-j4', *args], cwd=root,
                            capture_output=True, text=True)
    assert (result.returncode == 0) == success, result.stdout + result.stderr
    return result.stdout + result.stderr


with tempfile.TemporaryDirectory() as folder:
    root = Path(folder)
    (root/'tools').mkdir()
    for name in ('targets.mk', 'build_support.py', 'stage_files.py', 'pack_world.py'):
        shutil.copy2('tools/'+name, root/'tools')
    (root/'Makefile').write_text('include tools/targets.mk\n')
    (root/'platform/pc').mkdir(parents=True)
    (root/'platform/pc/Makefile').write_text('linux:\n\t@echo compiled\n')
    assert 'compiled' in run(root, 'linux', 'ASSETS=0')
    assert 'main.scm' in run(root, 'linux', success=False)
    source = root/'Game Data'
    for name, size in [('data/script/main.scm', 3079599), ('data/script/script.img', 581632),
                       ('models/gta3.img', 50), ('models/gta_int.img', 50),
                       ('data/gta.dat', 50), ('anim/ped.ifp', 50)]:
        path = source/name
        path.parent.mkdir(exist_ok=True, parents=True)
        with path.open('wb') as f:
            f.truncate(size)
    assert 'compiled' in run(root, 'linux', 'SOURCE='+str(source))
    (source/'data/script/main.scm').write_bytes(b'wrong version')
    assert '3079599' in run(root, 'linux', 'SOURCE='+str(source), success=False)

    # Use stub profiles to exercise host selection without cross-compiling.
    (root/'platform/pc/Makefile').write_text(
        'linux linux-x86-lowend linux-aarch64-rpi openbsd:\n'
        '\t@mkdir -p build/$@\n\t@echo $@ >build/$@/sanopendreas\n')
    stage = root/'package root'
    args = ['DESTDIR='+str(stage), 'PREFIX=/usr']
    exe = stage/'usr/bin/sanopendreas'
    for host, arch, profile in [('Linux','x86_64','linux'), ('Linux','i686','linux-x86-lowend'),
                                ('Linux','aarch64','linux-aarch64-rpi'), ('OpenBSD','amd64','openbsd')]:
        run(root, 'install', 'UNIX_HOST='+host, 'UNIX_ARCH='+arch, *args)
        assert exe.read_text().strip() == profile and exe.stat().st_mode & 0o777 == 0o755
    run(root, 'install', 'TARGET=vita', *args, success=False)
    sibling = exe.with_name('other')
    sibling.touch()
    run(root, 'uninstall', *args)
    run(root, 'uninstall', *args)
    assert sibling.is_file() and not exe.exists()

    (root/'build').mkdir(exist_ok=True)
    tool = root/'build/pc_lowend'
    tool.write_text('#!/bin/sh\necho converted >> build/pc-lowend.pak\n')
    tool.chmod(0o755)
    def pack():
        subprocess.run(['python3', 'tools/pack_world.py', 'pc', str(source)], cwd=root, check=True)
    pack()
    pack()
    (source/'data/map.ipl').write_bytes(b'changed')
    pack()
    assert (root/'build/pc-lowend.pak').read_text().count('converted') == 2

    binaries = ['build/linux/sanopendreas', 'build/vita/shared/test.o', 'build/vita/sanopendreas.vpk',
                'build/3ds/sd/3ds/sanopendreas/sanopendreas.3dsx', 'build/fat-sanopendreas.nds']
    caches = ['build/pc-lowend.pak', 'build/3ds/world-64.ctr', 'build/vita/game/data/gta.dat',
              'build/mp/open.mp/SDK/include/anim.hpp', 'nitrofs/.stamp']
    keep = ['build/emulator/save.sav', 'build/3ds/sd/3ds/sanopendreas/multiplayer.cfg',
            'build/verification/report', 'Game Data/data/gta.dat']
    for name in binaries + caches + keep:
        path = root/name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.touch()
    run(root, 'clean', 'linux', success=False)
    assert all((root/p).exists() for p in binaries)
    run(root, 'clean')
    assert not any((root/p).exists() for p in binaries)
    assert all((root/p).exists() for p in caches+keep)
    run(root, 'distclean')
    assert not any((root/p).exists() for p in caches)
    assert all((root/p).exists() for p in keep)
print('Build shortcuts, Unix installation, validation, incremental conversion and cleanup OK')
