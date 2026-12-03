"""Print the MAME build command that includes only the games in config/games.json.

With --test, build a separate program (hodltest) that also has Robby Roto, a game its author
released for free non-commercial use. It is for private testing and is never shipped.
"""

import json
import sys
from pathlib import Path

CONFIG = Path(__file__).resolve().parent.parent / "config" / "games.json"


TEST_SOURCE = "src/mame/bally/astrocde.cpp"


def load_games(path=CONFIG):
    return json.loads(Path(path).read_text(encoding="utf-8"))["games"]


def source_files(games):
    """Driver files for the games, each listed once, in a stable order."""
    return sorted({game["source"] for game in games})


def build_command(games, jobs=3, test=False):
    # Few parallel jobs: large MAME files can need more than 1 GB of memory each.
    sources = source_files(games) + ([TEST_SOURCE] if test else [])
    subtarget = "hodltest" if test else "hodl"
    return f"make SUBTARGET={subtarget} SOURCES={','.join(sources)} REGENIE=1 -j{jobs}"


if __name__ == "__main__":
    print(build_command(load_games(), test="--test" in sys.argv[1:]))
