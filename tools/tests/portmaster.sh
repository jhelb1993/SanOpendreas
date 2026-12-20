#!/bin/bash
# Exercise the staged launcher without running the ARM executable on the host.
set -eu
root=$(mktemp -d)
trap 'rm -r -- "$root"' EXIT
export XDG_DATA_HOME="$root/data"
pm="$XDG_DATA_HOME/PortMaster"
export directory="$root/test card"
ports="$directory/ports"
app="$ports/sanopendreas"
mkdir -p "$pm" "$ports"
python3 - "$ports" <<'PY'
import json, sys, zipfile
from xml.etree import ElementTree
with zipfile.ZipFile('build/portmaster/sanopendreas.zip') as archive:
    names = set(archive.namelist())
    assert names == {'SanOpendreas.sh', 'sanopendreas/sanopendreas.aarch64',
                     'sanopendreas/gl4es.aarch64/libGL.so.1', 'sanopendreas/gl4es.aarch64/LICENSE',
                     'sanopendreas/sanopendreas.port.json', 'sanopendreas/gameinfo.xml',
                     'sanopendreas/README.md'}
    assert json.loads(archive.read('sanopendreas/sanopendreas.port.json'))['attr']['arch'] == ['aarch64']
    assert ElementTree.fromstring(archive.read('sanopendreas/gameinfo.xml')).findtext('game/path') == './SanOpendreas.sh'
    for name in names:
        if name.endswith(('.aarch64','.so.1')):
            data = archive.read(name)
            assert data[:6] == b'\x7fELF\x02\x01' and data[18:20] == b'\xb7\x00'
    archive.extractall(sys.argv[1])
PY
cat > "$pm/control.txt" <<'MOCK'
GPTOKEYB=true
get_controls() { sdl_controllerconfig=test-pad; }
pm_message() { echo "$1"; }
pm_finish() { echo finished; }
pm_platform_helper() { test -x "$1"; }
MOCK
echo 'export LIBGL_ES=2' > "$pm/libgl_default.txt"
cat > "$app/sanopendreas.aarch64" <<'MOCK'
#!/bin/bash
[[ "$1" == "$PWD/game" && "$SDL_GAMECONTROLLERCONFIG" == test-pad &&
   "$XDG_DATA_HOME" == "$PWD/conf" && "$LIBGL_ES" == 2 &&
   "$SANOPENDREAS_PC_PACK" == "$PWD/pc-lowend.pak" ]] || exit 2
echo launched
MOCK
if DEVICE_ARCH=armhf bash "$ports/SanOpendreas.sh"; then exit 1; fi
grep -q '64-bit' "$app/log.txt"
if DEVICE_ARCH=aarch64 bash "$ports/SanOpendreas.sh"; then exit 1; fi
grep -q 'Copy GTA' "$app/log.txt"
mkdir -p "$app/game/models" "$app/game/data/script"
touch "$app/game/models/gta3.img" "$app/game/data/script/main.scm"
DEVICE_ARCH=aarch64 bash "$ports/SanOpendreas.sh"
grep -q launched "$app/log.txt"
grep -q finished "$app/log.txt"
echo 'PortMaster package and launcher checks passed'
