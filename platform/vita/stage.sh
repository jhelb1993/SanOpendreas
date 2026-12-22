#!/bin/sh
# Usage: sh platform/vita/stage.sh game DESTINATION [--link|--update]
set -eu
source_dir=${1:?game directory required}
dest=${2:?destination for gameplay data required}
mode=${3:-copy}
case "$mode" in --link|--update|copy) ;; *) exit 2;; esac
if [ "$mode" != --update ] && [ -e "$dest" ]; then echo "$dest already exists" >&2; exit 1; fi
if ! [ "$(wc -c < "$source_dir/data/script/main.scm")" -eq 3079599 ] ||
   ! [ "$(wc -c < "$source_dir/data/script/script.img")" -eq 581632 ]; then
    echo "Expected GTA San Andreas PC 1.0 scripts in $source_dir/data/script" >&2
    exit 1
fi
mkdir -p "$dest"
set --
for path in audio/sfx/SCRIPT audio/streams/cutscene.dsst audio/streams/ambience.dsst audio/streams/aa.dsst audio/streams/beats.dsst \
  audio/streams/175.dbet audio/streams/176.dbet audio/streams/177.dbet audio/streams/178.dbet audio/streams/179.dbet \
  audio/streams/180.dbet audio/streams/181.dbet audio/streams/182.dbet audio/streams/183.dbet audio/streams/184.dbet SAMP/SAMP.img movies/Logo.mpg models/fronten2.txd models/txd/LOADSCS.txd data models/gta3.img models/gta_int.img models/player.img models/particle.txd \
  models/fonts.txd models/hud.txd models/generic/vehicle.txd anim/anim.img anim/ped.ifp \
  text/american.gxt audio/CONFIG/EventVol.dat audio/CONFIG/BankLkup.dat audio/CONFIG/PakFiles.dat \
  audio/sfx/GENRL audio/sfx/FEET audio/sfx/PAIN_A; do
    case "$path" in
        audio/sfx/SCRIPT|audio/streams/*.dsst|audio/streams/*.dbet|SAMP/SAMP.img|movies/*|models/fronten2.txd|models/txd/LOADSCS.txd)
            [ -f "$source_dir/$path" ] || continue ;;
    esac
    if [ "$mode" = --update ]; then
        set -- "$@" "$path"
        continue
    fi
    mkdir -p "$dest/$(dirname "$path")"
    if [ "$mode" = --link ]; then
        cp -al "$source_dir/$path" "$dest/$path"
    else
        cp -R "$source_dir/$path" "$dest/$path"
    fi
done
for sprite in "$source_dir"/models/txd/[Ll][Dd]_*.txd; do
    [ -f "$sprite" ] || continue
    if [ "$mode" = --update ]; then
        set -- "$@" "models/txd/${sprite##*/}"
        continue
    fi
    mkdir -p "$dest/models/txd"
    if [ "$mode" = --link ]; then
        cp -al "$sprite" "$dest/models/txd/"
    else
        cp "$sprite" "$dest/models/txd/"
    fi
done
if [ "$mode" = --update ]; then
    python3 "$(dirname "$0")/../../tools/stage_files.py" "$source_dir" "$dest" "$@"
fi
python3 "$(dirname "$0")/../../tools/stage_archive.py" "$source_dir" "$dest"
