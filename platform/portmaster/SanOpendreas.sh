#!/bin/bash
XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}
for controlfolder in /opt/system/Tools/PortMaster /opt/tools/PortMaster "$XDG_DATA_HOME/PortMaster" /roms/ports/PortMaster; do
    [[ -f "$controlfolder/control.txt" ]] && break
done
source "$controlfolder/control.txt" || exit 1
[[ -f "$controlfolder/mod_${CFW_NAME}.txt" ]] && source "$controlfolder/mod_${CFW_NAME}.txt"
get_controls
GAMEDIR="/${directory#/}/ports/sanopendreas"
CONFDIR="$GAMEDIR/conf"
cd "$GAMEDIR" || exit 1
exec >log.txt 2>&1
trap 'pm_finish' EXIT
DEVICE_ARCH=${DEVICE_ARCH:-aarch64}
if [[ "$DEVICE_ARCH" != aarch64 ]]; then
    pm_message "SanOpendreas requires 64-bit ARM Linux."
    exit 1
fi
if [[ ! -f game/models/gta3.img || ! -f game/data/script/main.scm ]]; then
    pm_message "Copy GTA SA PC 1.0 data to ports/sanopendreas/game/"
    exit 1
fi
mkdir -p "$CONFDIR" || exit 1
export XDG_DATA_HOME="$CONFDIR"
export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"
export SANOPENDREAS_PC_PACK="$GAMEDIR/pc-lowend.pak"
if [[ -f "$controlfolder/libgl_${CFW_NAME}.txt" ]]; then
    source "$controlfolder/libgl_${CFW_NAME}.txt"
else
    source "$controlfolder/libgl_default.txt" || exit 1
fi
binary="sanopendreas.aarch64"
chmod +x "$binary"
$GPTOKEYB "$binary" &
pm_platform_helper "$GAMEDIR/$binary"
"./$binary" "$GAMEDIR/game"
