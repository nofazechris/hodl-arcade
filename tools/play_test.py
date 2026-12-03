"""Run one game and check that it gives picture and sound and reacts to the controls.

The game runs three times for the same length of time: untouched, with coin and start, and
with coin, start and joystick. Screenshots and sound recordings are kept for a person to
look at.

Usage:  python tools/play_test.py PATH_TO_EMULATOR [--game robby] [--roms roms] [--out build/play-test]
"""

import argparse
import array
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import wave
import zlib
from pathlib import Path

SCRIPT = Path(__file__).resolve().parent / "play_test.lua"


def png_pixels(path):
    """The compressed image data of a PNG, unpacked. Enough to compare two screenshots."""
    data = Path(path).read_bytes()
    position, packed = 8, b""
    while position < len(data):
        length, kind = struct.unpack(">I4s", data[position:position + 8])
        if kind == b"IDAT":
            packed += data[position + 8:position + 8 + length]
        position += 12 + length
    return zlib.decompress(packed)


def is_blank(path):
    return len(set(png_pixels(path))) <= 1


def loudest_sample(path):
    with wave.open(str(path), "rb") as sound:
        if sound.getsampwidth() != 2:
            raise ValueError("expected 16-bit sound")
        samples = array.array("h", sound.readframes(sound.getnframes()))
    return max((abs(s) for s in samples), default=0)


def run(emulator, game, roms, out, mode):
    """Run once. Returns (screenshots in order, sound file, messages, exit code)."""
    folder = out / mode
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    sound = folder / "sound.wav"
    # A fresh working folder each time, so saved settings or high scores cannot differ.
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as work:
        result = subprocess.run(
            [emulator, game, "-rompath", str(roms), "-video", "none", "-sound", "none", "-nothrottle",
             "-skip_gameinfo", "-seconds_to_run", "40", "-wavwrite", str(sound), "-snapshot_directory", str(folder),
             "-autoboot_delay", "0", "-autoboot_script", str(SCRIPT)],
            cwd=work, capture_output=True, text=True, errors="replace", timeout=300,
            env={**os.environ, "HODL_PRESS": mode},
        )
    messages = (result.stdout + result.stderr).strip()
    return sorted(folder.rglob("*.png")), sound, messages, result.returncode


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("emulator")
    parser.add_argument("--game", default="robby")
    parser.add_argument("--roms", default="roms")
    parser.add_argument("--out", default="build/play-test")
    args = parser.parse_args(argv)
    emulator, roms, out = Path(args.emulator).resolve(), Path(args.roms).resolve(), Path(args.out).resolve()

    if not (roms / f"{args.game}.zip").exists() and not (roms / args.game).is_dir():
        print(f"No game files: put {args.game}.zip in {roms}")
        return 2

    verify = subprocess.run([str(emulator), "-rompath", str(roms), "-verifyroms", args.game],
                            capture_output=True, text=True, errors="replace", timeout=120)
    print("File check:", (verify.stdout + verify.stderr).strip() or f"exit {verify.returncode}")

    shots, sounds = {}, {}
    for mode in ("none", "start", "all"):
        shots[mode], sounds[mode], messages, code = run(str(emulator), args.game, roms, out, mode)
        if code or len(shots[mode]) != 3 or not sounds[mode].exists():
            print(f"The run failed (exit {code}, {len(shots[mode])} screenshots):\n{messages}")
            return 1
        if "HODL missing control" in messages:
            print(messages)
            return 1

    checks = {
        "picture is not blank": not all(is_blank(shot) for group in shots.values() for shot in group),
        "sound is not silent": max(loudest_sample(sound) for sound in sounds.values()) > 0,
        "same picture before any press": png_pixels(shots["none"][0]) == png_pixels(shots["all"][0]),
        "coin and start change the game": png_pixels(shots["none"][2]) != png_pixels(shots["start"][2]),
        "joystick changes the game": png_pixels(shots["start"][2]) != png_pixels(shots["all"][2]),
    }
    for name, passed in checks.items():
        print(f"{'pass' if passed else 'FAIL'}  {name}")
    print(f"Screenshots and sound are in {out}")
    return 0 if all(checks.values()) else 1


if __name__ == "__main__":
    sys.exit(main())
