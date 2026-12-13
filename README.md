# TStation

A cover-art launcher for PlayStation 2 games on the internal hard drive, in the style of USB Loader GX. Pick a game from a 3D carousel, a grid or a list, and TStation starts it with Open PS2 Loader (OPL). It also tells a MemCard PRO 2 (or SD2PSX) which game is starting, so the card switches to that game's own memory card.

Private, personal project.

## Download

Every push to `main` builds `TStation.zip` and puts it on the **Latest build** release.

## What you need

- A PS2 with the internal hard drive (APA format), games installed in HDLoader format (the way OPL, HDL Dump and OPL Manager install them).
- FreeMcBoot on the hard drive (or anything else that can start an ELF from it).
- Nothing else: TStation has Open PS2 Loader built in (built from source in CI). The first time it runs it writes that OPL to the OPL partition as `TSTATION_OPL.ELF`, which is what the PS2 starts. To use a different OPL build, set `opl=` in `tstation.cfg`.
- Art in OPL's `ART` folder on the OPL partition, for example from OPL Manager (png or jpg):
  - `<game ID>_COV`: front cover (everywhere)
  - `<game ID>_LAB`: spine (on the carousel's side-on cases)
  - `<game ID>_COV2`: back cover (Triangle on the start screen turns the case round)
  - `<game ID>_ICO`: disc art, spun on the start screen (a square icon is shown in the middle of a plain disc instead)

## Install

1. Copy the `TStation` folder from the zip to the hard drive, for example to `hdd0:/+OPL/TStation/` with uLaunchELF.
2. Add `TSTATION.ELF` to your FreeMcBoot menu (FMCB Configurator), for example `hdd0:+OPL:pfs:/TStation/TSTATION.ELF`.

TStation reads OPL's partition setting from `hdd0:__common/OPL/conf_hdd.cfg`, like OPL does.

## Controls

| Button | Browsing | Start screen |
|---|---|---|
| D-pad / left stick | Move | |
| Cross | Open the game | Start it |
| Circle | | Back |
| Triangle | Switch view (carousel, grid, list) | |
| Square | Random game | Game settings |
| L1 / R1 | Previous / next letter | |
| Select | Open OPL's own menu | |
| Start | Menu (settings, apps, credits, exit) | |

## USB and MemCard PRO 2 games

Switch them on in **Menu → Settings** (they take effect the next time TStation starts):

- **USB games**: ISOs in the USB drive's `DVD` and `CD` folders, as OPL lays them out. They start with OPL, and their settings, covers and VMCs use the drive's `CFG`, `ART` and `VMC` folders. Off by default, because looking for a USB drive adds a few seconds at start-up.
- **MemCard PRO 2 games**: ISOs in the card SD's `DVD` and `CD` folders (MMCE). OPL can't be told to start these directly, so TStation starts them with **Neutrino**: put Neutrino's folder on the card's SD as `/neutrino/` (with `neutrino.elf` and its modules), or set `neutrino=` in `tstation.cfg`. OPL's game settings don't apply to these games.

Network (SMB) games can't be started directly by either OPL or Neutrino, so TStation doesn't list them. Open OPL with Select to play them.

## Game settings and OPL options

TStation edits OPL's own settings files, so OPL uses them when it starts a game:

- **Game settings** (Square on a game's start screen): compatibility modes 1–6, DMA mode, alternative startup file, virtual memory cards, GSM video mode, cheats, PADEMU, parental lock. Saved to `CFG/<game ID>.cfg` on the OPL partition. GSM, cheats and PADEMU can use the shared defaults or this game's own values, like in OPL.
- **Loader**: start a hard drive or USB game with OPL (default) or Neutrino. Neutrino runs some games OPL can't; OPL's GSM, cheats, PADEMU and compatibility modes don't apply to it. Saved as `$TStationLoader` in the game's CFG file (OPL ignores it). Neutrino needs to be on the MemCard PRO 2's SD (`/neutrino/`) or a memory card.
- **Rename / delete** a game from the same screen.
- **Menu → Settings** (Start): default GSM / cheats / PADEMU for all games (`conf_game.cfg`), PS2 logo and hard drive spin-down (`conf_opl.cfg`), and TStation's 480p picture.
- **Menu → Apps**: OPL's app list (`conf_apps.cfg` and `APPS/<folder>/title.cfg`).

OPL's settings files are used from a memory card's `OPL` folder if it has `conf_opl.cfg` there (as OPL does), otherwise from the OPL partition.

## Settings (`tstation.cfg`)

- `opl=` where OPL is (see the comments in the file).
- `video=480p` for a progressive picture.
- `exit=` what **Menu → Exit to main menu** starts (default `rom0:OSDSYS`, which brings back FreeMcBoot).

## Credits

- Open PS2 Loader by Ifcaro, jimmikaelkael and the ps2homebrew contributors (Academic Free License 3.0), built into TStation.
- NHDDL by pcm720: the hard-drive game list and MemCard PRO 2 game ID calls are based on it (Academic Free License 3.0).
- MMCE / mmceman by the ps2-mmce team.
- PS2SDK and gsKit by the ps2dev team; FreeType, libpng, libjpeg-turbo, zlib.
- Liberation Sans font (SIL Open Font License 1.1).

## Building

With the ps2dev toolchain (`PS2SDK` and `GSKIT` set): `make`. GitHub Actions builds it in the `ghcr.io/ps2dev/ps2dev` container.
