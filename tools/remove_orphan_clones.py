"""Remove clone entries whose original game is not part of this build.

Some driver files also describe conversions of games from other files (for example a
"Hero" conversion that runs on Donkey Kong hardware). In a cut-down build the original is
missing, MAME's self-check fails, and games from the same file refuse to start.

Usage:  python tools/remove_orphan_clones.py [MAME_DIR] [--test]     (default: ./mame)

Reads the driver files named in config/games.json, and with --test also those in
config/free_games.json. Safe to run twice.
"""

import re
import sys
from pathlib import Path

import build_command

# One game entry on one line; some files put a number comment in front.
ENTRY = re.compile(
    r"^(?P<lead>[ \t]*(?:/\*[^*\n]*\*/)?[ \t]*)(?P<macro>GAMEL?)[ \t]*\("
    r"[ \t]*[^,\n]+,[ \t]*(?P<name>\w+)[ \t]*,[ \t]*(?P<parent>\w+)[ \t]*,"
)
REMOVED = "// not in this build, original game missing: "


def entries(text):
    for line in text.split("\n"):
        match = ENTRY.match(line)
        if match:
            yield match["name"], match["parent"], line


def find_orphans(texts):
    """Names of entries whose parent is not defined in any of the given sources."""
    found = [entry for text in texts for entry in entries(text)]
    orphans = set()
    while True:  # a clone of a removed entry is an orphan too
        names = {name for name, _, _ in found} - orphans
        more = {name for name, parent, _ in found if parent != "0" and parent not in names} - orphans
        if not more:
            return orphans
        orphans |= more


def comment_out(text, orphans):
    lines = text.split("\n")
    for index, line in enumerate(lines):
        match = ENTRY.match(line)
        if match and match["name"] in orphans:
            if line.count("(") > line.count(")"):
                raise ValueError(f"entry for {match['name']} spans more than one line")
            lines[index] = REMOVED + line.lstrip()
    return "\n".join(lines)


def trim_list(text, sources, orphans):
    """Drop the names from mame.lst, only inside the sections of our driver files."""
    wanted = {source.removeprefix("src/mame/") for source in sources}
    kept, inside = [], False
    for line in text.split("\n"):
        if line.startswith("@source:"):
            inside = line.removeprefix("@source:").strip() in wanted
        elif inside:
            words = line.split()
            if words and words[0] in orphans:
                continue
        kept.append(line)
    return "\n".join(kept)


def patch(mame_dir, sources):
    mame_dir = Path(mame_dir)
    paths = [mame_dir / source for source in sources]
    # Bytes in and out, so Windows line endings stay as they are.
    texts = {path: path.read_bytes().decode("utf-8") for path in paths}
    orphans = find_orphans(texts.values())
    if not orphans:
        return set()
    changed = {path: comment_out(text, orphans) for path, text in texts.items()}
    game_list = mame_dir / "src" / "mame" / "mame.lst"
    changed[game_list] = trim_list(game_list.read_bytes().decode("utf-8"), sources, orphans)
    for path, text in changed.items():
        if text != path.read_bytes().decode("utf-8"):
            path.write_bytes(text.encode("utf-8"))
    return orphans


if __name__ == "__main__":
    arguments = [a for a in sys.argv[1:] if a != "--test"]
    games = build_command.load_games()
    if "--test" in sys.argv[1:]:
        games += build_command.load_free_games()
    try:
        orphans = patch(arguments[0] if arguments else "mame", build_command.source_files(games))
    except (ValueError, OSError) as error:
        sys.exit(f"Nothing was changed: {error}")
    wanted = orphans & {game["set"] for game in games}
    if wanted:
        sys.exit(f"These games from config/games.json lost their original: {sorted(wanted)}")
    print(f"removed {len(orphans)} entries: {' '.join(sorted(orphans))}" if orphans else "nothing to remove")
