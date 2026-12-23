"""Linux loopback regression. Run from the repository root with the open.mp server directory."""
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import time

server = Path(sys.argv[1]).resolve()
compiler = server / "qawno"
port = 18317
host = "127.0.0.1"


def add_collision(path, malformed):
    # Give the cone a distinctive top at local Z=1.75. Only the temporary
    # server fixture changes, and its base model remains a stock bin.
    mesh = bytearray(path.read_bytes())
    _, length, version = struct.unpack_from("<III", mesh)
    end = length + 12
    assert struct.unpack_from("<II", mesh, end - 12) == (3, 0)
    col = bytearray(120)
    col[:4] = b"COL3"
    struct.pack_into("<H", col, 74, 1)
    struct.pack_into("<I", col, 88, 0 if malformed else len(col) - 4)
    col.extend(struct.pack("<6f4B", -.3, -.3, 0, .3, .3, 1.75, 9, 0, 0, 0))
    struct.pack_into("<I", col, 4, len(col) - 8)
    plugin = struct.pack("<III", 0x253F2FA, len(col), version) + col
    struct.pack_into("<I", mesh, 4, length + len(plugin))
    struct.pack_into("<I", mesh, end - 8, len(plugin))
    path.write_bytes(mesh[:end] + plugin)


def run(root, fixture):
    broken = fixture == "broken"
    full = fixture == "full"
    models = root / "models"
    for sub in ("models", "gamemodes", "filterscripts", "scriptfiles", "sanopendreas"):
        (root / sub).mkdir(parents=True)
    (root / "components").symlink_to(server / "components", target_is_directory=True)
    (root / "config.json").write_text(json.dumps({
        "announce": False, "network": {"bind": host, "port": port},
        "artwork": {"enable": True, "port": port, "web_server_bind": host},
        "pawn": {"main_scripts": ["test 1"], "side_scripts": []},
        "rcon": {"enable": False},
    }))
    names = {"swat.dff", "swat.txd", "trafficcone.dff", "dyncones.txd"}
    with open("game/models/gta3.img", "rb") as archive:
        magic, count = struct.unpack("<4sI", archive.read(8))
        assert magic == b"VER2"
        for offset, blocks, _, entry in struct.iter_unpack("<IHH24s", archive.read(32 * count)):
            name = entry.split(b"\0")[0].decode("latin1").lower()
            if name in names:
                archive.seek(offset * 2048)
                (models / name).write_bytes(archive.read(blocks * 2048))
                names.remove(name)
    assert not names, names
    add_collision(models / "trafficcone.dff", fixture == "badcol")
    if broken:
        (models / "swat.dff").write_bytes(b"bad mesh")
        (models / "dyncones.txd").write_bytes(b"bad texture")
    # Put the live skin, collision and fallback objects beyond the old
    # 512-record limit. Shared files must still be verified just once.
    extra = 600 if fixture in ("valid", "broken") else 0
    prefix = ''.join(f'AddSimpleModel(-1, 1337, {-2000-i}, "trafficcone.dff", "dyncones.txd");\n'
                     for i in range(extra))
    if full:
        prefix = ''.join(f'AddSimpleModel(-1, 1337, {i}, "trafficcone.dff", "dyncones.txd");\n'
                         for i in range(-30000, -1001))
        prefix += ''.join(f'AddCharModel(7, {i}, "swat.dff", "swat.txd");\n'
                          for i in range(20002, 30001))
    (models / "artconfig.txt").write_text(prefix +
        'AddCharModel(7, 20001, "swat.dff", "swat.txd");\n'
        f'AddSimpleModel({0 if fixture == "valid" else -1}, 1337, -1000, "trafficcone.dff", "dyncones.txd");\n'
        'AddSimpleModel(-1, 1337, -1001, "swat.dff", "swat.txd");\n')
    script = '''#include <open.mp>
new cone;
main() {}
public OnPlayerCommandText(playerid, cmdtext[]) {
    if (!strcmp(cmdtext, "/private")) {
        #if defined STOCK_CONE
            DestroyObject(cone);
            cone = CreateObject(1238,2496.0,-1663.5,12.8,0.0,0.0,0.0);
        #endif
        SetObjectMaterial(cone, 0, -1001, "server_only", "SWAT");
    }
    else if (!strcmp(cmdtext, "/missing"))
        SetObjectMaterial(cone, 0, -1001, "server_only", "missing");
    else if (!strcmp(cmdtext, "/stock"))
        SetObjectMaterial(cone, 0, 1337, "swat.txd", "swat");
    else if (!strcmp(cmdtext, "/dense")) {
        for (new i=0;i<200;i++)
            CreateObject(-2000-i,2498.0+float(i%20),-1663.5+float(i/20),12.8,0.0,0.0,0.0);
        CreateObject(-2200,2595.0,-1663.5,80.0,0.0,0.0,0.0);
    }
    else if (!strcmp(cmdtext, "/probe")) SetPlayerPosFindZ(playerid,2595.0,-1663.5,90.0);
    else if (!strcmp(cmdtext, "/away")) SetPlayerVirtualWorld(playerid, 7);
    else if (!strcmp(cmdtext, "/home")) SetPlayerVirtualWorld(playerid, 0);
    else return 0;
    return 1;
}
public OnGameModeInit() {
    cone = CreateObject(-1000,2496.0,-1663.5,12.8,0.0,0.0,0.0);
    CreateObject(-1001,2495.0,-1724.0,12.8,0.0,0.0,0.0);
    AddPlayerClass(20001,2495.0,-1663.5,13.25,0.0);
    return 1;
}
public OnPlayerFinishedDownloading(playerid,virtualworld) {
    printf("Models confirmed %d world %d", playerid, virtualworld);
    return 1;
}
'''
    if fixture == "stock":
        script = "#define STOCK_CONE\n" + script
    (root / "gamemodes/test.pwn").write_text(script)
    subprocess.run([compiler / "pawncc", "test.pwn", f"-i{compiler}/include", "-otest.amx"],
                   cwd=root / "gamemodes", env=dict(os.environ, LD_LIBRARY_PATH=str(compiler)), check=True)
    (root / "sanopendreas/multiplayer.cfg").write_text(f"{host} {port} LocalDrive\n")
    with subprocess.Popen([server / "omp-server"], cwd=root) as proc:
        try:
            if full:
                log = root / "log.txt"
                for _ in range(600):
                    if proc.poll() is not None or (log.exists() and "Legacy Network started" in log.read_text()):
                        break
                    time.sleep(.1)
                else:
                    raise TimeoutError("open.mp did not finish registering models")
            time.sleep(1)
            assert proc.poll() is None
            env = dict(os.environ, HOME=str(root), XDG_DATA_HOME=str(root), SDL_VIDEODRIVER="offscreen",
                       SDL_AUDIODRIVER="dummy", PC_TEST_DRIVE="1", PC_TEST_FRONTEND="1", PC_TEST_JOIN="1",
                       PC_TEST_MP_DL="1", PC_TEST_DL_EXTRA=str(extra), PC_TEST_DL_FIXTURE="valid" if fixture == "stock" else fixture)
            if full:
                result = subprocess.run(["build/multiplayer-test", "--dl", str(port)], env=env,
                                        check=True, timeout=75, stdout=subprocess.PIPE, text=True)
                print(result.stdout)
                assert "DL spawn OK, 39001 models" in result.stdout
                assert "ackslimit" not in log.read_text()
                return
            subprocess.run(["build/linux/pc_walk_test", "game", root / "view"], env=env, check=True, timeout=90)
        finally:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
    assert "Models confirmed 0 world 0" in (root / "log.txt").read_text()
    if fixture == "valid":
        log = (root / "log.txt").read_text()
        assert "Models confirmed 0 world 7" in log and log.count("Models confirmed 0 world 0") >= 2
    # Count red pixels in the cone region of the fixed 640x360 spawn view.
    def red_pixels(name):
        image = (root / f"view-{name}.ppm").read_bytes().split(b"\n", 3)[3]
        assert len(image) == 640 * 360 * 3
        reds = 0
        for y in range(175, 260):
            for x in range(345, 415):
                i = (y * 640 + x) * 3
                r, g, b = image[i:i + 3]
                reds += r > 140 and g < 75 and b < 75
        return reds

    reds = red_pixels("joined")
    assert (reds > 100) == (not broken), reds
    if fixture in ("valid", "stock"):
        counts = [red_pixels(name) for name in ("private", "missing", "stock")]
        assert counts[0] < 50 and counts[1] > 100 and counts[2] < 50, counts
        print(f"{fixture} cone red pixels before and after server material changes:", reds, counts)


with tempfile.TemporaryDirectory() as tmp:
    for fixture in (("full",) if "--full" in sys.argv else ("valid", "stock", "badcol", "broken")):
        run(Path(tmp) / fixture, fixture)
print("0.3.DL full manifest OK" if "--full" in sys.argv else "0.3.DL skin, object, COL, LOD and malformed-file fallback OK")
