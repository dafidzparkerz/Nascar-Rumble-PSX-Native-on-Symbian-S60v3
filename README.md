# NASCAR Rumble - native Symbian S60v3 port

**NASCAR Rumble** (PlayStation, USA, SLUS-01068) running natively on Symbian S60v3 phones (Nokia E72, E63) and, as a separate build, on the Nokia E6.
It is not an emulator: the game's program is translated to C on your computer (static recompilation) and compiled for the phone's ARM processor. Graphics, sound, films, disc and memory card are handled by an engine written for the phone.

**No game data is included**, and neither is the translated program or a ready .sisx. You need your own disc. Packages you build contain code made from the game: for personal use only, do not distribute them.

## State (v1.0)
- Races, championship start, replays, films, memory card saves and save states work in the tests on the PC; 2 Players needs a second pad and is not possible.
- Nokia E72 at its normal clock, 3D at 320x240: 22-27 fps measured with v0.3. v1.0 is lighter, but not measured on the phone yet. 3D Reso AUTO lowers the size of the 3D picture when the phone cannot keep up.
- The E6 build and the E63 are untested.

## Features
- 3D Reso 320, 256, 192 or AUTO; text and gauges stay sharp
- Disc image packed to less than half its size (`.cdz`), or the plain `.bin`
- Save states, key settings, vibration, optional dithering, FPS display

## Building (Linux)
Needed: Android NDK 28 in `~/Android/Sdk/ndk` (its clang), a Symbian S60 3.x SDK with a GCCE toolchain, Python 3 with Pillow, a signing key, and the library files of a PsyQ SDK (`PSYQ_LIBS`) and/or the signatures of ghidra_psx_ldr (`PSYQ_SIGS`), by which the library functions in the game are recognised (see `tools/psyqid.py`).

1. `python3 tools/prepare.py rumble "/path/to/NASCAR Rumble.cue"` takes what is needed out of your disc
2. `tools/mk.sh rumble` translates the program and builds the PC test program
3. `tools/run.sh fs`, then `python3 tools/art.py`: icon and launcher pictures from your disc
4. Put `SYMBIAN_ENV=<script that sets EPOCROOT and PATH>` and `SIGNKEY=<key without extension>` in `local.env`
5. `./build_symbian.sh` (E72, E63) or `./build_symbian.sh e6`: the .sisx in `dist/`
6. `python3 tools/cdz/pack.py "NASCAR Rumble.bin" Rumble.cdz`: the packed disc, for `Data\rumble` on the memory card

Keys and installation (Indonesian): [PETUNJUK.md](PETUNJUK.md)

## Layout
- `engine/` renderer, sound, films, disc, save states; `engine/pc` test programs for the PC
- `games/rumble/` what is special about this game, and test scripts
- `symbian/` launcher and phone program
- `tools/` recompiler, disc tools, measuring tools

## License
Port code: GPL-3.0 (see [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)). NASCAR Rumble and all its content belong to their owners. This project is not affiliated with them.
