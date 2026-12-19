"""Select local assets needed by the shared free-roam jobs."""
from pathlib import Path
import re
import shutil
import struct
import sys


def archive(src, dest, wanted, dependency=Path(__file__)):
    if dest.exists() and dest.stat().st_mtime >= max(src.stat().st_mtime, Path(__file__).stat().st_mtime, dependency.stat().st_mtime):
        return
    with src.open('rb') as f:
        magic, count = struct.unpack('<4sI', f.read(8))
        if magic != b'VER2':
            raise ValueError(src)
        entries = []
        for _ in range(count):
            offset, size, packed, name = struct.unpack('<IHH24s', f.read(32))
            if name.split(b'\0')[0].decode('latin1').lower() in wanted:
                entries.append((offset, size, packed, name))
        tmp = dest.with_suffix('.tmp')
        with tmp.open('wb') as out:
            out.write(struct.pack('<4sI', magic, len(entries)))
            block = (8 + 32*len(entries) + 2047)//2048
            for _, size, packed, name in entries:
                out.write(struct.pack('<IHH24s', block, size, packed, name))
                block += packed or size
            out.seek((out.tell()+2047)//2048*2048)
            for offset, size, packed, _ in entries:
                f.seek(offset*2048)
                length = (packed or size)*2048
                data = f.read(length)
                if len(data) != length:
                    raise ValueError(name)
                out.write(data)
        tmp.replace(dest)


def stage(root, dest):
    for name, size in (('main.scm', 3079599), ('script.img', 581632)):
        script = root/'data/script'/name
        if not script.is_file() or script.stat().st_size != size:
            raise SystemExit(f'Expected GTA San Andreas PC 1.0 file {script} ({size} bytes)')
    sprites = sorted(str(f.relative_to(root)) for f in (root/'models/txd').glob('[Ll][Dd]_*.txd'))
    for name in (*sprites, 'audio/sfx/SCRIPT', 'audio/streams/ambience.dsst', 'data/mpfonts.bin','data/default.ide','models/particle.txd','movies/Logo.mpg','models/txd/LOADSCS.txd','models/fronten2.txd'):
        source=root/name
        if source.is_file():
            target=dest/name
            target.parent.mkdir(parents=True, exist_ok=True)
            if not target.exists() or source.stat().st_mtime>target.stat().st_mtime:
                shutil.copy2(source,target)
    for name in ('text/american.gxt', 'models/fonts.txd', 'data/fonts.dat', 'models/hud.txd', 'data/weapon.dat', 'data/water.dat', 'data/surfaud.dat', 'audio/CONFIG/PakFiles.dat',
                 'audio/CONFIG/BankLkup.dat', 'audio/CONFIG/EventVol.dat',
                 'audio/sfx/GENRL', 'audio/sfx/PAIN_A', 'audio/sfx/FEET', 'data/vehicles.ide', 'data/carcols.dat', 'data/handling.cfg', 'data/surface.dat', 'data/surfinfo.dat',
                 'data/popcycle.dat', 'data/peds.ide', 'data/animgrp.dat', 'data/pedgrp.dat', 'data/pedstats.dat',
                 'data/script/main.scm', 'data/map.zon', 'data/info.zon', 'data/timecyc.dat',
                 'anim/ped.ifp', 'models/generic/vehicle.txd'):
        source = root/name
        target = dest/name
        target.parent.mkdir(parents=True, exist_ok=True)
        if not target.exists() or source.stat().st_size != target.stat().st_size or source.stat().st_mtime > target.stat().st_mtime:
            shutil.copy2(source, target)
    shutil.copytree(root/'data/Paths', dest/'data/Paths', dirs_exist_ok=True)
    models = {f'radar{i:02d}.txd' for i in range(144)}
    for name in ('knifecur','grenade','colt45','silenced','desert_eagle','chromegun','sawnoff','shotgspa',
                 'micro_uzi','mp5lng','tec9','ak47','m4','cuntgun','sniper','minigun','jetpack','cellphone'):
        models.update((name+'.dff',name+'.txd'))
    models.update('cj_beer_b_2.dff cj_ciggy.dff player_props.txd dyn_beer_1.dff break_bar.txd cj_pint_glass.dff cj_bar.txd'.split())
    for ide in ('peds', 'vehicles'):
        for line in (root/f'data/{ide}.ide').read_text(encoding='latin1').splitlines():
            # IDE entries can mix comma and whitespace separators.
            fields = line.lower().replace(',', ' ').split()
            if len(fields)<3 or not fields[0].isdigit():
                continue
            if ide == 'peds' or 400 <= int(fields[0]) <= 611:
                models.update((fields[1]+'.dff',fields[2]+'.txd'))
                if ide == 'vehicles':
                    models.update(f'{fields[1]}{i}.txd' for i in range(1,6))
    for line in (root/'data/maps/veh_mods/veh_mods.ide').read_text(encoding='latin1').splitlines():
        fields = line.lower().replace(',', ' ').split()
        if len(fields)>=3 and fields[0].isdigit() and 1000 <= int(fields[0]) <= 1193:
            models.update((fields[1]+'.dff',fields[2]+'.txd'))
    pickups = Path(__file__).resolve().parents[2]/'platform/pc/pickup_meshes.inc'
    for name in re.findall(r'"([a-z0-9_]+)"', pickups.read_text()):
        models.update((name+'.dff', name+'.txd'))
    aliases = Path(__file__).resolve().parents[2]/'src/multiplayer/skins.inc'
    for name in re.findall(r'"([a-z0-9_]+)"', aliases.read_text()):
        models.update((name+'.dff', name+'.txd'))
    if (root/'SAMP/SAMP.img').is_file():
        extra = {'handcuffs01.dff', 'police_things.txd', 'samp.ifp'}
        for name in re.findall(r'[{]3[01]\d, "([a-z0-9_]+)"', aliases.read_text()):
            extra.update((name+'.dff', name+'.txd'))
        (dest/'SAMP').mkdir(exist_ok=True)
        archive(root/'SAMP/SAMP.img', dest/'SAMP/SAMP.img', extra, aliases)
    archive(root/'models/gta3.img', dest/'models/gta3.img', models, max((aliases,pickups), key=lambda p:p.stat().st_mtime))
    archive(root/'models/player.img', dest/'models/player.img',
            set('vest.dff head.dff hands.dff jeans.dff sneaker.dff player_torso.txd player_face.txd vest.txd jeansdenim.txd sneakerbincblk.txd'.split()))
    # Server animations may come from any original IFP library.
    source=root/'anim/anim.img'
    target=dest/'anim/anim.img'
    if not target.exists() or target.stat().st_size!=source.stat().st_size or source.stat().st_mtime>target.stat().st_mtime:
        shutil.copy2(source,target)


if __name__ == '__main__':
    stage(Path(sys.argv[1]), Path(sys.argv[2]))
