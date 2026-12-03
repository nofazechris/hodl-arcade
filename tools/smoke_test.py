"""Start every machine on blank stand-in files, to check the program runs each one.

The files hold only zero bytes: no game data. A pass means the emulated hardware starts,
runs for a few emulated seconds and exits cleanly. It does NOT show that a game plays.
Only a test with the real ROM files can show that.

Usage:  python tools/smoke_test.py PATH_TO_EMULATOR
"""

import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

import build_command

SECONDS = "5"


def rom_files(listxml, name):
    """(folder, file name, size) for the machine and every device it uses."""
    machines = {m.get("name"): m for m in ET.fromstring(listxml).iter("machine")}
    folders = {name}
    folders.update(ref.get("name") for ref in machines[name].iter("device_ref"))
    for folder in sorted(folders):
        machine = machines.get(folder)
        for rom in [] if machine is None else machine.iter("rom"):
            if rom.get("status") != "nodump" and rom.get("size"):
                yield folder, rom.get("name"), int(rom.get("size"))


def run(emulator, args, cwd, timeout):
    return subprocess.run([emulator, *args], cwd=cwd, capture_output=True, text=True,
                          errors="replace", timeout=timeout)


def smoke(emulator, name):
    """Return None on success, otherwise a short description of what went wrong."""
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        xml = run(emulator, ["-listxml", name], tmp, 120)
        if xml.returncode:
            return f"cannot list: exit {xml.returncode}"
        roms = Path(tmp) / "roms"
        for folder, filename, size in rom_files(xml.stdout, name):
            (roms / folder).mkdir(parents=True, exist_ok=True)
            (roms / folder / filename).write_bytes(bytes(size))
        try:
            result = run(emulator, [name, "-rompath", str(roms), "-video", "none", "-sound", "none",
                                    "-skip_gameinfo", "-nothrottle", "-seconds_to_run", SECONDS], tmp, 120)
        except subprocess.TimeoutExpired:
            return "did not finish within 120 s"
        if result.returncode:
            lines = [line for line in result.stderr.splitlines() if line.strip()]
            return f"exit {result.returncode}: {lines[-1] if lines else 'no message'}"
    return None


def main(argv):
    if len(argv) != 1:
        print(__doc__)
        return 2
    emulator = str(Path(argv[0]).resolve())
    games = build_command.load_games()
    failures = 0
    for game in games:
        problem = smoke(emulator, game["set"])
        failures += problem is not None
        print(f"{game['set']:9} {'ran' if problem is None else 'FAILED: ' + problem}", flush=True)
    print(f"{len(games) - failures} of {len(games)} machines started and ran on blank files")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
