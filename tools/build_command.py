"""Print the MAME build command that includes only the games in config/games.json.

With --test, build a separate program (hodltest) that also has the games in
config/free_games.json, released for free NON-COMMERCIAL use. It is for private testing and
demonstration only and is never shipped.
"""

import json
import sys
from pathlib import Path

CONFIG = Path(__file__).resolve().parent.parent / "config" / "games.json"


FREE_CONFIG = CONFIG.with_name("free_games.json")


def load_games(path=CONFIG):
    return json.loads(Path(path).read_text(encoding="utf-8"))["games"]


def load_free_games():
    return load_games(FREE_CONFIG)


def source_files(games):
    """Driver files for the games, each listed once, in a stable order."""
    return sorted({game["source"] for game in games})


def build_command(games, jobs=3, test=False):
    # Few parallel jobs: large MAME files can need more than 1 GB of memory each.
    sources = source_files(games + (load_free_games() if test else []))
    subtarget = "hodltest" if test else "hodl"
    return f"make SUBTARGET={subtarget} SOURCES={','.join(sources)} REGENIE=1 -j{jobs}"


if __name__ == "__main__":
    print(build_command(load_games(), test="--test" in sys.argv[1:]))
