"""Run two local Linux clients against a disposable open.mp combat server."""
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

from mp_trajectory import run_pair


def trial(server, root, jitter, loss):
    port = 18321
    qawno = server / 'qawno'
    (root/'components').symlink_to(server/'components', target_is_directory=True)
    for name in ('gamemodes', 'filterscripts', 'scriptfiles'):
        (root/name).mkdir()
    (root/'config.json').write_text(json.dumps({
        'announce': False, 'network': {'bind': '127.0.0.1', 'port': port},
        'pawn': {'main_scripts': ['combat 1'], 'side_scripts': []},
        'rcon': {'enable': False},
    }))
    subprocess.run([qawno/'pawncc', Path('tools/tests/mp_combat.pwn').resolve(),
                    f'-i{qawno}/include', '-ocombat.amx'], cwd=root/'gamemodes',
                   env=dict(os.environ, LD_LIBRARY_PATH=str(qawno)), check=True)
    with (root/'server.log').open('w') as output, subprocess.Popen(
            [server/'omp-server'], cwd=root, stdout=output, stderr=subprocess.STDOUT) as proc:
        try:
            time.sleep(1)
            assert proc.poll() is None
            logs, received, dropped = run_pair(port, jitter, 22, packet_loss=loss)
        finally:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
    server_log = (root/'server.log').read_text(errors='replace')
    for log in logs:
        for line in log.splitlines():
            if line.startswith('Combat '):
                print(line)
    reports = re.findall(r'(GIVE|TAKE) 1 -> 0 weapon 22 part [3-9] amount 8\.25', server_log)
    assert reports.count('GIVE') == 4, server_log[-900:]
    assert (1 if loss else 4) <= reports.count('TAKE') <= 4, server_log[-900:]
    assert server_log.count('EXIT 1 car ') == 1, server_log[-900:]
    assert bool(dropped) == loss
    print(f'Cover and movement OK, jitter {jitter}, dropped {dropped}/{received}, reports {reports}')


if __name__ == '__main__':
    for jitter, loss in ((False, False), (True, False), (True, True)):
        with tempfile.TemporaryDirectory() as tmp:
            trial(Path(sys.argv[1]).resolve(), Path(tmp), jitter, loss)
