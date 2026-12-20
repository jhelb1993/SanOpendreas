"""Test the shared object streamer against an isolated Linux open.mp DL server."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time


def run(server, root, world=False):
    host, port = '127.0.0.1', 17778 if world else 18333
    fixture = 'mp_world.pwn' if world else 'mp_streaming.pwn'
    (root / 'components').symlink_to(server / 'components', target_is_directory=True)
    for directory in ('gamemodes', 'filterscripts', 'scriptfiles', 'models'):
        (root / directory).mkdir()
    (root / 'models/artconfig.txt').touch()
    (root / 'config.json').write_text(json.dumps({
        'announce': False, 'network': {'bind': host, 'port': port, 'allow_037_clients': world},
        'artwork': {'enable': not world, 'port': port, 'web_server_bind': host},
        'pawn': {'main_scripts': ['streaming 1'], 'side_scripts': []},
        'rcon': {'enable': False},
    }))
    compiler = server / 'qawno'
    subprocess.run([compiler / 'pawncc', Path('tools/tests', fixture).resolve(),
                    f'-i{Path("tools/tests").resolve()}',
                    f'-i{compiler}/include', '-ostreaming.amx'], cwd=root / 'gamemodes',
                   env=dict(os.environ, LD_LIBRARY_PATH=str(compiler)), check=True)
    log = root / 'server.log'
    with log.open('w') as output, subprocess.Popen(
            [server / 'omp-server'], cwd=root, stdout=output, stderr=subprocess.STDOUT) as proc:
        try:
            for _ in range(100):
                if proc.poll() is not None:
                    raise RuntimeError('open.mp exited during startup')
                if ('Legacy Network started' if world else 'STREAM READY') in log.read_text(errors='replace'):
                    break
                time.sleep(.05)
            else:
                raise RuntimeError('open.mp startup timed out')
            if world:
                env = dict(os.environ, SDL_VIDEODRIVER='offscreen', SDL_AUDIODRIVER='dummy',
                           XDG_DATA_HOME=str(root), PC_TEST_DRIVE='1', PC_TEST_JOIN='1', PC_TEST_MP_WORLD='1')
                subprocess.run(['build/linux/pc_walk_test', 'game', root / 'view'],
                               env=env, check=True, timeout=90)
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
    with tempfile.TemporaryDirectory(prefix='sanopendreas-streaming-') as folder:
        run(Path(sys.argv[1]).resolve(), Path(folder), '--world' in sys.argv[2:])
