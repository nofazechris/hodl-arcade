import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))

import remove_orphan_clones as orphan_tool

DRIVER = """GAME( 1981, original, 0,        m, i, s, init, ROT0, "A", "Original", 0 )
GAME( 1981, goodclone, original, m, i, s, init, ROT0, "A", "Good clone", 0 )
/* 7 */ GAMEL( 1981, lost,     elsewhere, m, i, s, init, ROT0, "A", "Lost (bootleg)", 0, layout ) // note
GAME( 1981, lostchild, lost,    m, i, s, init, ROT0, "A", "Clone of a lost clone", 0 )
"""


class OrphanTests(unittest.TestCase):
    def test_finds_clones_of_missing_originals_and_their_clones(self):
        self.assertEqual(orphan_tool.find_orphans([DRIVER]), {"lost", "lostchild"})

    def test_original_in_another_file_counts(self):
        other = 'GAME( 1980, elsewhere, 0, m, i, s, init, ROT0, "B", "Elsewhere", 0 )\n'
        self.assertEqual(orphan_tool.find_orphans([DRIVER, other]), set())

    def test_comments_out_only_the_orphans_and_is_repeatable(self):
        once = orphan_tool.comment_out(DRIVER, {"lost", "lostchild"})
        self.assertEqual(once.count(orphan_tool.REMOVED), 2)
        self.assertIn('\nGAME( 1981, goodclone', once)
        self.assertEqual(orphan_tool.find_orphans([once]), set())

    def test_trims_the_list_only_in_our_sections(self):
        listing = "@source:a/ours.cpp\nlost\nkept\n\n@source:b/theirs.cpp\nlost\n"
        out = orphan_tool.trim_list(listing, ["src/mame/a/ours.cpp"], {"lost"})
        self.assertEqual(out, "@source:a/ours.cpp\nkept\n\n@source:b/theirs.cpp\nlost\n")


if __name__ == "__main__":
    unittest.main()
