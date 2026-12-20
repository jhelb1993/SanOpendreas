"""Exercise registration and character persistence across a local open.mp restart."""
import json
import os
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile
import time


def visit(server, root, mode):
    log = root / (mode + '.log')
    dialogs_only = mode == 'dialogs'
    with log.open('w') as output, subprocess.Popen(
            [server / 'omp-server'], cwd=root, stdout=output, stderr=subprocess.STDOUT) as proc:
        try:
            for _ in range(100):
                if proc.poll() is not None:
                    raise RuntimeError('open.mp exited during startup')
                if ('DIALOGS READY' if dialogs_only else 'ACCOUNT READY') in log.read_text(errors='replace'):
                    break
                time.sleep(.05)
            else:
                raise RuntimeError('open.mp startup timed out')
            env = dict(os.environ, SDL_VIDEODRIVER='offscreen', SDL_AUDIODRIVER='dummy',
                       XDG_DATA_HOME=str(root / mode), PC_TEST_DRIVE='1', PC_TEST_JOIN='1')
            env['PC_TEST_MP_RP' if dialogs_only else 'PC_TEST_MP_ACCOUNT'] = mode
            subprocess.run(['build/linux/pc_walk_test', 'game', root / mode],
                           env=env, check=True, timeout=45)
        except Exception:
            print(log.read_text(errors='replace')[-1800:], file=sys.stderr)
            raise
        finally:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
    if dialogs_only:
        assert 'ROLEPLAY CONFIRMED' in log.read_text(errors='replace')
        return
    expected = 120 if mode == 'register' else 275
    assert f'ACCOUNT SPAWN 23 {expected}' in log.read_text(errors='replace')
    db = sqlite3.connect(root / 'scriptfiles/roleplay.db')
    try:
        assert db.execute('SELECT name, cash, other_cash FROM accounts').fetchall() == [('LocalDrive', 275, 90)]
    finally:
        db.close()


def run(server, root):
    (root / 'components').symlink_to(server / 'components', target_is_directory=True)
    for directory in ('gamemodes', 'filterscripts', 'scriptfiles', 'register', 'return', 'dialogs'):
        (root / directory).mkdir()
    for script, port, modes in [('mp_roleplay', 18329, ['dialogs']),
                                ('mp_account', 18332, ['register', 'return'])]:
        (root / 'config.json').write_text(json.dumps({
            'announce': False, 'network': {'bind': '127.0.0.1', 'port': port},
            'pawn': {'main_scripts': ['account 1'], 'side_scripts': []},
            'rcon': {'enable': False},
        }))
        compiler = server / 'qawno'
        subprocess.run([compiler / 'pawncc', Path(f'tools/tests/{script}.pwn').resolve(),
                        f'-i{compiler}/include', '-oaccount.amx'], cwd=root / 'gamemodes',
                       env=dict(os.environ, LD_LIBRARY_PATH=str(compiler)), check=True)
        for mode in modes:
            visit(server, root, mode)
    print('Account registration, server restart and character persistence OK')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='sanopendreas-account-') as folder:
        run(Path(sys.argv[1]).resolve(), Path(folder))
