"""Build and test Vault Run with Microsoft's compiler.

    python games/vaultrun/build.py

Makes build/vaultrun/VaultRun.exe (needs nothing installed to run), runs the rule checks,
leaves pictures of a few moments beside them and packs a zip to share in dist/.
"""

import datetime
import struct
import subprocess
import sys
import zipfile
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
VSWHERE = r"C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe"
HOW_TO_PLAY = """VAULT RUN (working name) - early test version

Double-click VaultRun.exe. Windows may warn that the publisher is unknown, because the
program is not signed: choose "More info", then "Run anyway", if you trust who sent it.

Enter      start
Arrows     move
Esc        quit

Pick up coins and carry them to the vault in the middle to bank them. The more you carry,
the slower you are and the more the load is worth. If a bear catches you, everything you
are carrying goes back on the floor. Diamonds stop the bears for a few seconds.
"""


def png_from_ppm(path):
    data = path.read_bytes()
    _, size, _, pixels = data.split(b"\n", 3)
    width, height = (int(n) for n in size.split())
    rows = b"".join(b"\0" + pixels[y * width * 3:(y + 1) * width * 3] for y in range(height))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    path.with_suffix(".png").write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
                                         + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))
    path.unlink()


def main():
    out = ROOT / "build" / "vaultrun"
    out.mkdir(parents=True, exist_ok=True)
    studio = subprocess.run([VSWHERE, "-latest", "-property", "installationPath"], capture_output=True, text=True,
                            check=True).stdout.strip()
    flags = f'/nologo /EHsc /std:c++17 /W4 /O2 /MT /D_CRT_SECURE_NO_WARNINGS /I"{ROOT / "include"}" /Fo"{out}\\\\"'
    game = f'"{HERE / "vaultrun.cpp"}"'
    batch = out / "compile.bat"
    batch.write_text(
        f'@call "{studio}\\VC\\Auxiliary\\Build\\vcvars64.bat" >nul 2>nul\r\n'
        f'@cl {flags} {game} "{HERE / "player_windows.cpp"}" /Fe"{out / "VaultRun.exe"}" '
        f'/link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib winmm.lib || exit /b 1\r\n'
        f'@cl {flags} {game} "{HERE / "test_vaultrun.cpp"}" /Fe"{out / "test_vaultrun.exe"}" || exit /b 1\r\n',
        encoding="ascii")
    subprocess.run(["cmd", "/c", str(batch)], check=True)
    result = subprocess.run([str(out / "test_vaultrun.exe"), str(out)], timeout=300)
    for picture in out.glob("*.ppm"):
        png_from_ppm(picture)
    if result.returncode == 0:
        share(out / "VaultRun.exe")
    print(f"exit {result.returncode}")
    return result.returncode


def share(program):
    """A zip to send someone: the program and how to play it."""
    dist = ROOT / "dist"
    dist.mkdir(exist_ok=True)
    archive = dist / f"VaultRun-{datetime.date.today():%Y-%m-%d}.zip"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as out:
        out.write(program, program.name)
        out.writestr("HOW-TO-PLAY.txt", HOW_TO_PLAY.replace("\n", "\r\n"))
    print(f"packed {archive}")


if __name__ == "__main__":
    sys.exit(main())
