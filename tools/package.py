"""Collect what the game team gets into dist/hodl-arcade-DATE/ and a zip of it.

    python tools/package.py

Only the files listed here go in: never the test library, ROM files or screenshots of them.
"""

import datetime
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FILES = {
    "build/lib/hodl_arcade.dll": "hodl_arcade.dll",
    "include/hodl_arcade.h": "include/hodl_arcade.h",
    "tests/host_test.cpp": "tests/host_test.cpp",
    "INTEGRATION.md": "INTEGRATION.md",
    "THIRD_PARTY_NOTICES.txt": "THIRD_PARTY_NOTICES.txt",
}


def main():
    missing = [source for source in FILES if not (ROOT / source).is_file()]
    if missing:
        sys.exit("missing, so nothing was packed: " + ", ".join(missing))
    name = f"hodl-arcade-{datetime.date.today():%Y-%m-%d}"
    folder = ROOT / "dist" / name
    shutil.rmtree(folder, ignore_errors=True)
    for source, target in FILES.items():
        (folder / target).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(ROOT / source, folder / target)
    archive = shutil.make_archive(str(ROOT / "dist" / name), "zip", ROOT / "dist", name)
    print(f"packed {archive} ({Path(archive).stat().st_size / 1048576:.0f} MB, {len(FILES)} files)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
