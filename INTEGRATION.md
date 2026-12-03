# Connecting the emulator to the arcade cabinets

For the game team. The emulator is one Windows DLL with a small C interface. The game loads it,
draws the picture on a cabinet screen, plays the sound and sends the controls.

**It contains no games.** Each commercial game needs permission from its rights holder before its
ROM files are used or shipped. Connecting the emulator yourselves does not change that.

## What is and is not proven (3 December 2026)

Tested with a small program built with Microsoft's compiler (`tests/host_test.cpp`):

- All 20 machines start, run and stop one after another in one program, on blank stand-in files.
- One free game (Robby Roto, private test build only) plays with picture, sound, coin, start and
  joystick, at about 60 frames a second, twice in the same program.
- Pause, missing or wrong files, a failed start, stopping during start-up or while paused, and
  unloading and reloading the DLL.

Not tested:

- **None of the 20 games with real ROM files.** "Starts on blank files" is not "plays".
- Inside Unreal Engine. Nothing here has been run in the editor or a packaged game.
- The trackball (Centipede, Missile Command), two players, long sessions, processor load.
- Any platform other than 64-bit Windows.

## Files

| File | What it is |
| --- | --- |
| `hodl_arcade.dll` | The emulator with the 20 games' hardware (about 61 MB) |
| `include/hodl_arcade.h` | The whole interface, with comments |
| `tests/host_test.cpp` | A working example: loads the DLL at run time and uses every function |

The DLL needs only libraries that come with Windows. No import library is provided: load it at
run time (in Unreal, `FPlatformProcess::GetDllHandle` and `GetDllExport`), as the example does
with `LoadLibrary` and `GetProcAddress`. Add the DLL to your module's `RuntimeDependencies` so it
is packaged.

## Order of calls

1. Load the DLL. Check `hodl_api_version() == HODL_API_VERSION`.
2. For each game from `hodl_get_game`, call `hodl_check_files`. **Show a game only if it returns
   `HODL_OK`.** Do this while no game is running; during a game it returns `HODL_ERR_BUSY`.
3. Player uses a cabinet: `hodl_start` with the short name, the ROM folder and a writable save
   folder (for example under `FPaths::ProjectSavedDir()`). It checks the files, then returns.
4. Watch `hodl_get_state`. On `HODL_FAILED`, log `hodl_get_error`, then call `hodl_stop`.
5. Every game tick: send controls, take the picture, take the sound.
6. Player leaves: `hodl_stop`. Also call it in `EndPlay` and before the module shuts down.

All strings are UTF-8. Use full paths. Take the folders from configuration, not from code.

**One game at a time per program.** With several cabinets, only one can be live; the others need a
still picture or a recording.

## Picture

- `hodl_copy_frame` gives 32-bit B,G,R,A pixels (`PF_B8G8R8A8`), top row first, already rotated.
  The frame number tells you whether it is new. Call it with no buffer first to get the size.
- The size differs per game (Frogger and Galaxian are 224x768). Recreate the texture when it
  changes.
- The pixels are not square. Stretch the picture over a screen shaped **4:3 if width > height,
  otherwise 3:4**. Nearest-neighbour filtering keeps it sharp.

## Sound

- 48 000 Hz, stereo, 16-bit. Call `hodl_read_audio` every tick and queue the result (for example
  into a `USoundWaveProcedural`).
- The DLL keeps at most one second. If you fall behind, the oldest sound is dropped.

## Controls

- `hodl_set_buttons(player, bits)` takes everything currently held. Send it every tick, including
  when nothing is held. Player 0 is the first player. `HODL_START2` and `HODL_COIN2` are cabinet
  buttons and go to player 0.
- Hold a coin or start press for at least a few frames.
- `hodl_move_trackball(player, dx, dy)` takes movement since the last call.
- `hodl_control_count` and `hodl_get_control` list what the running game uses, with a label for
  each. The list fills once the state is `HODL_RUNNING`.
- Block the character's own movement while someone is playing, and give them a way to leave.

Besides coin and start:

| Game | Short name | Player controls |
| --- | --- | --- |
| Donkey Kong | `dkong` | 4 directions, button 1 |
| Pac-Man | `pacman` | 4 directions |
| Galaga | `galaga` | left, right, button 1 |
| Space Invaders | `invaders` | left, right, button 1 |
| Frogger | `frogger` | 4 directions |
| Dig Dug | `digdug` | 4 directions, button 1 |
| Galaxian | `galaxian` | left, right, button 1 |
| Q*bert | `qbert` | diagonal stick: UP = up-right, RIGHT = down-right, DOWN = down-left, LEFT = up-left |
| BurgerTime | `btime` | 4 directions, button 1 |
| Joust | `joust` | left, right, button 1 |
| Defender | `defender` | up, down; buttons: 1 fire, 2 thrust, 3 smart bomb, 4 hyperspace, 5 reverse |
| Centipede | `centiped` | trackball, button 1 |
| Asteroids | `asteroid` | buttons: 1 rotate left, 2 rotate right, 3 fire, 4 thrust, 5 hyperspace |
| Missile Command | `missile` | trackball, buttons 1, 2, 3 |
| Rally-X | `rallyx` | 4 directions, button 1 |
| Mappy | `mappy` | left, right, button 1 |
| Bomb Jack | `bombjack` | 4 directions, button 1 |
| 1942 | `1942` | 4 directions, buttons 1, 2 |
| Track & Field | `trackfld` | buttons 1, 2, 3 |
| Tetris (Atari) | `atetris` | left, right, down, button 1 (no start button) |

## ROM files

One zip per name in the ROM folder, matching the sets of **MAME 0.289**. Other versions of the
same game may be rejected as wrong files.

- Most games: `<short name>.zip`.
- Galaga also needs `namco51.zip` and `namco54.zip`.
- Dig Dug also needs `namco51.zip` and `namco53.zip`.
- Q*bert also needs `votrsc01a.zip`. One of its sounds is a separate sample file, looked for in
  `<ROM folder>/samples/qbert.zip`.
- Pac-Man shares files with `puckman`: either have both zips or one `pacman.zip` holding all of
  them.

The extra files need permission like the games do.

## Limits and cautions

- The emulator runs inside your program, on its own thread. A crash in it takes the game down.
- Not included: save states, difficulty or lives settings, service buttons, volume control (set
  volume where you play the sound). High scores and settings are kept in the save folder.
- Some machines show a setup or "factory settings" screen the first time they run with an empty
  save folder. This has not been checked here with real files; test each game from a clean folder.
- `HODL_UNTHROTTLED` and `HODL_SKIP_FILE_CHECK` are for testing only.

## Before anything ships

- Include `THIRD_PARTY_NOTICES.txt` (credits and license texts) with the game, and keep it with
  the DLL whenever you pass it on.
- "MAME" is a registered trademark. Do not use the name or logo for the arcade without
  permission.
- Never ship `hodl_arcade_test.dll` or the Robby Roto files: that game is free for non-commercial
  use only.
