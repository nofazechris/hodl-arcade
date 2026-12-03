"""Take Donkey Kong 3 out of MAME's Donkey Kong driver.

Donkey Kong 3 uses the Nintendo RP2A03 sound hardware, and MAME's emulation of it
(src/devices/sound/nes_apu.cpp) is GPL-2.0+. It shares a driver with Donkey Kong, so
building Donkey Kong would otherwise put GPL code into the program. Donkey Kong 3 is not
one of the games in config/games.json.

Usage:  python tools/remove_dkong3.py [MAME_DIR]     (default: ./mame)

Safe to run twice. It stops without writing anything if the source does not look as
expected, for example after a MAME update.
"""

import re
import sys
from pathlib import Path

DRIVER = Path("nintendo")
MARKER = "// Donkey Kong 3 removed (GPL sound code), see tools/remove_dkong3.py"


class Unexpected(Exception):
    pass


def cut(text, start, end, count=1):
    """Remove blocks from a line matching `start` through the next line matching `end`."""
    pattern = re.compile(rf"^(?:{start})[^\n]*\n(?:.*\n)*?(?:{end})[ \t]*\n\n?", re.MULTILINE)
    text, found = pattern.subn("", text)
    if found != count:
        raise Unexpected(f"expected {count} block(s) starting '{start}', found {found}")
    return text


def drop_lines(text, pattern, count):
    """Remove whole lines that contain `pattern`."""
    text, found = re.subn(rf"^[^\n]*(?:{pattern})[^\n]*\n", "", text, flags=re.MULTILINE)
    if found != count:
        raise Unexpected(f"expected {count} line(s) matching '{pattern}', found {found}")
    return text


def function(text, name):
    return cut(text, rf"void dkong_state::{name}\(", r"\}")


def edit_driver(text):
    text = cut(text, r"MACHINE_START_MEMBER\(dkong_state,dkong3\)", r"\}")
    for name in ("dkong3_coin_counter_w", "dkong3_2a03_reset_w", "dkong3_map", "dkong3_io_map",
                 "dk3_braze", "dkong3", "dkong3b", "init_dkong3", "init_dkong3hs"):
        text = function(text, name)
    for name in ("dkong3", "dkong3b"):
        text = cut(text, rf"static INPUT_PORTS_START\( {name} \)", r"INPUT_PORTS_END")
    for name in ("dkong3", "dkong3j", "dkong3b", "dkong3hs"):
        text = cut(text, rf"ROM_START\( {name} \)", r"ROM_END")
    return drop_lines(text, r"^GAME\(\s*\d+,\s*dkong3(?:j|b|hs)?,", 4)


def edit_video(text):
    for name in ("dkong3_decode_info", "dkong3_net_info"):
        text = cut(text, rf"static const res_net(?:_decode)?_info {name} =", r"\};")
    text = function(text, "dkong3_palette")
    return function(text, "dkong3_gfxbank_w")


def edit_audio(text):
    for name in ("dkong3_sound1_map", "dkong3_sound2_map", "dkong3_audio"):
        text = function(text, name)
    return text


def edit_header(text):
    text = drop_lines(text, r'#include "cpu/m6502/rp2a03\.h"', 1)
    text = drop_lines(text, r"m_dev_rp2a03[ab]\b", 4)
    text = drop_lines(text, r"m_dkong3_tap", 1)
    return drop_lines(
        text,
        r"\b(?:dk3_braze|dkong3b?|dkong3_audio|init_dkong3(?:hs)?|dkong3_coin_counter_w|dkong3_2a03_reset_w"
        r"|dkong3_gfxbank_w|dkong3_palette|dkong3_io_map|dkong3_map|dkong3_sound[12]_map)\b *[();]",
        15,
    )


def edit_game_list(text):
    """MAME's master list names every game; the build fails to link if these stay."""
    return drop_lines(text, r"^dkong3(?:j|b|hs)?[ 	]*(?://|$)", 4)


EDITS = {
    DRIVER / "dkong.cpp": edit_driver,
    DRIVER / "dkong_v.cpp": edit_video,
    DRIVER / "dkong_a.cpp": edit_audio,
    DRIVER / "dkong.h": edit_header,
    Path("mame.lst"): edit_game_list,
}


def patch(mame_dir):
    """Edit all the files, or none. Returns the names of the files changed."""
    results = {}
    for name, edit in EDITS.items():
        path = Path(mame_dir) / "src" / "mame" / name
        raw = path.read_bytes().decode("utf-8")
        newline = "\r\n" if "\r\n" in raw else "\n"
        text = raw.replace("\r\n", "\n")
        if MARKER in text:
            continue
        first, _, rest = edit(text).partition("\n")  # keep MAME's license line first
        results[path] = f"{first}\n{MARKER}\n{rest}".replace("\n", newline)
    for path, text in results.items():
        path.write_bytes(text.encode("utf-8"))
    return [path.name for path in results]


if __name__ == "__main__":
    try:
        changed = patch(sys.argv[1] if len(sys.argv) > 1 else "mame")
    except (Unexpected, OSError) as error:
        sys.exit(f"Nothing was changed: {error}")
    print("changed: " + ", ".join(changed) if changed else "already removed")
