# NES, SNES, Genesis and GameBoy tabs

This fork lists NES, SNES, Sega Genesis (Mega Drive) and Game Boy games in tabs of their own and starts them in an emulator. Game Boy
and Game Boy Color games share the GameBoy tab. The emulators
are separate programs from [PS2-Emulator-RiptOPL](https://github.com/ironsniper1/PS2-Emulator-RiptOPL); this repository only has RiptOPL.

Tested in PCSX2 only, not yet on a real PS2.

## Folders

```
<device>:/
  NES/nes.elf                    the NES emulator
  NES/Some Game.nes
  SNES/snes.elf                  the SNES emulator
  SNES/Other Game.sfc            or .smc
  GENESIS/genesis.elf            the Genesis emulator
  GENESIS/Third Game.md          or .gen, .smd, .bin
  GB/gb.elf                      the Game Boy emulator
  GB/Fourth Game.gb              or .gbc
  ART/Some Game_COV.png          optional covers
  ART/Other Game.sfc_COV.png
  ART/Third Game.md_COV.png
  ART/Fourth Game.gb_COV.png
```

- The games of every started drive are gathered into one list per console. A tab without games is hidden.
- Subfolders are not searched, and file names over 160 characters are left out.
- A game needs its emulator in the same folder on the same drive. If it is missing, RiptOPL says so.
- After adding or removing games while RiptOPL runs, press SELECT on that drive's own tab to look again.

## Covers

| Console | Name of the picture | Best shape |
| --- | --- | --- |
| NES | `<name>_COV.png` | Portrait, 256 x 360 |
| SNES | `<name>.sfc_COV.png`, with the game file's own ending | Square, 256 x 256, with clear space around a wide box |
| Genesis | `<name>.md_COV.png`, with the game file's own ending | Portrait, 256 x 360 |
| GameBoy | `<name>.gb_COV.png`, with the game file's own ending | Square, 256 x 256 |

The limit is 1024 pixels a side and 3 MB. The [release zip](https://github.com/ironsniper1/PS2-Emulator-RiptOPL/releases/latest) has a Windows script that downloads them.

## Limits

- Games on these tabs cannot be made favorites and do not count as recently played.
- They have no per-game settings: GSM, cheats, VMC and the cores are for PS2 games.
- There is no **Check for Updates** in a build made as below. A build made with `tools/build_edition.py` has it, but it installs the original
  RiptOPL, without the tabs.

## Building

Needs Linux, or WSL on Windows. The SDK is [ps2build](https://github.com/ps2build), which the first script downloads.

```sh
export PS2BUILD_HOME=$HOME/ps2build       # a folder that does not exist yet
sh tools/ps2build_sdk.sh "$PS2BUILD_HOME"
export PATH="$PS2BUILD_HOME:$PATH" PS2BUILD_TOOLCHAIN=gcc
pip install -r requirements.txt
python3 tools/assets.py all               # downloads the translations and lwNBD
python3 tools/build.py                    # writes build/bin/riptopl-packed.elf
```

The emulators are built from [their own repository](https://github.com/ironsniper1/PS2-Emulator-RiptOPL#building-from-source).

## How it works

`src/sources/romsupport.cpp` and `include/romsupport.h` hold the four pages. They read the folders through the drives RiptOPL has already
started, and take covers from the drive a game is on. A game is started as:

```
<device>:/<folder>/<emulator>.elf <game> -k -r=<RiptOPL>
```

`-k` tells the emulator that RiptOPL's drivers are still running, and `-r` which program to go back to.

Files changed from the original RiptOPL:

| Files | Why |
| --- | --- |
| `include/iosupport.h`, `include/gamesource.h` | The new pages, and which drive a row's cover is on |
| `src/app/opl.cpp` | Starting, refreshing and hiding the pages |
| `src/ui/menuitems.cpp`, `src/ui/menusys.cpp`, `src/ui/cfgtitle.cpp` | What can be done with a game on these pages |
| `src/gfx/themeelems.cpp`, `src/gfx/texcache.cpp`, `src/gfx/grid.cpp` | Cover shapes and where covers are read from |
| `lng/tmpl/_base.yml`, `ps2.yaml` | Texts and the build list |
| `.github/scripts/test_*.py` (8 files) | The host tests know the new pages |

To take in a newer version of the original, merge its `rebuild/main` branch.
