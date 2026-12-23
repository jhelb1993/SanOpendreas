# SanOpendreas for PortMaster

Experimental local build for 64-bit ARM Linux handhelds with two analog sticks,
SDL2, OpenGL ES 2 and a recent glibc. Device compatibility is unverified.
The shared SDL client includes the SCM interpreter and experimental multiplayer.
**Only open.mp servers are supported.** Classic SA:MP servers are unsupported.
Thanks to the PortMaster and GL4ES developers for the handheld runtime and GL support.

## Installation

Copy the contents of `build/portmaster/sd/ports/` into the firmware's
`ports/` folder. Keep `SanOpendreas.sh` next to the `sanopendreas/` folder.
Start SanOpendreas from the Ports menu. Check `sanopendreas/log.txt` for errors.

Alternatively, extract `sanopendreas.zip` into `ports/` and provide your
GTA San Andreas PC 1.0 installation under `sanopendreas/game/`.
The files `game/models/gta3.img` and `game/data/script/main.scm` must exist.
An optional matching `sanopendreas/pc-lowend.pak` speeds up asset loading.
Keep the SD tree private. The ZIP excludes game files, settings and saves.

## Controls

Use the D-pad and A/B in menus. Move and look with the left and right sticks.
A sprints, X jumps, Y enters or exits vehicles, B reloads and L1/R1 cycle
weapons. L2/R2 aim and fire on foot, then brake and accelerate while driving.
Start leaves a multiplayer session. Use PortMaster's exit shortcut to quit. Text entry requires a keyboard.
The Internet server list and online radio require curl on the device.

## Build

Run `make -j4 doctor TARGET=portmaster` and `make -j4 portmaster` on the build
host. The compiler, sysroot and linker options are the same as for the
Raspberry Pi target (`RPI_CC`, `RPI_CXX`, `RPI_SYSROOT`, `RPI_LDFLAGS`).
Alternatively, put a Debian-style ARM64 sysroot with SDL2, GL, zlib and
the GCC C++ development files in `build/portmaster/sysroot/`. The root
Makefile then defaults to Clang, llvm-ar and LLD. Choose a sysroot with a
glibc version supported by your device. A Debian 12 build requires glibc 2.34
or newer. Run `bash tools/tests/portmaster.sh` to check the archive and
simulate the launcher on the build host.

Use `ASSETS=0` for a binary-only package. The first build fetches a pinned
ARM64 GL4ES library from PortsMaster/PortMaster-New. The packaging script
checks its SHA-256 digest and includes the GL4ES license.
