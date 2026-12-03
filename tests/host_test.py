"""Build tests/host_test.cpp with Microsoft's compiler and run it against the DLL.

Not part of the unit tests: it needs a finished DLL and Visual Studio.

    python tests/host_test.py cycle    every game in the DLL, on blank stand-in files
    python tests/host_test.py play     Robby Roto in the test DLL, with its real files

Add --dll to pick a DLL (default: build/lib/hodl_arcade_test.dll).
"""

import argparse
import shutil
import struct
import subprocess
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

import build_command
import smoke_test

VSWHERE = r"C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe"


def compile_host(work):
    studio = subprocess.run([VSWHERE, "-latest", "-property", "installationPath"], capture_output=True, text=True,
                            check=True).stdout.strip()
    batch = work / "compile.bat"
    batch.write_text(
        f'@call "{studio}\\VC\\Auxiliary\\Build\\vcvars64.bat" >nul\r\n'
        f'@cl /nologo /EHsc /std:c++17 /W4 /O2 /I"{ROOT / "include"}" "{ROOT / "tests" / "host_test.cpp"}" '
        f'/Fe:"{work / "host_test.exe"}" /Fo:"{work}\\\\" /link psapi.lib\r\n', encoding="ascii")
    subprocess.run(["cmd", "/c", str(batch)], check=True)
    return work / "host_test.exe"


def bmp_to_png(path):
    data = path.read_bytes()
    offset = struct.unpack_from("<I", data, 10)[0]
    width, height = struct.unpack_from("<ii", data, 18)
    height = -height
    rows = bytearray()
    for y in range(height):
        line = data[offset + y * width * 4:offset + (y + 1) * width * 4]
        rows.append(0)
        for x in range(width):
            rows += bytes((line[x * 4 + 2], line[x * 4 + 1], line[x * 4]))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    path.with_suffix(".png").write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
                                         + chunk(b"IDAT", zlib.compress(bytes(rows))) + chunk(b"IEND", b""))
    path.unlink()


def blank_roms(emulator, folder, names):
    for name in names:
        xml = smoke_test.run(str(emulator), ["-listxml", name], str(folder), 120).stdout
        for sub, filename, size in smoke_test.rom_files(xml, name):
            (folder / sub).mkdir(parents=True, exist_ok=True)
            (folder / sub / filename).write_bytes(bytes(size))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("mode", choices=("play", "cycle"))
    parser.add_argument("--dll", default=str(ROOT / "build" / "lib" / "hodl_arcade_test.dll"))
    parser.add_argument("--roms", default=str(ROOT / "roms"))
    args = parser.parse_args(argv)
    dll = Path(args.dll).resolve()
    test_dll = dll.stem.endswith("_test")

    work = ROOT / "build" / "host-test" / args.mode
    shutil.rmtree(work, ignore_errors=True)
    (work / "save").mkdir(parents=True)
    host = compile_host(work)

    if args.mode == "play":
        command = [host, "play", dll, Path(args.roms).resolve(), work / "save", "robby", work]
    else:
        names = [g["set"] for g in build_command.load_games()] + (["robby"] if test_dll else [])
        blank = work / "blank-roms"
        blank.mkdir()
        emulator = ROOT / "mame" / ("hodltest.exe" if test_dll else "hodl.exe")
        print("making blank stand-in files", flush=True)
        blank_roms(emulator, blank, names)
        command = [host, "cycle", dll, blank, work / "save"]

    result = subprocess.run([str(part) for part in command], cwd=work, timeout=900)
    for shot in work.glob("*.bmp"):
        bmp_to_png(shot)
    print(f"exit {result.returncode}")
    return result.returncode


if __name__ == "__main__":
    sys.exit(main())
