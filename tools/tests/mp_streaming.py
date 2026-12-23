"""Test object streaming and remote movement on an isolated Linux open.mp server."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time


def run(server, root, world=False, platform=False, gait=None, avatars=False, interface=False, watch=False, physics=False, interiors=False, targets=False, death=False, pickups=False, wreck=False, actors=False, hud=False, menus=False):
    host = '127.0.0.1'
    render = menus or hud or actors or wreck or pickups or death or targets or interiors or physics or watch or interface or world or platform or avatars or gait is not None
    if hud:
        port, fixture = 17949, 'mp_actors.pwn'
    elif actors:
        port, fixture = 17777, 'mp_actors.pwn'
    elif pickups:
        port, fixture = 17777, 'mp_pickups.pwn'
    elif death:
        port, fixture = 17777, 'mp_death.pwn'
    elif interiors:
        port, fixture = 17777, 'mp_interiors.pwn'
    elif physics:
        port, fixture = 17777, 'mp_physics.pwn'
    elif watch:
        port, fixture = 17777, 'mp_vehicle.pwn'
    elif interface:
        port, fixture = 17777, 'mp_interface.pwn'
    elif gait or avatars:
        port, fixture = 17779, 'mp_avatars.pwn'
    elif world:
        port, fixture = 17778, 'mp_world.pwn'
    elif platform or targets or wreck or menus:
        port, fixture = 17777, 'mp_visibility.pwn'
    else:
        port, fixture = 18333, 'mp_streaming.pwn'
    (root / 'components').symlink_to(server / 'components', target_is_directory=True)
    for directory in ('gamemodes', 'filterscripts', 'scriptfiles', 'models'):
        (root / directory).mkdir()
    (root / 'models/artconfig.txt').touch()
    (root / 'config.json').write_text(json.dumps({
        'max_bots': 4 if actors or hud else 0, 'announce': False, 'network': {'bind': host, 'port': port, 'allow_037_clients': render},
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
                if targets or wreck or menus:
                    data = root / 'sanopendreas'
                    data.mkdir(exist_ok=True)
                    (data / 'multiplayer.cfg').write_text(f'{host} {port} LocalDrive\n')
                    env['PC_TEST_FRONTEND'] = '1'
                if hud:
                    test = Path('build/multiplayer-test').resolve()
                    with subprocess.Popen([test, '--hud-watch', str(port)], cwd=root) as peer:
                        try:
                            subprocess.run([test, '--hud-send', str(port)], cwd=root, check=True, timeout=25)
                            if peer.wait(timeout=20):
                                raise RuntimeError('observer did not receive the chat bubble')
                        finally:
                            if peer.poll() is None:
                                peer.kill()
                elif actors:
                    subprocess.run(client, env=dict(env, PC_TEST_MP_ACTORS='1'), check=True, timeout=90)
                    hits = [line for line in log.read_text(errors='replace').splitlines() if 'Actor hit ' in line]
                    if len(hits) != 1 or 'weapon 16 part 3 damage 25.' not in hits[0]:
                        raise RuntimeError(f'unexpected actor damage callbacks {hits}')
                elif targets:
                    with subprocess.Popen(client, env=dict(env, PC_TEST_MP_VISIBILITY='1')) as local:
                        try:
                            for _ in range(400):
                                if 'LocalDrive has joined' in log.read_text(errors='replace'):
                                    break
                                if local.poll() is not None:
                                    raise RuntimeError('client exited before joining')
                                time.sleep(.05)
                            else:
                                raise RuntimeError('first client did not join')
                            observer = Path('build/multiplayer-test').resolve()
                            with subprocess.Popen([observer, '--visibility-peer', str(port)], cwd=root) as peer:
                                try:
                                    if local.wait(timeout=60) or peer.wait(timeout=10):
                                        raise RuntimeError('target check failed')
                                finally:
                                    if peer.poll() is None:
                                        peer.kill()
                        finally:
                            if local.poll() is None:
                                local.kill()
                elif wreck:
                    subprocess.run(client, env=dict(env, PC_TEST_MP_STUNTS='1', PC_TEST_MP_WRECK='1'),
                                   check=True, timeout=75)
                    trace = log.read_text(errors='replace')
                    assert trace.count('Vehicle death test vehicle=') == 1 and 'reporter=0 stage=3' in trace
                elif pickups:
                    subprocess.run(client, env=dict(env, PC_TEST_MP_PICKUPS='1', PC_TEST_MP_POOLS='1'),
                                   check=True, timeout=100)
                    trace = log.read_text(errors='replace')
                    assert trace.count('Money pickup confirmed for 0') == 1
                    for gate in ('normal', 'race'):
                        for event in ('enter', 'leave'):
                            assert trace.count(f'GATE {gate} {event} 0') == 1, (gate, event)
                elif death:
                    subprocess.run(client, env=dict(env, PC_TEST_MP_DEATH='1'), check=True, timeout=100)
                    trace = log.read_text(errors='replace')
                    assert trace.count('DEATH 0 killer ') == 6 and trace.count('SPAWN 0 model ') == 7
                    assert trace.count('REQUEST 0') == 6
                elif interiors:
                    subprocess.run(client, env=dict(env, PC_TEST_MP_INTERIORS='1'), check=True, timeout=90)
                    changes = [line.split('AREA ')[1].strip() for line in log.read_text(errors='replace').splitlines() if 'AREA ' in line]
                    if changes[:4] != ['0 3', '3 10', '10 6', '6 0']:
                        raise RuntimeError(f'Unexpected interior reports: {changes}')
                elif physics:
                    observer = Path('build/multiplayer-test').resolve()
                    with subprocess.Popen([observer, '--physics-peer', str(port)], cwd=root) as peer:
                        try:
                            subprocess.run(client, env=dict(env, PC_TEST_MP_PHYSICS='1'), check=True, timeout=90)
                            if peer.wait(timeout=10):
                                raise RuntimeError('remote vehicle correction check failed')
                        finally:
                            if peer.poll() is None:
                                peer.kill()
                elif watch or menus:
                    observer = Path('build/multiplayer-test').resolve()
                    with subprocess.Popen([observer, '--spectated', str(port)], cwd=root) as peer:
                        try:
                            for _ in range(120):
                                if 'WatchTarget has joined' in log.read_text(errors='replace'):
                                    break
                                time.sleep(.05)
                            else:
                                raise RuntimeError('spectator target failed to join')
                            if menus:
                                env.update(PC_TEST_MP_STUNTS='1', PC_TEST_LEGACY_MENU='1', PC_TEST_MP_SCORES='1')
                            else:
                                env['PC_TEST_MP_WATCH'] = '1'
                            subprocess.run(client, env=env, check=True, timeout=45)
                            trace = log.read_text(errors='replace')
                            if menus:
                                assert trace.count('selected row 2') == trace.count('selected row 0') == 1
                                assert trace.count('Legacy menu exit 1') == 1
                                assert trace.count('Scoreboard click 1 -> 0') == trace.count('Scoreboard click') == 2
                            elif 'SPECTATOR INPUT OK' not in trace:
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
    mode.add_argument('--menus', action='store_true', help='test server menus and scoreboard callbacks with two clients')
    mode.add_argument('--hud', action='store_true', help='test chat bubbles with two open.mp clients')
    mode.add_argument('--actors', action='store_true', help='test server actors and a moving open.mp NPC')
    mode.add_argument('--wreck', action='store_true', help='observe, repair and report a destroyed vehicle')
    mode.add_argument('--pickups', action='store_true', help='test all race gates, map icons and pickup contacts')
    mode.add_argument('--death', action='store_true', help='test death, class selection and respawns')
    mode.add_argument('--targets', action='store_true', help='test camera and weapon targets independently')
    mode.add_argument('--interiors', action='store_true', help='test interiors with exterior bounds')
    mode.add_argument('--physics', action='store_true', help='test world bounds and server physics')
    mode.add_argument('--watch', action='store_true', help='test spectator cameras and packet 212')
    mode.add_argument('--interface', action='store_true', help='test dialogs, chat editing and TextDraw selection')
    mode.add_argument('--world', action='store_true', help='render custom map objects')
    mode.add_argument('--platform', action='store_true', help='ride a platform with a network observer')
    mode.add_argument('--avatars', action='store_true', help='check avatar actions and props with a network observer')
    mode.add_argument('--gait', choices=['swat', 'player'], help='compare two clients using skin or player gaits')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='sanopendreas-streaming-') as folder:
        run(args.server.resolve(), Path(folder), args.world, args.platform, args.gait, args.avatars, args.interface, args.watch, args.physics, args.interiors, args.targets, args.death, args.pickups, args.wreck, args.actors, args.hud, args.menus)
