"""Select local assets needed by the shared free-roam jobs."""
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from stage_files import copy_changed
from stage_archive import archive, stage_cameras


def stage_placements(root, dest):
    # The compact package has no GTA.DAT or full map IPLs. Preserve file order.
    files = {f.relative_to(root).as_posix().lower(): f
             for f in (root/'data/maps').rglob('*') if f.suffix.lower() == '.ipl'}
    audio = files.get('data/maps/audiozon.ipl')
    if audio:
        copy_changed(audio, dest/'data/maps/audiozon.ipl')
    sections = []
    for row in (root/'data/gta.dat').read_text(encoding='latin1').splitlines():
        parts = row.split()
        if len(parts) < 2 or parts[0] != 'IPL':
            continue
        path = files.get(parts[1].replace('\\', '/').lower())
        if not path:
            continue
        active = False
        for line in path.read_bytes().splitlines():
            if line.strip() in (b'enex', b'grge'):
                active = True
            if active:
                sections.append(line)
                if line.strip() == b'end':
                    active = False
    output = dest/'data/script_placements.ipl'
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(b'\n'.join(sections) + b'\n')


def stage(root, dest):
    for name, size in (('main.scm', 3079599), ('script.img', 581632)):
        script = root/'data/script'/name
        if not script.is_file() or script.stat().st_size != size:
            raise SystemExit(f'Expected GTA San Andreas PC 1.0 file {script} ({size} bytes)')
    stage_placements(root, dest)
    sprites = sorted(str(f.relative_to(root)) for f in (root/'models/txd').glob('[Ll][Dd]_*.txd'))
    tracks = ['audio/streams/cutscene.dsst', 'audio/streams/aa.dsst', 'audio/streams/beats.dsst', 'audio/streams/ambience.dsst']
    tracks.extend(f'audio/streams/{i}.dbet' for i in range(175, 185))
    for name in (*sprites, *tracks, 'audio/sfx/SCRIPT', 'data/mpfonts.bin','data/default.ide','models/particle.txd','movies/Logo.mpg','models/txd/LOADSCS.txd','models/fronten2.txd'):
        source=root/name
        if source.is_file():
            copy_changed(source, dest/name)
    for name in ('text/american.gxt', 'models/fonts.txd', 'data/fonts.dat', 'models/hud.txd', 'data/weapon.dat', 'data/water.dat', 'data/surfaud.dat', 'audio/CONFIG/PakFiles.dat',
                 'audio/CONFIG/BankLkup.dat', 'audio/CONFIG/EventVol.dat',
                 'audio/sfx/GENRL', 'audio/sfx/PAIN_A', 'audio/sfx/FEET', 'data/vehicles.ide', 'data/carcols.dat', 'data/handling.cfg', 'data/surface.dat', 'data/surfinfo.dat',
                 'data/popcycle.dat', 'data/peds.ide', 'data/animgrp.dat', 'data/pedgrp.dat', 'data/pedstats.dat',
                 'data/script/main.scm', 'data/script/script.img', 'data/map.zon', 'data/info.zon', 'data/timecyc.dat',
                 'anim/ped.ifp', 'models/generic/vehicle.txd'):
        copy_changed(root/name, dest/name)
    copy_changed(root/'data/Paths', dest/'data/Paths')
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
    deps = (aliases, pickups, root/'data/peds.ide', root/'data/vehicles.ide', root/'data/maps/veh_mods/veh_mods.ide')
    archive(root/'models/gta3.img', dest/'models/gta3.img', models, max(deps, key=lambda p:p.stat().st_mtime))
    archive(root/'models/player.img', dest/'models/player.img',
            set('vest.dff head.dff hands.dff jeans.dff sneaker.dff player_torso.txd player_face.txd vest.txd jeansdenim.txd sneakerbincblk.txd'.split()))
    stage_cameras(root, dest)
    # Server animations may come from any original IFP library.
    copy_changed(root/'anim/anim.img', dest/'anim/anim.img')


if __name__ == '__main__':
    dest = Path(sys.argv[2])
    stage(Path(sys.argv[1]), dest)
    if len(sys.argv) > 3:
        app, world, collision = map(Path, sys.argv[3:])
        copy_changed(app, dest.parent / app.name)
        copy_changed(world, dest.parent / 'world.ctr')
        copy_changed(collision, dest.parent / 'world.dwld')
