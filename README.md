# SanOpendreas

SanOpendreas is a cross-platform port of GTA San Andreas. The PC, PS Vita
and Nintendo 3DS versions include an experimental SA:MP client.

## Getting started

1. Copy your own **GTA San Andreas PC 1.0** installation into `game/` so
   that `game/data/` and `game/models/` sit directly inside it.
2. Install the dependencies for your platform. See the [PC](platform/pc/README.md),
   [PS Vita](platform/vita/README.md) or [Nintendo 3DS](platform/3ds/README.md) guide.
   For Nintendo DS and DSi, install BlocksDS locally to build without Docker.
3. For online play, follow the [SA:MP setup](#samp-setup) before building.
4. Run the command for your platform from the repository root.

## Building

| Platform | Build command | Output directory |
| --- | --- | --- |
| Linux x86_64 | `make -j4 -f platform/pc/Makefile linux` | `build/linux/` |
| Linux x86 Low-End | `make -j4 -f platform/pc/Makefile linux-x86-lowend` | `build/linux-x86-lowend/` |
| Raspberry Pi AArch64 | `make -j4 -f platform/pc/Makefile linux-aarch64-rpi` | `build/linux-aarch64-rpi/` |
| OpenBSD (untested) | `gmake -j4 -f platform/pc/Makefile openbsd` | `build/openbsd/` |
| PS Vita | `make -j4 vita` | `build/vita/` |
| Nintendo 3DS | `make -j4 3ds` | `build/3ds/` |
| Nintendo DS and DSi | `make -j4` | `build/` |

To start the Linux x86_64 build, run `./build/linux/sanopendreas game`.

### Handheld game data

PS Vita and Nintendo 3DS both use the same intermediate world file.
Generate it once with `make -j4 vita-assets PC_SOURCE=game`, even if you
only build for 3DS.

- **PS Vita** — Run `sh platform/vita/stage.sh game build/vita/game`.
  Follow the [Vita installation guide](platform/vita/README.md#build-and-install)
  to install the VPK and copy the world file and game data.
- **Nintendo 3DS** — Run `make -j4 3ds-stage` and copy the contents of
  `build/3ds/sd/` to the root of your SD card.

## SA:MP setup

To join servers, install Python 3 and make the [open.mp RakNet source](https://github.com/openmultiplayer/RakNet)
available before building. The build looks for
`../open.mp/lib/RakNet/SAMPRakNet.cpp` by default. If your checkout is
elsewhere, append `OMP_RAKNET=/path/to/RakNet/SAMPRakNet.cpp` to the build
command. Without that file, the client can query servers but cannot join them.

The Windows SA:MP client is optional. If you have `SAMP.img`, place it at
`game/SAMP/SAMP.img` before staging to enable extra skins, handcuffs and
the fishing animation.

## Project status

SanOpendreas is under active development. Feature support varies by platform.
No original game assets are included. You must own a legitimate copy of
GTA San Andreas.
