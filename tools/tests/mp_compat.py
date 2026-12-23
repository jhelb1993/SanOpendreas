"""Check open.mp connection variants on loopback with an isolated input monitor."""
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time


def check(server, root, art, classic, encryption=False, query=True):
    host = '127.0.0.1'
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind((host, 0))
        port = sock.getsockname()[1]
    (root / 'config.json').write_text(json.dumps({
        'announce': False, 'enable_query': query,
        'network': {'bind': host, 'port': port, 'allow_037_clients': classic,
                    'use_omp_encryption': encryption},
        'artwork': {'enable': art, 'port': port, 'web_server_bind': host},
        'pawn': {'main_scripts': ['compat 1'], 'side_scripts': []},
        'rcon': {'enable': False},
    }))
    log = root / 'server.log'
    passed = True
    with log.open('w') as output, subprocess.Popen(
            [server / 'omp-server'], cwd=root, stdout=output, stderr=subprocess.STDOUT) as proc:
        try:
            for _ in range(100):
                if proc.poll() is not None:
                    raise RuntimeError(log.read_text(errors='replace'))
                if 'Legacy Network started' in log.read_text(errors='replace'):
                    break
                time.sleep(.05)
            else:
                raise RuntimeError('Server startup timed out')
            modes = [(False, False), (True, False)]
            if encryption or (art and classic and query):
                modes.extend([(False, True), (True, True)])
            for dl, require in modes:
                flag = '--compat' + ('-dl' if dl else '') + ('-omp' if require else '')
                output_start = log.stat().st_size
                result = subprocess.run(['build/multiplayer-test', flag, str(port)],
                                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=23)
                rules = ('query=online clients=' + ('both' if classic else 'dl') +
                         ' artwork=' + ('on' if art else 'off') if query else
                         'query=unavailable clients=unknown artwork=unknown')
                report = log.read_bytes()[output_start:]
                if require and not encryption:
                    ok = (result.returncode == 1 and 'OMP ENCRYPTION UNAVAILABLE' in result.stdout
                          and b'OMP_TRANSPORT' not in report)
                elif art and not classic and not dl:
                    ok = result.returncode == 1 and 'join/class selection (VERSION REJECTED)' in result.stdout
                else:
                    ok = (result.returncode == 0 and 'Spawn and server dialog confirmed' in result.stdout
                          and ('omp_receive=encrypted' if require else 'omp_receive=legacy') in result.stdout
                          and f'OMP_TRANSPORT 0 {int(require)} official=0'.encode() in report)
                ok = ok and rules in result.stdout.splitlines()
                if "--burst" in sys.argv:
                    ok = ok and "Four split dialogs recovered" in result.stdout
                print(f'art={art} allow037={classic} encryption={encryption} query={query} dl={dl} require={require}',
                      'PASS' if ok else 'FAIL', flush=True)
                if not ok:
                    print(result.stdout, flush=True)
                    passed = False
                time.sleep(.4)
        finally:
            proc.terminate()
            try:
                proc.wait(3)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
    if not passed:
        print(log.read_text(errors='replace')[-950:])
    return passed


def main(server):
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        (root / 'components').symlink_to(server / 'components', target_is_directory=True)
        for directory in ('gamemodes', 'filterscripts', 'scriptfiles', 'models'):
            (root / directory).mkdir()
        (root / 'models/artconfig.txt').touch()
        compiler = server / 'qawno'
        subprocess.run([compiler / 'pawncc', Path(__file__).with_name('mp_keys.pwn').resolve(),
                        f'-i{compiler}/include', '-ocompat.amx', 'TEST_OMP_ENCRYPTION=1'], cwd=root / 'gamemodes',
                       env=dict(os.environ, LD_LIBRARY_PATH=str(compiler)), check=True)
        cases = [(False, True), (True, True), (True, False), (False, False),
                 (True, True, True), (False, True, False, False)]
        if '--burst' in sys.argv:
            os.environ['PC_TEST_MP_BURST'] = '1'
            cases = [(True, True, True)]
        return all([check(server, root, *case) for case in cases])


if __name__ == '__main__':
    sys.exit(0 if main(Path(sys.argv[1]).resolve()) else 1)
