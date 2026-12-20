#!/bin/sh
set -eu
mkdir -p "$1"
cd "$1"
fetch() {
    if [ ! -f "$1" ]; then
        curl --fail --location --retry 3 "$2" -o "$1.tmp"
        echo "$3  $1.tmp" | sha256sum -c -
        mv "$1.tmp" "$1"
    else
        echo "$3  $1" | sha256sum -c -
    fi
    tar xzf "$1"
}
fetch sdl.tar.gz https://www.libsdl.org/release/SDL2-2.32.10.tar.gz 5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
fetch gl.tar.gz "https://codeload.github.com/ptitSeb/gl4es/tar.gz/$2" 9d8d32f7e7b985d13d9c0aa6c3b51cd62383d935c514ce0a2bf2996caea14226
