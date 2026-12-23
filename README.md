# SanOpendreas

SanOpendreas is a cross-platform port of GTA San Andreas.

**Multiplayer supports open.mp servers only.** Classic SA:MP servers are
unsupported, even if they appear online in the browser. Choose **open.mp**
in the main menu on PC, Android, PS Vita, Nintendo Switch or Nintendo 3DS.

## Getting started

1. Copy your **GTA San Andreas PC 1.0** installation into `game/`. You
   should see `game/data/` and `game/models/`.
2. Install Python 3.8+, GNU Make and the tools for your platform.
   Run `make doctor` to check your setup.
3. Run one command below from the repository root. The build prepares
   the required game data and fetches the [open.mp tables](#openmp-setup) when needed.

## Building

| Platform | Command | Output |
| --- | --- | --- |
| [Linux x86_64](platform/pc/README.md) | `make -j4 linux` | `build/linux/sanopendreas` |
| Linux x86 Low-End | `make -j4 linux-lowend` | `build/linux-x86-lowend/` |
| [PortMaster ARM64](platform/portmaster/README.md) | `make -j4 portmaster` | Copy `build/portmaster/sd/ports/` contents to the device's `ports/` folder |
| Raspberry Pi AArch64 | `make -j4 rpi` | `build/linux-aarch64-rpi/` |
| OpenBSD (untested) | `gmake -j4 openbsd` | `build/openbsd/` |
| [PS Vita](platform/vita/README.md#build-and-install) | `make -j4 vita` | VPK, world.vw and game/ in `build/vita/` |
| [Nintendo 3DS](platform/3ds/README.md) | `make -j4 3ds` | Copy the contents of `build/3ds/sd/` to the SD root |
| [Android ARM64](#android-arm64-experimental) | `make -j4 android` | `build/android/SanOpendreas.apk` |
| [PSP free roam](platform/psp/README.md) | `make -j4 psp` | Copy `build/psp/PSP/` to the Memory Stick root or use `make -j4 psp-run` |
| [Nintendo Switch](#nintendo-switch-experimental) | `make -j4 switch` | `build/switch/sanopendreas.nro` |
| Nintendo DS | `make -j4 nds` | `build/fat-sanopendreas.nds` |
| Nintendo DSi | `make -j4 dsi` | `build/fat-sanopendreas.dsi` |

On Linux, `make -j4 run-linux` builds and starts the game. To use an
existing installation, append `SOURCE="/path/to/GTA San Andreas"`.
The PC builds still need the original game directory at runtime.
Low-End, Raspberry Pi and PortMaster builds share `build/pc-lowend.pak`.
PortMaster also produces a local install ZIP without game data. See the
[handheld instructions](platform/portmaster/README.md) for requirements.

Vita and 3DS share an intermediate world pack. You can build both with
`make -j4 vita 3ds`. The 3DS build does not require VitaSDK.
The `nds` and `dsi` shortcuts use a local BlocksDS installation.

## Android ARM64 (experimental)

On Linux, install Android SDK platform 36, Build Tools 36.0.0, platform-tools,
NDK 28.2.13676358 and CMake 3.22.1. The build defaults to `~/Android/Sdk`
and `/opt/android-studio/jbr`. Override `ANDROID_HOME` and `JAVA_HOME` as needed.

Run `make -j4 android-install` with one authorized ADB device. Open the app
and choose your PC 1.0 folder, or run `make -j4 android-data SOURCE=game`
after the first launch and reopen the app. The debug APK contains no game
data. Uninstalling the app deletes its local copy.

Tap a menu row to select it. Move with the left pad and drag elsewhere to
look around. Drag on AIM or FIRE to adjust aim while holding the button.
In a car, steer with the pad, pull down to brake or reverse, and use H-BRAKE
for the handbrake. Hold AIM+FIRE and drag to shoot from the car with one
thumb. AIM alone lets you look down the sights without firing. In multiplayer, tap CHAT for the Android keyboard.

## Nintendo Switch (experimental)

Install devkitPro's `switch-dev` group plus `switch-sdl2`, `switch-mesa`
and `switch-zlib`. Run `make -j4 doctor TARGET=switch` and `make -j4 switch`.
Use `ASSETS=0` to skip the local game data check when cross-compiling.

Copy `sanopendreas.nro` to `/switch/sanopendreas/` on the SD card.
Place your original PC 1.0 game directory beside it as `game/`, with
`game/data/` and `game/models/` directly inside. Launch from the Homebrew
Menu in full application mode. The NRO contains no game data.

In multiplayer, press Minus for chat, Up + Minus for the player list,
Down + Minus for the map and Plus to leave. The port uses the system
keyboard for text entry. Hardware testing is still pending.

## Install on Linux or OpenBSD

For a user installation, run these commands from the project root.
Use `gmake` on OpenBSD.

```sh
make -j4 install PREFIX="$HOME/.local"
export SANOPENDREAS_GAME="$PWD/game"
"$HOME/.local/bin/sanopendreas"
```

Save the export with an absolute game path in your shell profile to launch
from any directory. You can also pass the game directory as the first argument.

The default installation path is `/usr/local/bin/sanopendreas`. Only the
executable is installed. To remove it, run `make uninstall` with the same
`PREFIX`. See [Unix installation](platform/pc/README.md#unix-installation)
for packaging and cross builds.

## Useful commands

- `make help` lists the shortcuts. Plain `make` retains the legacy DS/DSi build.
- `make doctor TARGET=vita` checks one target. Replace `vita` with your choice.
- `make -j4 vita ASSETS=0` builds just the executable package. DS and DSi
  still need existing NitroFS data when skipping conversion.
- `make clean` removes binaries and object files while keeping converted data.
- `make distclean` also removes generated game data, staged copies and
  downloaded build tables. Keep your original files outside `build/` and `nitrofs/`.

<a id="samp-setup"></a>

## open.mp setup

Use an **open.mp server**. The 0.3.7 and 0.3.DL settings select the protocol
used to connect to open.mp. Neither setting enables classic SA:MP servers.
See the [server compatibility tests](tools/multiplayer/README.md#server-compatibility-check).

The first build downloads about 81 KiB from the open.mp RakNet and SDK
repositories on GitHub. It verifies SHA-256 checksums and caches the three
files in `build/mp/open.mp/` for subsequent offline builds.

- A local checkout at `../open.mp/` takes priority. To use another checkout,
  append `OMP_RAKNET=/path/to/RakNet/SAMPRakNet.cpp` to the build command.
- Append `OMP_DOWNLOAD=0` to disable downloads and use only local or cached files.
- If the sources are unavailable, the build warns that you can query servers
  but cannot join them. Run the same build again when online.

You do not need the Windows SA:MP client to play on open.mp. If you have `SAMP.img`, place it at
`game/SAMP/SAMP.img` before staging to enable extra skins, handcuffs and
the fishing animation.

An online listing only confirms that the query service responded.
Direct Connect displays the server version
when available. Nicknames can include clan tags such as `[Team]Player`.

In **Direct Connect**, enter an IPv4 address or a DNS name such as
`play.example.org:7777`. Favorites and history keep the name. The client
connects over IPv4. **Text Encoding** sets the chat and dialog encoding
for all servers. Choose CP1252 (Western, default), CP1250 (Central European)
or CP1251 (Cyrillic) to match the server.

### Server keys

On Unix, press **Y** for yes, **N** for no, **Backspace** for back and
**Left Ctrl** for action. **Z / X** send look left / right and **B** or
the middle mouse button sends look behind or submission. Keypad **4 / 8 / 2 / 6**
sends left / up / down / right analog keys. Server scripts decide what they do.

On an SDL controller, D-pad right / left sends yes / no. Use up / down for
action / back. In vehicles, hold the right stick button while pressing
up / down to keep those shortcuts separate from pitch controls. Press the
right stick button alone to send look behind.

The 3DS lower touchscreen and Vita front touchscreen use twelve equal zones
during online play. The 3DS shows labels. On Vita the zones are invisible.

| Row | Left | Centre left | Centre right | Right |
|---|---|---|---|---|
| Top | Yes | No | Back | Action |
| Middle | Look left | Look behind | Look right | Crouch key |
| Bottom | Analog left | Analog up | Analog down | Analog right |

### open.mp packet encryption

In the open.mp server editor, set **OMP ENCRYPTION** to **REQUIRED** before
joining a server with [open.mp packet encryption](https://open.mp/docs/changelog)
enabled (`network.use_omp_encryption` in the server configuration). This
preference applies to all servers and is saved with the browser settings.
It defaults to **OFF**. Required mode stops the join if negotiation fails.
Switch it off manually for open.mp servers without packet encryption.

The connection screen confirms when encrypted **server-to-client** packets
are active. Outbound game packets, including passwords, keep their usual
framing. This setting does not authenticate the server or secure credentials.
The client still identifies itself as SanOpendreas.

### Server radio and downloads

Server radio uses a separate permission prompt. Check the address before
accepting. A change of host, port or protocol asks again, including
redirects from HTTPS to unencrypted HTTP. Unix playback requires `curl`.
MP3, Ogg Vorbis and PCM WAV work by default. For AAC radio, add
`MP_AAC=1` to each build command. This downloads and links the optional
GPLv2+ FAAD2 decoder. See the [audio format and playlist limits](tools/multiplayer/README.md#server-radio).

For an open.mp server with 0.3.DL artwork enabled, select the server first. Press
**0.3.DL Downloads** to cycle through the following options before
choosing **Join Game**. Changing the endpoint resets the selection.

- **OFF** uses the standard protocol.
- **ON / SAME HOST** allows HTTP and HTTPS downloads from the game server IP on the
  game port or port 7777.
- **PUBLIC HTTP(S)** also allows external public IPv4 addresses and DNS
  names over HTTPS (443, 8443, 7777) and HTTP (80, 8080, 7777). External hosts receive your IP address.

The first build fetches [Mbed TLS](https://github.com/Mbed-TLS/mbedtls/releases/tag/mbedtls-3.6.8).
Handheld builds also embed the [Mozilla CA bundle](https://curl.se/docs/caextract.html)
dated 2026-12-03. The build verifies both downloads by SHA-256. For
offline builds, put `mbedtls-3.6.8.tar.bz2` and, for handhelds,
`cacert-2026-12-03.pem` in `build/tls/` and set `TLS_DOWNLOAD=0`.
Unix clients use the system CA bundle or `SSL_CERT_FILE`.

The client follows up to five redirects per file under the selected
policy. HTTPS requires a trusted certificate matching the URL host and
cannot redirect to HTTP. Set the device clock correctly. IPv6 is
unsupported. HTTP is unencrypted. Only enable
downloads for servers you trust. The limits
are 32 MiB per file and 128 MiB of downloads per session. Linux stores
the cache in `~/.sanopendreas-dl`. Vita, Switch and 3DS use the `dl` folder in
the application data directory. Oversized or unreadable models use the
base game model where available.

## Project status

SanOpendreas is under active development. Feature support varies by platform.
No original game assets are included. You must own a legitimate copy of
GTA San Andreas.
