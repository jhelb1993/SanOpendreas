#!/bin/ksh
find game -depth -mindepth 1 -exec ksh -c 'for f do n="${f%/*}/$(printf "%s" "${f##*/}" | tr "[:upper:]" "[:lower:]")"; [ "$f" = "$n" ] || mv -i "$f" "$n"; done' ksh {} +
