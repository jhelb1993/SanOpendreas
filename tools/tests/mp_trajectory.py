"""Compare two Linux clients on a local mp_avatars.pwn server."""
import argparse
import heapq
import math
import os
from pathlib import Path
import select
import socket
import subprocess
import tempfile
import time


def run_pair(port, impaired, weapon, *, seat_test=None, packet_loss=True, delays=(.065, .095, .075, .105)):
    server = ("127.0.0.1", port)
    clients = {}
    with tempfile.TemporaryDirectory() as tmp, socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as relay:
        # Keep the destination port unchanged for the legacy handshake.
        host = "127.0.0.3" if impaired else "127.0.0.2"
        relay.bind((host, port))
        deadline = time.monotonic() + 75
        queue = []
        received = dropped = 0
        observer = None

        def start(role, host):
            root = Path(tmp) / role
            config = root / "sanopendreas"
            config.mkdir(parents=True)
            (config / "multiplayer.cfg").write_text(f"{host} {port} Pair{int(impaired)}{role}\n")
            env = dict(os.environ, XDG_DATA_HOME=str(root), SDL_VIDEODRIVER="offscreen",
                       SDL_AUDIODRIVER="dummy", PC_TEST_FRONTEND="1", PC_TEST_DRIVE="1",
                       PC_TEST_JOIN="1", PC_TEST_PROJECTILE=str(weapon or 0))
            if seat_test:
                env["PC_TEST_MP_CAR"] = "1"
                if seat_test == "tow":
                    env["PC_TEST_MP_TOW"] = "1"
                elif seat_test == "bike":
                    env["PC_TEST_MP_BIKE"] = "driver" if role=="shooter" else "passenger"
                elif seat_test == "race":
                    env["PC_TEST_MP_RACE"] = str(Path(tmp) / "race")
                else:
                    env["PC_TEST_MP_JACK"] = "driver" if role=="observer" else role
                    if seat_test == "resist":
                        env["PC_TEST_MP_RESIST"] = "1"
            elif weapon is None:
                env.update(PC_TEST_MP_CAR="1", PC_TEST_MP_COLLISION="driver" if role=="shooter" else role)
            elif weapon == 4:
                env.update(PC_TEST_MP_STUNTS="1", PC_TEST_MP_KNIFE="attacker" if role=="shooter" else "target")
            else:
                env[{0: "PC_TEST_MP_MELEE", 22: "PC_TEST_MP_COMBAT"}.get(weapon, "PC_TEST_MP_TRAJECTORY")] = role
            command = ["build/linux/pc_walk_test", "game", str(root / "shot")]
            if seat_test == "tow" and role == "observer":
                command = ["build/multiplayer-test", "--traffic-relay", host, str(port)]
            with (root / "client.log").open("w") as log:
                clients[role] = subprocess.Popen(command,
                    env=env, stdout=log, stderr=subprocess.STDOUT)

        try:
            start("observer", host)
            ready = Path(tmp) / "observer" / "client.log"
            while len(clients) < 2 or any(p.poll() is None for p in clients.values()):
                now = time.monotonic()
                if now > deadline:
                    raise TimeoutError("Timed out waiting for both clients")
                if "shooter" not in clients:
                    if clients["observer"].poll() is not None:
                        raise RuntimeError(ready.read_text(errors="replace")[-1200:])
                    if b"Network spawn " in ready.read_bytes():
                        start("shooter", server[0])
                while queue and queue[0][0] <= now:
                    relay.sendto(heapq.heappop(queue)[1], observer)
                wait = min(.01, queue[0][0] - now) if queue else .01
                if not select.select([relay], [], [], wait)[0]:
                    continue
                data, peer = relay.recvfrom(65535)
                if peer == server and observer:
                    received += 1
                    if impaired and packet_loss and "shooter" in clients and received % 17 == 0:
                        dropped += 1
                        continue
                    delay = delays[received % len(delays)] if impaired and "shooter" in clients else 0
                    heapq.heappush(queue, (time.monotonic() + delay, data))
                elif peer[0] == server[0] and peer != server:
                    observer = peer
                    relay.sendto(data, server)
        finally:
            for process in clients.values():
                if process.poll() is None:
                    process.kill()
                process.wait()

        logs, errors = [], []
        for role, process in clients.items():
            log = (Path(tmp) / role / "client.log").read_text(errors="replace")
            if os.getenv("TRAJECTORY_LOG"):
                (Path(os.environ["TRAJECTORY_LOG"]) / f"{weapon}-{int(impaired)}-{role}.log").write_text(log)
            if process.returncode:
                errors.append(f"{role} failed\n{log[-1200:]}")
            logs.append(log)
        if errors:
            raise RuntimeError("\n".join(errors))
        return logs, received, dropped


def compare(port, impaired, weapon):
    logs, received, dropped = run_pair(port, impaired, weapon)
    paths = []
    for log in logs:
        samples = {}
        for line in log.splitlines():
            if line.startswith("Trajectory "):
                _, _, kind, life, *xyz = line.split()
                samples[(int(kind), int(life))] = tuple(map(float, xyz))
        paths.append(samples)
    a, b = paths
    flight = [math.dist(a[k], b[k]) for k in a.keys() & b.keys() if k[0] == weapon]
    impact = math.dist(next(v for k, v in a.items() if k[0] == 51),
                       next(v for k, v in b.items() if k[0] == 51))
    print(f"Weapon {weapon}, jitter {impaired}, dropped {dropped}/{received}, shared ticks {len(flight)}, "
          f"max flight error {max(flight, default=math.inf):.4f} m, impact error {impact:.4f} m")
    if (impaired and not dropped) or len(flight) < 2 or max(flight) > .1 or impact > .1:
        raise RuntimeError("Projectile paths diverged or too few matching samples")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", type=int)
    parser.add_argument("--weapon", type=int, choices=(35, 36, 39), default=35)
    options = parser.parse_args()
    compare(options.port, False, options.weapon)
    compare(options.port, True, options.weapon)
