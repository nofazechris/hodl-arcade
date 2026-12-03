"""Write THIRD_PARTY_NOTICES.txt: the credits and license texts that go with the library.

Run from this folder after building MAME and the library:

    python tools/notices.py

The list of files comes from the compiler's dependency (*.d) files, so it names what was
really read. That includes the private test build, so it can credit more than is shipped.
Exit code 1 means a bundled library has no license text that this script could find.
This is a screening aid, not legal advice.
"""

import argparse
import re
import sys
from pathlib import Path

import license_check

ROOT = Path(__file__).resolve().parent.parent
RULE = "=" * 78

NAMED_LIKE_A_LICENSE = re.compile(r"^(LICEN[CS]E|COPYING|COPYRIGHT)([._-].*)?$", re.IGNORECASE)
# These folders also offer a GPL or documentation license; only the permissive one applies.
ONLY_THESE = {"flac": ["COPYING.Xiph"], "tap-windows6": ["COPYRIGHT.MIT"], "zstd": ["LICENSE"]}
# Libraries whose license is in a readme or at the top or bottom of a source file.
INSIDE_A_FILE = {
    "libjpeg": ("README", "\nLEGAL ISSUES"),
    "lua": ("src/lua.h", "Copyright (C)"),
    "lua-zlib": ("README", "The MIT License"),
    "lzma": ("C/7z.h", "Public domain"),
}
GRANT = re.compile(r"permission is hereby granted|public domain|redistribution and use|provided ['\"]as[- ]is|"
                   r"disclaims copyright|boost software license|spdx-license-identifier|license:", re.IGNORECASE)
COMMENT = re.compile(r"/\*.*?\*/|(?:^[ \t]*//[^\n]*\n)+|--\[\[.*?\]\]", re.DOTALL | re.MULTILINE)
HOLDERS = re.compile(r"copyright-holders:[ \t]*([^\r\n*]+)", re.IGNORECASE)


def read(path):
    return path.read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n").strip()


def license_comment(path):
    """The first comment block in a source file that grants a license."""
    blocks = (m.group(0).strip() for m in COMMENT.finditer(read(path) + "\n"))
    return next((b for b in blocks if GRANT.search(b)), "")


def from_inside(path, marker):
    """The license inside a readme (to its end or to REFERENCES) or the comment holding it."""
    text = read(path)
    if path.name == "README":
        return (marker + text.rsplit(marker, 1)[1]).split("\nREFERENCES", 1)[0].strip()
    comments = [m.group(0) for m in COMMENT.finditer(text) if marker in m.group(0)]
    return comments[-1].strip()


def third_party(mame, name, files):
    """[(where it came from, license text)] for one folder of mame/3rdparty."""
    top = mame / "3rdparty" / name
    if name in INSIDE_A_FILE:
        source, marker = INSIDE_A_FILE[name]
        return [(f"3rdparty/{name}/{source}", from_inside(top / source, marker))]

    found = []
    if name in ONLY_THESE:
        found = [top / n for n in ONLY_THESE[name]]
    else:
        folders = {top}
        for file in files:
            folders.update(p for p in file.parents if p != top and top in p.parents)
        for folder in sorted(folders):
            found += sorted(p for p in folder.iterdir() if p.is_file() and NAMED_LIKE_A_LICENSE.match(p.name)
                            and p.suffix.lower() not in license_check.SOURCE_SUFFIXES)
    texts = [(p.relative_to(mame).as_posix(), read(p)) for p in found]
    if texts:
        return texts

    seen = {}
    for file in sorted(files):
        comment = license_comment(file)
        if comment and comment not in seen.values():
            seen[file.relative_to(mame).as_posix()] = comment
    return list(seen.items())


def mame_credits(files):
    """{license name: sorted copyright holders} for MAME's own source files."""
    credits = {}
    for file in files:
        group, reason = license_check.classify(read(file))
        if group == "blocked":
            continue  # read by the compiler but left out of the program; see config/reviewed.json
        holders = HOLDERS.search("\n".join(read(file).splitlines()[:license_check.HEADER_LINES]))
        if group == "ok" and holders:
            names = (n.strip() for n in holders.group(1).split(","))
            credits.setdefault(reason, set()).update(n for n in names if n)
    return {k: sorted(v, key=str.lower) for k, v in sorted(credits.items())}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--mame", default=str(ROOT / "mame"))
    parser.add_argument("--runtime", default="C:/msys64/ucrt64/share/licenses", help="MSYS2 license folder")
    parser.add_argument("--out", default=str(ROOT / "THIRD_PARTY_NOTICES.txt"))
    args = parser.parse_args(argv)

    mame = Path(args.mame).resolve()
    base = mame / "build" / "projects" / "windows" / "mamehodl" / "gmake-mingw64-gcc"
    read_by_compiler = set(license_check.files_from_deps(mame / "build", base))
    read_by_compiler |= set(license_check.files_from_deps(ROOT / "build" / "lib", base))

    own, bundled = [], {}
    for file in read_by_compiler:
        if mame not in file.parents:
            continue
        parts = file.relative_to(mame).parts
        if parts[0] == "src":
            own.append(file)
        elif parts[0] == "3rdparty" and len(parts) > 2:
            bundled.setdefault(parts[1], []).append(file)

    out = [
        "THIRD-PARTY NOTICES: HODL arcade emulator library",
        RULE,
        "The library is built from parts of MAME 0.289 (https://www.mamedev.org), with two",
        "changes: Donkey Kong 3 and entries for games whose original is not included were",
        "removed. Only parts under permissive licenses were meant to be included.",
        "No game software is included.",
        "",
        "MAME is a registered trademark. This notice does not give permission to use the name",
        "or logo.",
        "",
        "This software is based in part on the work of the Independent JPEG Group.",
        "",
    ]

    credits = mame_credits(own)
    for name, holders in credits.items():
        out += [RULE, f"MAME source files under {name}", RULE, "Copyright holders:"]
        out += [f"  {holder}" for holder in holders]
        text = next((p for p in (mame / "docs" / "legal").iterdir() if p.name.lower() == name.lower()
                     or p.name.lower() + "-1.0" == name.lower()), None)
        if text:
            out += ["", read(text)]
        out.append("")

    missing = []
    for name in sorted(bundled):
        if name == "compat":
            continue  # small build shims that are part of MAME's tree
        texts = third_party(mame, name, bundled[name])
        if not texts:
            missing.append(name)
        for source, text in texts:
            out += [RULE, f"{name}  ({source})", RULE, text, ""]

    for folder in ("crt", "winpthreads"):
        for path in sorted((Path(args.runtime) / folder).iterdir()):
            out += [RULE, f"Compiler runtime: {folder}  ({path.name})", RULE, read(path), ""]
    out += [RULE, "Compiler runtime: GCC", RULE,
            "Parts of the GCC runtime (libgcc, libstdc++) are included under the GNU General Public",
            "License 3 with the GCC Runtime Library Exception 3.1, which allows this use.",
            "https://www.gnu.org/licenses/gcc-exception-3.1.html", ""]

    Path(args.out).write_text("\n".join(out), encoding="utf-8")
    holders = len({h for names in credits.values() for h in names})
    print(f"wrote {args.out}: {holders} copyright holders, {len(bundled)} bundled libraries")
    for name in missing:
        print(f"NO LICENSE TEXT FOUND: {name}")
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
