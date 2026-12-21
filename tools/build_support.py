"""Preflight and cleanup for the root GNU Make targets."""
import os
from pathlib import Path
import platform
import shlex
import shutil
import subprocess
import sys
import tempfile


def check_game(root):
    errors = []
    for name, size in (('main.scm', 3079599), ('script.img', 581632)):
        p = root / 'data/script' / name
        if not p.is_file() or p.stat().st_size != size:
            errors.append(f'Expected GTA San Andreas PC 1.0 file {p} ({size} bytes)')
    for name in ('models/gta3.img', 'models/gta_int.img', 'data/gta.dat', 'anim/ped.ifp'):
        if not (root/name).is_file():
            errors.append(f'Missing {root/name}')
    return errors


def link_test(command, flags, libs):
    with tempfile.TemporaryDirectory() as tmp:
        try:
            result = subprocess.run(shlex.split(command) + flags +
                                    ['-x', 'c++', '-', '-o', tmp+'/check'] + libs,
                                    input=b'#include <zlib.h>\nint main(){return 0;}',
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            return result.returncode == 0
        except OSError:
            return False


def doctor(root, target):
    target = {'linux-x86-lowend': 'linux-lowend', 'linux-aarch64-rpi': 'rpi'}.get(target, target)
    errors = check_game(root)
    print('Game data:', '\n'.join(errors) if errors else 'PC 1.0 layout OK')
    host = platform.system()
    pro = Path(os.getenv('DEVKITPRO', '/opt/devkitpro'))
    arm = Path(os.getenv('DEVKITARM', pro/'devkitARM'))
    psp = Path(os.getenv('PSPDEV', Path.home()/'pspdev'))
    vita = Path(os.getenv('VITASDK', '/usr/local/vitasdk'))
    ds = Path(os.getenv('BLOCKSDS', '/opt/wonderful/thirdparty/blocksds/core'))
    wonderful = Path(os.getenv('WONDERFUL_TOOLCHAIN', '/opt/wonderful'))
    pi = '' if platform.machine() in ('aarch64', 'arm64') else 'aarch64-linux-gnu-'
    checks = {
        'linux': ['pkg-config'],
        'linux-lowend': ['pkg-config'],
        'openbsd': ['pkg-config'],
        'rpi': [os.getenv('RPI_CC', pi+'gcc'), os.getenv('RPI_CXX', pi+'g++'), 'pkg-config'],
        'switch': [Path(os.getenv('DEVKITA64', pro/'devkitA64'))/'bin/aarch64-none-elf-g++',
                   pro/'libnx/lib/libnx.a', pro/'libnx/default_icon.jpg',
                   *(pro/'tools/bin'/name for name in ('elf2nro', 'nacptool')),
                   *(pro/'portlibs/switch/lib'/f'lib{name}.a' for name in ('SDL2','EGL','glapi','drm_nouveau','z'))],
        'psp': [*(psp/'bin'/name for name in ('psp-g++','psp-gcc','psp-config','psp-prxgen','pack-pbp','mksfoex')),
                psp/'psp/sdk/lib/build.mak', psp/'psp/sdk/lib/libpspgu.a', psp/'psp/sdk/lib/libpspgum.a', psp/'psp/lib/libz.a'],
        '3ds': [arm/'bin/arm-none-eabi-g++', pro/'libctru/lib/libctru.a', pro/'libctru/lib/libcitro3d.a',
                *(pro/'tools/bin'/name for name in ('picasso', '3dsxtool', 'smdhtool'))],
        'vita': [*(vita/'bin'/name for name in ('arm-vita-eabi-g++', 'vita-pack-vpk', 'vita-make-fself', 'vita-elf-create')),
                 *(vita/'arm-vita-eabi/lib'/f'lib{name}.a' for name in ('vitaGL','vitashark','SDL2','z','mathneon','SceShaccCgExt'))],
    }
    checks['portmaster'] = checks['rpi']
    for mode in ('nds', 'dsi'):
        spec = 'ds' if mode == 'nds' else mode
        checks[mode] = [wonderful/'toolchain/gcc-arm-none-eabi/bin/arm-none-eabi-g++',
                        ds/f'sys/crts/{spec}_arm9.specs', ds/'tools/ndstool/ndstool']
    if target and target not in checks:
        sys.exit('Unknown TARGET. Choose ' + ', '.join(checks))
    failed = bool(errors)
    if not shutil.which('cc') or not link_test(os.getenv('HOST_CXX','c++'), ['-std=c++17'], ['-lz']):
        print('Missing host C compiler, C++17 compiler or zlib development files')
        failed = True
    for name, deps in checks.items():
        if target and name != target:
            continue
        missing = []
        if name == '3ds' and not (pro/'portlibs/3ds/lib/libz.a').is_file():
            if not (Path(os.getenv('ZLIB_ARCHIVE', '')).is_file() or
                    any(Path('/var/cache/distfiles').glob('zlib-*.tar.xz')) or
                    Path('build/3ds/zlib/.source').exists()):
                missing.append('3ds-zlib or ZLIB_ARCHIVE')
        if name == 'openbsd' and host != 'OpenBSD':
            missing.append('OpenBSD host')
        for dep in deps:
            if isinstance(dep, Path):
                if not dep.is_file():
                    missing.append(str(dep))
            elif not shutil.which(shlex.split(dep)[0]):
                missing.append(dep)
        if name in ('linux', 'linux-lowend', 'openbsd', 'rpi', 'portmaster') and not missing:
            env = os.environ.copy()
            flags = ['-m32'] if name == 'linux-lowend' else []
            compiler = os.getenv('CXX', 'c++')
            if name in ('rpi', 'portmaster'):
                compiler = os.getenv('RPI_CXX', pi+'g++')
                flags = ['-march=armv8-a'] + shlex.split(os.getenv('RPI_LDFLAGS', ''))
                if env.get('RPI_SYSROOT'):
                    rootfs = env['RPI_SYSROOT']
                    flags.append('--sysroot='+rootfs)
                    env['PKG_CONFIG_SYSROOT_DIR'] = rootfs
                    env['PKG_CONFIG_LIBDIR'] = (rootfs+'/usr/lib/aarch64-linux-gnu/pkgconfig:' +
                                                rootfs+'/usr/share/pkgconfig')
            pkg = shlex.split(os.getenv('SDL_PKG_CONFIG', 'pkg-config'))
            try:
                libs = subprocess.check_output(pkg+['--cflags','--libs','sdl2','gl'], text=True, env=env)
            except (OSError, subprocess.CalledProcessError):
                missing.append('SDL2 / OpenGL development packages')
            else:
                if not link_test(compiler, flags, shlex.split(libs)+['-lz']):
                    missing.append('working C++ toolchain with SDL2, GL and zlib for this architecture')
        print(f'{name}: ' + ('missing ' + ', '.join(missing) if missing else 'OK'))
        if target and missing:
            failed = True
    return failed


def clean(full):
    # Keep emulator profiles, saves, screenshots and unrelated files.
    build = Path('build')
    if build.is_symlink():
        sys.exit('Refusing to clean a symlinked build directory')
    paths = [build/name for name in ('tmp', 'multiplayer-test', 'mp/protocol.h')]
    for name in ('linux','linux-x86-lowend','linux-aarch64-rpi','openbsd','windows','3ds','vita','switch','portmaster','psp'):
        folder = build/name
        if folder.is_symlink():
            sys.exit(f'Refusing to clean symlink {folder}')
        if name == 'psp':
            paths.extend(folder/sub for sub in ('EBOOT.PBP','PARAM.SFO','sanopendreas.prx','convert','actors_convert','host','PSP/GAME/SanOpendreas/EBOOT.PBP'))
            if full:
                paths.extend((folder/'PSP',folder/'collision-data'))
        if name == 'portmaster':
            paths.extend(folder/sub for sub in ('tls','aac','sanopendreas.zip','sd/ports/sanopendreas/sanopendreas.aarch64'))
            if full:
                paths.extend(folder/sub for sub in ('libGL.so.1','sd/ports/sanopendreas/game','sd/ports/sanopendreas/pc-lowend.pak'))
        if name == 'switch':
            paths.extend(folder/sub for sub in ('engine','tls','aac','sanopendreas.nro','sanopendreas.nacp'))
        for pattern in ('*.o','*.d','sanopendreas','sanopendreas.exe','sanopendreas.vpk',
                        'sanopendreas.elf','sanopendreas.map','sanopendreas.smdh','sanopendreas.velf',
                        'sanopendreas.3dsx','sanopendreas-benchmark.3dsx','sanopendreas-benchmark.elf',
                        'pc_walk_test','mp_radio_test','pc_environment_test','host_test','visibility_test',
                        'eboot.bin','param.sfo','shader.shbin'):
            paths.extend(folder.glob(pattern))
        for sub in ('shared','src','platform','tools'):
            paths.append(folder/sub)
    for ext in ('nds','dsi'):
        for prefix in ('', 'fat-'):
            paths.append(build/f'{prefix}sanopendreas.{ext}')
    paths.append(build/'3ds/sd/3ds/sanopendreas/sanopendreas.3dsx')
    if full:
        paths += [build/name for name in (
            'pc_lowend','pc-lowend.pak','pc-lowend.pak.inputs','vita/convert','vita/game',
            'vita/world.vw','vita/world.vw.inputs','3ds/sd/3ds/sanopendreas/game','3ds/sd/3ds/sanopendreas/world.ctr',
            '3ds/sd/3ds/sanopendreas/world.dwld','3ds/collision','3ds/ctr_world',
            '3ds/world-64.ctr','3ds/world-128.ctr','3ds/zlib','mp/open.mp','assets_cache_native',
            'ds.inputs','asset_build','asset_manifest','asset_run','world_gx','sanopendreas')]
        paths.append(Path('nitrofs'))
    for p in paths:
        if any(parent.is_symlink() for parent in p.parents):
            sys.exit(f'Refusing to follow a symlink to {p}')
        if p.is_symlink() or p.is_file():
            p.unlink()
        elif p.is_dir():
            shutil.rmtree(p)
    print('Removed generated binaries' + (' and asset caches' if full else ''))


if __name__ == '__main__':
    action = sys.argv[1]
    if action == 'check':
        errors = check_game(Path(sys.argv[2]))
        if errors:
            sys.exit('\n'.join(errors) + '\nSet SOURCE to your GTA San Andreas PC 1.0 directory.')
        print('[check] GTA San Andreas PC 1.0 layout OK')
    elif action == 'doctor':
        sys.exit(doctor(Path(sys.argv[2]), sys.argv[3]))
    elif action in ('clean', 'distclean'):
        clean(action == 'distclean')
