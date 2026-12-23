"""One loopback compatibility probe per supplied SA:MP 0.3.7 Linux build."""
import argparse
import hashlib
import os
from pathlib import Path
import secrets
import socket
import subprocess
import tempfile
import time


# Both packages advertise 0.3.7-R2. Identify the actual samp03svr binary.
BUILDS = {
    '90c62400928ffdb788520b69a7c4b9c509def8a2b429cbd329893c3976d761a9': 'R2-1',
    '0cdfa430392986b3a60f0b3bf6a641175679c3285fb452e1bdcf63321cfd9873': 'R2-2-1',
}


def check(server, compiler, root):
    version = BUILDS.get(hashlib.sha256(server.read_bytes()).hexdigest())
    if not version:
        raise ValueError(f'Unrecognized Linux samp03svr build: {server}')
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(('127.0.0.1', 0))
        port = sock.getsockname()[1]
    for name in ('gamemodes', 'filterscripts', 'scriptfiles'):
        (root / name).mkdir()
    subprocess.run([compiler / 'pawncc', Path(__file__).with_name('mp_keys.pwn').resolve(),
                    f'-i{compiler}/include', '-ocompat.amx', 'TEST_CLASSIC=1'],
                   cwd=root / 'gamemodes', env=dict(os.environ, LD_LIBRARY_PATH=str(compiler)), check=True)
    (root / 'server.cfg').write_text(
        f'bind 127.0.0.1\nport {port}\nannounce 0\nquery 1\nrcon 0\nrcon_password {secrets.token_hex(12)}\n'
        f'hostname Classic-{version}\nmaxplayers 4\ngamemode0 compat 1\n')
    log = root / 'server_log.txt'
    with subprocess.Popen([server], cwd=root, stdout=subprocess.DEVNULL) as proc:
        try:
            for _ in range(100):
                trace = log.read_text(errors='replace') if log.exists() else ''
                if proc.poll() is not None or 'Run time error' in trace:
                    raise RuntimeError(trace)
                if 'Number of vehicle models:' in trace:
                    break
                time.sleep(.05)
            else:
                raise RuntimeError('Server startup timed out\n' + trace)
            result = subprocess.run(['build/multiplayer-test', '--compat', str(port)],
                                    capture_output=True, text=True, timeout=23)
            trace = log.read_text(errors='replace')
        finally:
            proc.terminate()
            try:
                proc.wait(3)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
    query = (f'Info=Classic-{version} version=0.3.7-R2 ' in result.stdout
             and ' list=OK' in result.stdout and 'query=online' in result.stdout)
    joined = 'COMPAT_JOIN 0' in trace
    spawned = 'COMPAT_SPAWN 0' in trace
    dialog = result.returncode == 0 and 'Spawn and server dialog confirmed' in result.stdout
    spawn_status = str(spawned) if joined else 'not-reached'
    dialog_status = str(dialog) if spawned else 'not-reached'
    print(f'{version}: query={query} join={joined} spawn={spawn_status} dialog={dialog_status}', flush=True)
    if result.stderr:
        print(result.stderr.strip(), flush=True)
    if not query:
        print(result.stdout)
    return query and joined and spawned and dialog


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('qawno', type=Path)
    parser.add_argument('servers', nargs='+', type=Path)
    args = parser.parse_args()
    passed = True
    for binary in args.servers:
        with tempfile.TemporaryDirectory() as tmp:
            passed &= check(binary.resolve(), args.qawno.resolve(), Path(tmp))
    raise SystemExit(0 if passed else 1)
