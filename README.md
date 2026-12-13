# TStation

A cover-art launcher for PlayStation 2 games on the internal hard drive, in the style of USB Loader GX. Pick a game from a 3D carousel, a grid or a list, and TStation starts it with Open PS2 Loader (OPL). It also tells a MemCard PRO 2 (or SD2PSX) which game is starting, so the card switches to that game's own memory card.

Private, personal project.

## Download

Every push to `main` builds `TStation.zip` and puts it on the **Latest build** release.

## What you need

- A PS2 with the internal hard drive (APA format), games installed in HDLoader format (the way OPL, HDL Dump and OPL Manager install them).
- FreeMcBoot on the hard drive (or anything else that can start an ELF from it).
- OPL. Any recent build that can start hard-drive games works, because TStation sends the MemCard PRO 2 game ID itself.
- Covers in OPL's `ART` folder on the OPL partition (`ART/<game ID>_COV.png` or `.jpg`), for example from OPL Manager. `<game ID>_ICO` is shown in the middle of the spinning disc if you have it.

## Install

1. Copy the `TStation` folder from the zip to the hard drive, for example to `hdd0:/+OPL/TStation/` with uLaunchELF.
2. Copy your OPL ELF into the same folder and name it `OPNPS2LD.ELF` (or set `opl=` in `tstation.cfg`).
3. Add `TSTATION.ELF` to your FreeMcBoot menu (FMCB Configurator), for example `hdd0:+OPL:pfs:/TStation/TSTATION.ELF`.

TStation reads OPL's partition setting from `hdd0:__common/OPL/conf_hdd.cfg`, like OPL does.

## Controls

| Button | Browsing | Start screen |
|---|---|---|
| D-pad / left stick | Move | |
| Cross | Open the game | Start it |
| Circle | | Back |
| Triangle | Switch view (carousel, grid, list) | |
| Square | Random game | |
| L1 / R1 | Previous / next letter | |
| Select | Open OPL's own menu | |
| Start | Credits | |

## Settings (`tstation.cfg`)

- `opl=` where OPL is (see the comments in the file).
- `video=480p` for a progressive picture.

## Credits

- Open PS2 Loader by Ifcaro, jimmikaelkael and the ps2homebrew contributors.
- NHDDL by pcm720: the hard-drive game list and MemCard PRO 2 game ID calls are based on it (Academic Free License 3.0).
- MMCE / mmceman by the ps2-mmce team.
- PS2SDK and gsKit by the ps2dev team; FreeType, libpng, libjpeg-turbo, zlib.
- Liberation Sans font (SIL Open Font License 1.1).

## Building

With the ps2dev toolchain (`PS2SDK` and `GSKIT` set): `make`. GitHub Actions builds it in the `ghcr.io/ps2dev/ps2dev` container.
