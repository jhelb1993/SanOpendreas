"""Test the shared object streamer against an isolated Linux open.mp DL server."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time


def run(server, root):
    host, port = '127.0.0.1', 18333
    (root / 'components').symlink_to(server / 'components', target_is_directory=True)
    for directory in ('gamemodes', 'filterscripts', 'scriptfiles', 'models'):
        (root / directory).mkdir()
    (root / 'models/artconfig.txt').touch()
    (root / 'config.json').write_text(json.dumps({
        'announce': False, 'network': {'bind': host, 'port': port, 'allow_037_clients': False},
        'artwork': {'enable': True, 'port': port, 'web_server_bind': host},
        'pawn': {'main_scripts': ['streaming 1'], 'side_scripts': []},
        'rcon': {'enable': False},
    }))
    compiler = server / 'qawno'
    subprocess.run([compiler / 'pawncc', Path('tools/tests/mp_streaming.pwn').resolve(),
                    f'-i{compiler}/include', '-ostreaming.amx'], cwd=root / 'gamemodes',
                   env=dict(os.environ, LD_LIBRARY_PATH=str(compiler)), check=True)
    log = root / 'server.log'
    with log.open('w') as output, subprocess.Popen(
            [server / 'omp-server'], cwd=root, stdout=output, stderr=subprocess.STDOUT) as proc:
        try:
            for _ in range(100):
                if proc.poll() is not None:
                    raise RuntimeError('open.mp exited during startup')
                if 'STREAM READY' in log.read_text(errors='replace'):
                    break
                time.sleep(.05)
            else:
                raise RuntimeError('open.mp startup timed out')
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
        run(Path(sys.argv[1]).resolve(), Path(folder))
