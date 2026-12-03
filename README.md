# HODL Arcade

Games for the arcade cabinets in HODL. The game team connects them to the cabinets.

1. **An emulator library** for 20 classic arcade machines. **It comes with no games.** ROM files
   are supplied separately, and each commercial game needs permission from its rights holder.
   That is true whoever connects the emulator to the game.
2. **Vault Run** (working name), our own maze game, which needs no ROM files
   (`games/vaultrun/`).

Which games to license, and why we do not copy them: [GAMES-AND-LICENSES.md](GAMES-AND-LICENSES.md).

## Vault Run

```
python games/vaultrun/build.py
```

Needs Python and Visual Studio C++. It makes `build/vaultrun/VaultRun.exe`, runs the rule
checks and packs a zip in `dist/`. Enter starts, arrows move, Esc quits.

The game is `vaultrun.h` and `vaultrun.cpp`, plain C++ with no dependencies: `tick()` 60 times a
second with the same control bits as the emulator, then show a 224x288 picture on a 3:4 screen
and play 48 kHz stereo sound. It has not been tried inside Unreal.

# The emulator library

## Status (3 December 2026)

| Part | State |
| --- | --- |
| Windows program for the 20 games (MAME 0.289, `mame/hodl.exe`) | Built |
| License check over the 3,188 files the compiler read | Passes, with the exceptions in `config/reviewed.json` |
| MAME's self-check (`hodl.exe -validate`) | Passes |
| All 20 machines start and run on blank stand-in files | Passes |
| Robby Roto in the test program: picture, sound, coin, start, joystick | Passes (automated, screenshots looked at) |
| Any of the 20 games played with real ROM files | **Not tested** (no ROM files) |
| Library the game calls (`build/lib/hodl_arcade.dll`: picture, sound, controls) | Built |
| Library: 20 machines in one program on blank files; error cases; unload | Passes |
| Library: Robby Roto picture, sound, coin, start, joystick, pause | Passes (test library) |
| Library inside Unreal Engine | **Not tested** |
| Notices file (`THIRD_PARTY_NOTICES.txt`, from `python tools/notices.py`) | Written; not legal advice |
| Android build | Not started |

The game team connects the library to the cabinets: see [INTEGRATION.md](INTEGRATION.md).
`hodl.exe` is the same emulator as a standalone program.

## Build

Needs the MAME 0.289 source unpacked in `./mame` and MSYS2 with `git`, `make`,
`mingw-w64-ucrt-x86_64-gcc` and `mingw-w64-ucrt-x86_64-python`. From an **MSYS2 UCRT64** shell:

```
bash tools/build.sh NOWERROR=1
```

`NOWERROR=1` stops newer compiler warnings from ending the build. On an 8 GB PC the first build
took many hours (including time the PC was asleep); later builds only redo what changed.

The build script changes MAME's source in two ways first:

- `tools/remove_dkong3.py` takes out Donkey Kong 3. It shares a file with Donkey Kong and brought
  GPL sound code into the program.
- `tools/remove_orphan_clones.py` takes out 43 knock-off entries whose original game is not in
  this build. With them in, MAME's self-check failed and Donkey Kong would not start.

## Build the library

After the build above, in the same shell:

```
python tools/build_library.py          # build/lib/hodl_arcade.dll
python tools/build_library.py --test   # build/lib/hodl_arcade_test.dll, needs the --test build
```

Then, from PowerShell or a command prompt with Python and Visual Studio C++ installed:

```
python tests/host_test.py cycle --dll build/lib/hodl_arcade.dll
python tests/host_test.py play
```

`cycle` uses blank stand-in files. `play` uses the free test game (below). The messages
`'vswhere.exe' is not recognized` and the `fopen` warning while compiling are harmless.

To check the library's licenses, run the command under Checks twice with
`--symbols build/lib/hodl_arcade.symbols.txt`: once as written, and once with
`library include --deps build/lib` in place of `--deps mame/build`.

## Checks

Run from this folder after a build (`nm` comes with the MSYS2 compiler packages):

```
nm -C mame/hodl.exe > build/symbols.txt
python tools/license_check.py --deps mame/build --base mame/build/projects/windows/mamehodl/gmake-mingw64-gcc --reviewed config/reviewed.json --root mame --symbols build/symbols.txt
mame/hodl.exe -validate
python tools/smoke_test.py mame/hodl.exe
python -m unittest discover -s tests -v
```

The smoke test uses files of zero bytes. It shows each machine starts, not that a game plays.

## Playing the free test game

Robby Roto was made available for free, **non-commercial** use
(<https://www.mamedev.org/roms/robby/>). It is for private testing only: never commit it, send it
on or ship it. Put `robby.zip` in `roms/` (ignored by git), then build and test the separate
program:

```
bash tools/build.sh --test NOWERROR=1        # in an MSYS2 UCRT64 shell
python tools/play_test.py mame/hodltest.exe
```

To play it in a window: `mame/hodltest.exe robby -rompath roms -window`.
Keys: 5 coin, 1 start, arrows move, left Ctrl button, Esc quit.

## Licenses

This screening was done by reading file headers and license files. It is not legal advice.

- Seven GPL or LGPL files are still read by the compiler. The check confirms their code is left
  out of the program. Two more are allowed because another license is offered (MIT) or only the
  license text is shown. See `exceptions` in `config/reviewed.json`.
- The license check reads everything compiled in `mame/build`, including the test program's files.
- Not covered: the compiler's own runtime libraries that are joined into the program.
- Shipping needs the copyright and license notices of MAME and its libraries included with the
  game (for example, libjpeg requires a credit). `THIRD_PARTY_NOTICES.txt` holds them; run
  `python tools/notices.py` again after any change to what is built.
- `python tools/package.py` collects what the game team gets into `dist/`.
- "MAME" is a registered trademark. Do not use the name or logo for the arcade without permission.
  The program still shows it on its own screens.

## Next

1. Try the library inside Unreal Engine, and each game with licensed ROM files.
