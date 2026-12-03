"""Check the license of every source file that goes into the emulator build.

Usage:
  python tools/license_check.py PATH [PATH ...]     check files or folders
  python tools/license_check.py --deps BUILD_DIR    check what the compiler really read (*.d files)

Each file ends up in one of three groups:
  ok       a permissive license is named in the file header
  blocked  GPL, LGPL or AGPL, or a non-commercial license
  review   no license found, or one this script does not know; a person must read it

With --reviewed FILE.json --root MAME_DIR, licenses already read by a person are accepted:
folder entries settle "review" files only, never "blocked" ones; a blocked file passes only
when it is listed by exact name. Some exceptions also need --symbols FILE (the output of
"nm -C program") to prove that the code was left out of the program.

The exit code is 0 only when every file is ok. This is a screening aid, not legal advice.
"""

import argparse
import json
import re
import sys
from pathlib import Path

SOURCE_SUFFIXES = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".ipp", ".inc", ".m", ".mm"}
ALLOWED = {"bsd-3-clause", "bsd-2-clause", "mit", "zlib", "isc", "cc0-1.0", "bsl-1.0"}
HEADER_LINES = 60

TAG = re.compile(r"(?:\blicense:|SPDX-License-Identifier:)[ \t]*([^\r\n*]+)", re.IGNORECASE)
BLOCKED_TEXT = re.compile(
    r"GNU\s+(?:(?:Lesser|Library|Affero)\s+)?General\s+Public\s+License|non-?commercial",
    re.IGNORECASE,
)
BLOCKED_ID = re.compile(r"(?:a|l)?gpl|-nc\b", re.IGNORECASE)


def classify(text):
    """Return (group, reason) for the text of one source file."""
    header = "\n".join(text.splitlines()[:HEADER_LINES])
    tag = TAG.search(header)
    named = tag.group(1).strip() if tag else ""

    if named and BLOCKED_ID.search(named):
        return "blocked", named
    found = BLOCKED_TEXT.search(header)
    if found:
        return "blocked", " ".join(found.group(0).split())
    if not named:
        return "review", "no license tag"
    if named.lower() in ALLOWED:
        return "ok", named
    return "review", named


def files_under(paths):
    for raw in paths:
        path = Path(raw)
        if path.is_dir():
            yield from (p for p in path.rglob("*") if p.suffix.lower() in SOURCE_SUFFIXES)
        else:
            yield path


def parse_depfile(text):
    """File names listed after the colon in a compiler dependency (.d) file."""
    joined = text.replace("\\\r\n", " ").replace("\\\n", " ")
    names = []
    for line in joined.splitlines():
        _, sep, deps = line.partition(": ")
        if sep:
            # A backslash before a space means the space is part of the file name.
            names += [n.replace("\\ ", " ") for n in re.split(r"(?<!\\)\s+", deps.strip()) if n]
    return names


def files_from_deps(build_dir, base):
    """Every source file named by any .d file. Relative names are resolved against base."""
    seen = set()
    for depfile in Path(build_dir).rglob("*.d"):
        for name in parse_depfile(depfile.read_text(encoding="utf-8", errors="replace")):
            path = Path(name)
            if not path.is_absolute():
                path = Path(base) / path
            if path.suffix.lower() in SOURCE_SUFFIXES:
                seen.add(path.resolve())
    return sorted(seen)


def check(files):
    results = {"ok": [], "blocked": [], "review": []}
    for path in files:
        try:
            text = Path(path).read_text(encoding="utf-8", errors="replace")
        except OSError as error:
            results["review"].append((path, f"cannot read: {error.strerror}"))
            continue
        group, reason = classify(text)
        results[group].append((path, reason))
    return results


def apply_review(results, review, root, symbols=None):
    """Move files a person has already cleared into ok. `symbols` is nm output, or None."""
    root = Path(root).resolve()
    exceptions = {e["path"]: e for e in review.get("exceptions", [])}
    folders = review.get("folders", [])
    out = {"ok": list(results["ok"]), "blocked": [], "review": []}
    for group in ("blocked", "review"):
        for path, reason in results[group]:
            try:
                name = Path(path).resolve().relative_to(root).as_posix()
            except ValueError:
                out[group].append((path, reason))
                continue
            exception = exceptions.get(name)
            folder = next((f for f in folders if name.startswith(f["path"])), None)
            if exception:
                marker = exception.get("absent_symbol")
                if not marker or (symbols is not None and marker not in symbols):
                    out["ok"].append((path, exception["reason"]))
                else:
                    why = "no symbol list to prove it is left out" if symbols is None else "it IS in the program"
                    out["blocked"].append((path, f"{reason}; {why}"))
            elif group == "review" and folder:
                out["ok"].append((path, folder["license"]))
            else:
                out[group].append((path, reason))
    if symbols is not None:
        for marker in review.get("forbidden_symbols", []):
            if marker in symbols:
                out["blocked"].append(("the program", f"contains {marker}"))
    return out


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("paths", nargs="*", help="files or folders to check")
    parser.add_argument("--deps", metavar="BUILD_DIR", help="read the file list from *.d files in BUILD_DIR")
    parser.add_argument("--base", default=".", help="folder that relative names in .d files start from")
    parser.add_argument("--reviewed", metavar="JSON", help="licenses already read by a person")
    parser.add_argument("--root", default="mame", help="MAME folder that paths in --reviewed start from")
    parser.add_argument("--symbols", metavar="FILE", help='output of "nm -C" on the built program')
    args = parser.parse_args(argv)

    files = list(files_under(args.paths))
    if args.deps:
        files += files_from_deps(args.deps, args.base)
    if not files:
        print("No source files found, so nothing was checked.")
        return 2

    results = check(files)
    if args.reviewed:
        symbols = None
        if args.symbols:
            symbols = Path(args.symbols).read_text(encoding="utf-8", errors="replace")
            if not symbols.strip():
                print("The symbol list is empty, so nothing can be proved from it.")
                return 2
        review = json.loads(Path(args.reviewed).read_text(encoding="utf-8"))
        results = apply_review(results, review, args.root, symbols)
    for group in ("blocked", "review"):
        for path, reason in results[group]:
            print(f"{group.upper():8} {path}  ({reason})")
    print(f"checked {len(files)}: " + ", ".join(f"{len(v)} {k}" for k, v in results.items()))
    return 1 if results["blocked"] or results["review"] else 0


if __name__ == "__main__":
    sys.exit(main())
