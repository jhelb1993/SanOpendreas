"""Run two local Linux clients against a disposable open.mp combat server."""
import json
import os
from pathlib import Path
import re
import socket
import subprocess
import sys
import tempfile
import time

from mp_trajectory import run_pair


def trial(server, root, jitter, loss, weapon=22, high_latency=False, seat_test=None, lag_mode=1, vehicle_shots=False):
    port = 18321
    if seat_test == 'tow':
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
            sock.bind(('127.0.0.1', 0))
            port = sock.getsockname()[1]
    qawno = server / 'qawno'
    (root/'components').symlink_to(server/'components', target_is_directory=True)
    for name in ('gamemodes', 'filterscripts', 'scriptfiles'):
        (root/name).mkdir()
    (root/'config.json').write_text(json.dumps({
        'announce': False, 'network': {'bind': '127.0.0.1', 'port': port},
        'game': {'lag_compensation_mode': lag_mode},
        'pawn': {'main_scripts': ['combat 1'], 'side_scripts': []},
        'rcon': {'enable': False},
    }))
    fixture = {None: 'mp_vehicle.pwn', 4: 'mp_visibility.pwn'}.get(weapon, 'mp_combat.pwn')
    subprocess.run([qawno/'pawncc', (Path('tools/tests')/fixture).resolve(),
                    f'-i{qawno}/include', '-ocombat.amx'], cwd=root/'gamemodes',
                   env=dict(os.environ, LD_LIBRARY_PATH=str(qawno)), check=True)
    with (root/'server.log').open('w') as output, subprocess.Popen(
            [server/'omp-server'], cwd=root, stdout=output, stderr=subprocess.STDOUT) as proc:
        try:
            time.sleep(1)
            assert proc.poll() is None
            profile = dict(delays=(.100, .150, .125, .200)) if high_latency else {}
            logs, received, dropped = run_pair(port, jitter, weapon, packet_loss=loss, seat_test=seat_test, **profile)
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
    if vehicle_shots:
        assert all('Combat car HP 992 tyre 1' in log for log in logs)
        assert len(re.findall(r'TYRES 1 0 [1-9]', server_log)) == 1, server_log[-1000:]
        assert server_log.count('SHOT 1 -> 1 weapon 22 kind 2') == (2 if lag_mode else 0), server_log[-1000:]
        assert 'TAKE ' not in server_log, server_log[-1000:]
        return
    if seat_test == 'tow':
        assert bool(dropped) == loss
        assert 'STATE 1 2 -> 1' in server_log, server_log[-1000:]
        assert 'TRAILER 1 6' in server_log and 'LOOSE 1 4 ' in server_log, server_log[-1000:]
        assert 'seats=15 loose=1 trailer=1 entry=1 exit=1' in logs[0], logs[0][-500:]
        assert 'Online seat changes, coasting and hitch OK' in logs[1], logs[1][-500:]
        print(f'Trailer, loose car and all seats OK, jitter {jitter}, dropped {dropped}/{received}')
        return
    if seat_test == 'bike':
        assert bool(dropped) == loss
        assert all('Bike rollout OK' in log for log in logs)
        assert 'STATE 0 3 -> 1' in server_log and 'STATE 1 2 -> 1' in server_log, server_log[-1100:]
        print(f'Bike driver and passenger falls OK, jitter {jitter}, dropped {dropped}/{received}')
        return
    if seat_test:
        marker = 'driver 0 verified' if seat_test == 'race' else 'done=1'
        assert all(marker in log for log in logs)
        assert server_log.count('STATE 1 1 -> 2') == int(seat_test == 'jack'), server_log[-1400:]
        print(f'Vehicle {seat_test} OK, jitter {jitter}')
        return
    if weapon is None:
        outcomes = []
        for log in logs:
            result = re.search(r'Impact (?:driver|observer) ([-.0-9]+) ([-.0-9]+) ([-.0-9]+) hp (\d+)', log)
            assert result, log[-900:]
            outcomes.append(tuple(map(float, result.groups())))
        a, b = outcomes
        error = sum((a[i]-b[i])**2 for i in range(3))**.5
        assert a[3] == b[3] and error < .05, outcomes
        for vehicle, seat in ((1, 0), (3, 1)):
            speeds = re.findall(
                rf'LOOSE 1 {vehicle} .*? seat={seat} velocity=([-.0-9]+),([-.0-9]+)',
                server_log)
            assert any(float(x) or float(y) for x, y in speeds), speeds
            assert len(speeds) >= 3 and all(
                float(x) == float(y) == 0 for x, y in speeds[-3:]), speeds
        assert bool(dropped) == loss
        print(f'Parked car HP {a[3]:.0f}, stop error {error:.3f} m, dropped {dropped}/{received}')
        return
    if weapon == 4:
        assert all("Paired team knife" in log for log in logs)
        print("Knife interruption, retry and terminal contact OK")
        return
    if weapon == 0:
        reports = re.findall(r'(GIVE|TAKE) 1 -> 0 weapon 0 part 3 amount 5.2', server_log)
        assert reports.count('GIVE') == reports.count('TAKE') == 3, server_log[-900:]
        print('Melee contact and recovery OK')
        return
    reports = re.findall(r'(GIVE|TAKE) 1 -> 0 weapon 22 part [3-9] amount 8\.25', server_log)
    assert reports.count('GIVE') == 4, server_log[-900:]
    phases = re.findall(r'Combat hit phase (\d+)', '\n'.join(logs))
    assert sorted(phases) == ['1', '2', '4', '8'], phases
    given, taken = (re.findall(rf'{event} 1 -> 0 weapon 22 part ([3-9]) amount 8\.25', server_log)
                    for event in ('GIVE', 'TAKE'))
    head, crouch = phases.index('1'), phases.index('2')
    assert given[head] == '9', (phases, given)
    assert all(f'Combat lag mode {lag_mode}' in log for log in logs), 'InitGame lag mode mismatch'
    shots = server_log.count('SHOT 1 -> 0 weapon 22 kind 1')
    assert shots == (4 if lag_mode else 0), server_log[-1200:]
    if not lag_mode:
        # Without rewind a moving target can leave the ray before fire arrives.
        assert 1 <= len(taken) <= 4, server_log[-1200:]
        print(f'Local fire replay OK, no BulletSync, reports {reports}')
        return
    assert (1 if loss else 4) <= len(taken) <= 4, server_log[-900:]
    # A lost BulletSync leaves no sequence index on the receiving side.
    if len(taken) == 4:
        assert taken[head] == '9' and given[crouch] == taken[crouch], (phases, given, taken)
        print(f'Combat head and crouch agree on parts {taken[head]} and {taken[crouch]}')
    assert server_log.count('EXIT 1 car ') == 1, server_log[-900:]
    assert bool(dropped) == loss
    print(f'Cover and movement OK, jitter {jitter}, high latency {high_latency}, dropped {dropped}/{received}, reports {reports}')


if __name__ == '__main__':
    vehicle_shots = '--vehicle-shots' in sys.argv
    if vehicle_shots:
        os.environ['PC_TEST_MP_VEHICLE_SHOTS'] = '1'
    if '--lag-modes' in sys.argv or vehicle_shots:
        for mode in (0, 1, 2):
            print(f'Server lag compensation mode {mode}')
            with tempfile.TemporaryDirectory() as tmp:
                trial(Path(sys.argv[1]).resolve(), Path(tmp), False, False, lag_mode=mode, vehicle_shots=vehicle_shots)
        sys.exit(0)
    if '--bike' in sys.argv or '--tow' in sys.argv:
        for jitter, loss in ((False, False), (True, False), (True, True)):
            with tempfile.TemporaryDirectory() as tmp:
                trial(Path(sys.argv[1]).resolve(), Path(tmp), jitter, loss, None, seat_test='tow' if '--tow' in sys.argv else 'bike')
        sys.exit(0)
    if '--seats' in sys.argv:
        for seat_test in ('race', 'jack', 'resist'):
            with tempfile.TemporaryDirectory() as tmp:
                trial(Path(sys.argv[1]).resolve(), Path(tmp), True, False, None, seat_test=seat_test)
        sys.exit(0)
    if '--collision' in sys.argv:
        for impaired in (False, True):
            with tempfile.TemporaryDirectory() as tmp:
                trial(Path(sys.argv[1]).resolve(), Path(tmp), impaired, impaired, None)
        sys.exit(0)
    with tempfile.TemporaryDirectory() as tmp:
        trial(Path(sys.argv[1]).resolve(), Path(tmp), False, False, 0)
    with tempfile.TemporaryDirectory() as tmp:
        trial(Path(sys.argv[1]).resolve(), Path(tmp), False, False, 4)
    for jitter, loss in ((False, False), (True, False), (True, True)):
        with tempfile.TemporaryDirectory() as tmp:
            trial(Path(sys.argv[1]).resolve(), Path(tmp), jitter, loss)
    with tempfile.TemporaryDirectory() as tmp:
        trial(Path(sys.argv[1]).resolve(), Path(tmp), True, True, high_latency=True)
