"""Build the DLL that the game loads, from a finished MAME build.

Run from an MSYS2 UCRT64 shell after tools/build.sh:

    python tools/build_library.py            build/lib/hodl_arcade.dll   (the 20 games)
    python tools/build_library.py --test     build/lib/hodl_arcade_test.dll (adds Robby Roto)

It compiles library/hodl_arcade.cpp with the same settings MAME was built with, then links
it with MAME's libraries as listed in MAME's own makefile.
"""

import argparse
import json
import re
import shlex
import subprocess
import sys
from pathlib import Path

import build_command

ROOT = Path(__file__).resolve().parent.parent
TEST_GAME = {"set": "robby", "title": "The Adventures of Robby Roto!", "maker": "Dave Nutting Associates / Bally Midway",
             "year": 1981}


def c_string(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def games_include(games):
    rows = [f"    {{ {c_string(g['set'])}, {c_string(g['title'])}, {c_string(g['maker'])}, {g['year']} }},"
            for g in games]
    return "// license:BSD-3-Clause\n// Written by tools/build_library.py.\n" + "\n".join(rows) + "\n"


def release_settings(makefile_text):
    """The variables of the release64 section of a GENie makefile."""
    section = makefile_text.split("ifeq ($(config),release64)", 1)[1].split("\nendif", 1)[0]
    settings = {}
    for name, op, value in re.findall(r"^[ \t]*(?:override[ \t]+)?(\w+)[ \t]*(\+=|:?=)(.*)$", section, re.MULTILINE):
        settings[name] = (settings.get(name, "") + " " + value.strip()) if op == "+=" else value.strip()
    return settings


def expand(value, settings):
    """Replace $(NAME) references; names the makefile leaves to the environment become empty."""
    for _ in range(10):
        value, count = re.subn(r"\$\((\w+)\)", lambda m: settings.get(m[1], ""), value)
        if not count:
            break
    return shlex.split(value)


def run(command, cwd):
    result = subprocess.run(command, cwd=cwd)
    if result.returncode:
        sys.exit(f"failed with exit {result.returncode}: {' '.join(command[:3])} ...")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--test", action="store_true", help="build the private test library with Robby Roto")
    parser.add_argument("--mame", default=str(ROOT / "mame"))
    args = parser.parse_args(argv)

    mame = Path(args.mame).resolve()
    subtarget = "hodltest" if args.test else "hodl"
    gmake = mame / "build" / "projects" / "windows" / f"mame{subtarget}" / "gmake-mingw64-gcc"
    makefile = gmake / f"{subtarget}.make"
    if not makefile.exists():
        sys.exit(f"{makefile} is missing: build MAME first with tools/build.sh{' --test' if args.test else ''}")
    settings = release_settings(makefile.read_text(encoding="utf-8"))

    name = "hodl_arcade_test" if args.test else "hodl_arcade"
    out = ROOT / "build" / "lib"
    work = out / f"{name}.obj"
    work.mkdir(parents=True, exist_ok=True)
    games = build_command.load_games() + ([TEST_GAME] if args.test else [])
    (work / "hodl_games.inc").write_text(games_include(games), encoding="utf-8")

    flags = expand(settings["ALL_CXXFLAGS"] if "ALL_CXXFLAGS" in settings else "", settings)
    flags = [f for f in flags if f not in ("-g", "-MMD", "-MP") and not f.startswith("-Werror")]
    obj = work / "hodl_arcade.o"
    print("compiling library/hodl_arcade.cpp", flush=True)
    run(["g++", *flags, "-DHODL_BUILD_DLL", "-MMD", "-MF", str(work / "hodl_arcade.d"),
         f"-I{ROOT / 'include'}", f"-I{work}", "-I../../../../../src", "-c", str(ROOT / "library" / "hodl_arcade.cpp"),
         "-o", str(obj)], gmake)

    objects = expand(" ".join(re.findall(r"\$\(OBJDIR\)/\S+\.o", makefile.read_text(encoding="utf-8")
                                          .split("ifeq ($(config),release64)", 1)[1].split("\nendif", 1)[0])),
                     settings)
    resource = work / "manifest.o"
    run(["windres", "hodl_arcade.rc", str(resource)], ROOT / "library")

    dll = out / f"{name}.dll"
    print(f"linking {dll.name} (this takes a while)", flush=True)
    run(["g++", "-shared", "-o", str(dll), str(obj), str(resource), *objects, *expand(settings["ALL_LDFLAGS"], settings),
         "-static-libgcc", "-static-libstdc++", "-Wl,--exclude-all-symbols",
         f"-Wl,-Map,{work / (name + '.map')}",
         "-Wl,--start-group", *expand(settings["LIBS"], settings), "-Wl,--end-group"], gmake)
    # The symbol list is what the license check reads; take it before stripping the DLL.
    with open(out / f"{name}.symbols.txt", "w", encoding="utf-8") as symbols:
        subprocess.run(["nm", "-C", str(dll)], stdout=symbols, check=True)
    run(["strip", str(dll)], gmake)
    print(f"built {dll} ({dll.stat().st_size / 1048576:.0f} MB, {len(games)} games)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
