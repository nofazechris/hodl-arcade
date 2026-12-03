"""Build and test the converted ABA Games titles with Microsoft's compiler.

    python games/aba/build.py

Makes build/aba/ThreeGames.exe (needs nothing installed to run), runs the checks, leaves
pictures beside them and packs a zip to share in dist/, with the license notice.
"""

import datetime
import subprocess
import sys
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE.parent / "vaultrun"))

import build as vaultrun  # its picture converter

HOW_TO_PLAY = """THREE ARCADE GAMES - early test version

Double-click ThreeGames.exe. Windows may warn that the publisher is unknown, because the
program is not signed: choose "More info", then "Run anyway", if you trust who sent it.

1, 2, 3          choose a game
Space (or Enter) the button
Arrows or mouse  steer (Balloon)
Esc              back, and Esc again to quit

Accel B   tap to fire at everything on screen, hold to speed up.
Ant Lion  hold to walk one way, let go to drift back; ride the sticks away from the middle.
Balloon   push the wind around so balloons catch every falling $.

Converted from games by ABA Games under the MIT License: see LICENSE-ABA-GAMES.txt.
"""


def main():
    out = ROOT / "build" / "aba"
    out.mkdir(parents=True, exist_ok=True)
    studio = subprocess.run([vaultrun.VSWHERE, "-latest", "-property", "installationPath"], capture_output=True,
                            text=True, check=True).stdout.strip()
    flags = f'/nologo /EHsc /std:c++17 /W4 /O2 /MT /D_CRT_SECURE_NO_WARNINGS /I"{ROOT / "include"}" /Fo"{out}\\\\"'
    games = f'"{HERE / "crisp.cpp"}" "{HERE / "games.cpp"}"'
    batch = out / "compile.bat"
    batch.write_text(
        f'@call "{studio}\\VC\\Auxiliary\\Build\\vcvars64.bat" >nul 2>nul\r\n'
        f'@cl {flags} {games} "{HERE / "player_windows.cpp"}" /Fe"{out / "ThreeGames.exe"}" '
        f'/link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib winmm.lib || exit /b 1\r\n'
        f'@cl {flags} {games} "{HERE / "test_games.cpp"}" /Fe"{out / "test_games.exe"}" || exit /b 1\r\n',
        encoding="ascii")
    subprocess.run(["cmd", "/c", str(batch)], check=True)
    result = subprocess.run([str(out / "test_games.exe"), str(out)], timeout=600)
    for picture in out.glob("*.ppm"):
        vaultrun.png_from_ppm(picture)
    if result.returncode == 0:
        dist = ROOT / "dist"
        dist.mkdir(exist_ok=True)
        archive = dist / f"ThreeGames-{datetime.date.today():%Y-%m-%d}.zip"
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as package:
            package.write(out / "ThreeGames.exe", "ThreeGames.exe")
            package.write(HERE / "LICENSE-ABA-GAMES.txt", "LICENSE-ABA-GAMES.txt")
            package.writestr("HOW-TO-PLAY.txt", HOW_TO_PLAY.replace("\n", "\r\n"))
        print(f"packed {archive}")
    print(f"exit {result.returncode}")
    return result.returncode


if __name__ == "__main__":
    sys.exit(main())
