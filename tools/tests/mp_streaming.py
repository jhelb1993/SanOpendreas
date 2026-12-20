"""Test object streaming and remote movement on an isolated Linux open.mp server."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time


def run(server, root, world=False, platform=False, gait=None, avatars=False, interface=False, watch=False):
    host = '127.0.0.1'
    render = watch or interface or world or platform or avatars or gait is not None
    if watch:
        port, fixture = 17777, 'mp_vehicle.pwn'
    elif interface:
        port, fixture = 17777, 'mp_interface.pwn'
    elif gait or avatars:
        port, fixture = 17779, 'mp_avatars.pwn'
    elif world:
        port, fixture = 17778, 'mp_world.pwn'
    elif platform:
        port, fixture = 17777, 'mp_visibility.pwn'
    else:
        port, fixture = 18333, 'mp_streaming.pwn'
    (root / 'components').symlink_to(server / 'components', target_is_directory=True)
    for directory in ('gamemodes', 'filterscripts', 'scriptfiles', 'models'):
        (root / directory).mkdir()
    (root / 'models/artconfig.txt').touch()
    (root / 'config.json').write_text(json.dumps({
        'announce': False, 'network': {'bind': host, 'port': port, 'allow_037_clients': render},
        'artwork': {'enable': not render, 'port': port, 'web_server_bind': host},
        'pawn': {'main_scripts': ['streaming 1'], 'side_scripts': []},
        'rcon': {'enable': False},
    }))
    compiler = server / 'qawno'
    defines = ['TEST_PLAYER_GAIT=1'] if avatars or gait == 'player' else []
    subprocess.run([compiler / 'pawncc', Path('tools/tests', fixture).resolve(),
                    f'-i{Path("tools/tests").resolve()}',
                    f'-i{compiler}/include', '-ostreaming.amx', *defines], cwd=root / 'gamemodes',
                   env=dict(os.environ, LD_LIBRARY_PATH=str(compiler)), check=True)
    log = root / 'server.log'
    with log.open('w') as output, subprocess.Popen(
            [server / 'omp-server'], cwd=root, stdout=output, stderr=subprocess.STDOUT) as proc:
        try:
            for _ in range(100):
                if proc.poll() is not None:
                    raise RuntimeError('open.mp exited during startup')
                if ('Legacy Network started' if render else 'STREAM READY') in log.read_text(errors='replace'):
                    break
                time.sleep(.05)
            else:
                raise RuntimeError('open.mp startup timed out')
            if render:
                env = dict(os.environ, SDL_VIDEODRIVER='offscreen', SDL_AUDIODRIVER='dummy',
                           XDG_DATA_HOME=str(root), PC_TEST_DRIVE='1', PC_TEST_JOIN='1')
                client = ['build/linux/pc_walk_test', 'game', root / 'view']
                if watch:
                    observer = Path('build/multiplayer-test').resolve()
                    with subprocess.Popen([observer, '--spectated', str(port)], cwd=root) as peer:
                        try:
                            for _ in range(120):
                                if 'WatchTarget has joined' in log.read_text(errors='replace'):
                                    break
                                time.sleep(.05)
                            else:
                                raise RuntimeError('spectator target failed to join')
                            subprocess.run(client, env=dict(env, PC_TEST_MP_WATCH='1'), check=True, timeout=45)
                            if 'SPECTATOR INPUT OK' not in log.read_text(errors='replace'):
                                raise RuntimeError('server did not receive spectator axes and jump')
                        finally:
                            peer.terminate()
                elif interface:
                    subprocess.run([Path('build/multiplayer-test').resolve(), '--interface'],
                                   check=True, cwd=root, timeout=30)
                    subprocess.run(client, env=dict(env, PC_TEST_MP_UI='1'), check=True, timeout=90)
                elif gait:
                    env['PC_TEST_MP_GAIT'] = gait
                    other = dict(env, PC_TEST_MP_GAIT_PAIR='2', XDG_DATA_HOME=str(root / 'second'))
                    with subprocess.Popen([*client[:2], root / 'second-view'], env=other) as peer:
                        try:
                            subprocess.run(client, env=dict(env, PC_TEST_MP_GAIT_PAIR='1'),
                                           check=True, timeout=90)
                            if peer.wait(timeout=30):
                                raise RuntimeError('second gait client failed')
                        finally:
                            if peer.poll() is None:
                                peer.kill()
                elif platform or avatars:
                    observer = [Path('build/multiplayer-test').resolve()]
                    if avatars:
                        env.update(PC_TEST_MP_AVATARS='1', PC_TEST_MP_EXTRAS='1')
                        observer.append('--props')
                    else:
                        env.update(PC_TEST_MP_STUNTS='1', PC_TEST_MP_PLATFORM='1')
                        observer.extend(['--object-surf', str(port)])
                    with subprocess.Popen(observer, cwd=root) as peer:
                        try:
                            subprocess.run(client, env=env, check=True, timeout=90)
                            if peer.wait(timeout=10):
                                raise RuntimeError('network observer failed')
                        finally:
                            if peer.poll() is None:
                                peer.kill()
                else:
                    subprocess.run(client, env=dict(env, PC_TEST_MP_WORLD='1'), check=True, timeout=90)
            else:
                subprocess.run([Path('build/multiplayer-test').resolve(), '--streaming', str(port)],
                               check=True, cwd=root, timeout=55)
        except Exception:
            print(log.read_text(errors='replace')[-1600:], file=sys.stderr)
            raise
        finally:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('server', type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--watch', action='store_true', help='test spectator cameras and packet 212')
    mode.add_argument('--interface', action='store_true', help='test dialogs, chat editing and TextDraw selection')
    mode.add_argument('--world', action='store_true', help='render custom map objects')
    mode.add_argument('--platform', action='store_true', help='ride a platform with a network observer')
    mode.add_argument('--avatars', action='store_true', help='check avatar actions and props with a network observer')
    mode.add_argument('--gait', choices=['swat', 'player'], help='compare two clients using skin or player gaits')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='sanopendreas-streaming-') as folder:
        run(args.server.resolve(), Path(folder), args.world, args.platform, args.gait, args.avatars, args.interface, args.watch)
