import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))

import build_command
import license_check


class ClassifyTests(unittest.TestCase):
    def group(self, text):
        return license_check.classify(text)[0]

    def test_permissive_tags_pass(self):
        self.assertEqual(self.group("// license:BSD-3-Clause\n// copyright-holders:Someone\n"), "ok")
        self.assertEqual(self.group("/* SPDX-License-Identifier: MIT */\n"), "ok")

    def test_gpl_family_is_blocked(self):
        self.assertEqual(self.group("// license:GPL-2.0+\n"), "blocked")
        self.assertEqual(self.group("// license:LGPL-2.1+\n"), "blocked")
        self.assertEqual(self.group("/* under the GNU Lesser General\n   Public License */\n"), "blocked")

    def test_non_commercial_is_blocked(self):
        self.assertEqual(self.group("/* free for non-commercial use */\n"), "blocked")

    def test_gpl_text_wins_over_a_permissive_tag(self):
        self.assertEqual(self.group("// license:MIT\n// parts under the GNU General Public License\n"), "blocked")

    def test_unknown_or_missing_needs_a_person(self):
        self.assertEqual(self.group("int main() { return 0; }\n"), "review")
        self.assertEqual(self.group("// license:Something-Else\n"), "review")

    def test_choice_of_licenses_is_not_passed_automatically(self):
        self.assertNotEqual(self.group("// SPDX-License-Identifier: MIT OR Apache-2.0\n"), "ok")


class ReviewTests(unittest.TestCase):
    REVIEW = {
        "folders": [{"path": "lib/", "license": "MIT"}],
        "exceptions": [{"path": "dev/left_out.cpp", "reason": "not linked", "absent_symbol": "left_out_device"}],
        "forbidden_symbols": ["gpl_device"],
    }

    def apply(self, group, name, symbols=None):
        results = {"ok": [], "blocked": [], "review": []}
        results[group].append((Path("root") / name, "reason"))
        return license_check.apply_review(results, self.REVIEW, "root", symbols)

    def test_reviewed_folder_settles_unclear_files(self):
        self.assertEqual(len(self.apply("review", "lib/a.c")["ok"]), 1)

    def test_reviewed_folder_never_settles_blocked_files(self):
        self.assertEqual(len(self.apply("blocked", "lib/a.c")["blocked"]), 1)

    def test_left_out_exception_needs_proof(self):
        self.assertEqual(len(self.apply("blocked", "dev/left_out.cpp")["blocked"]), 1)
        self.assertEqual(len(self.apply("blocked", "dev/left_out.cpp", "main")["ok"]), 1)
        self.assertEqual(len(self.apply("blocked", "dev/left_out.cpp", "left_out_device::start")["blocked"]), 1)

    def test_forbidden_code_in_the_program_is_reported(self):
        results = self.apply("review", "lib/a.c", "gpl_device::reset")
        self.assertEqual(len(results["blocked"]), 1)


class DepfileTests(unittest.TestCase):
    def test_continued_lines_and_spaces(self):
        text = "obj/a.o: src/a.cpp src/a.h \\\n  my\\ folder/b.h\n\nsrc/a.h:\n"
        self.assertEqual(license_check.parse_depfile(text), ["src/a.cpp", "src/a.h", "my folder/b.h"])

    def test_windows_drive_letters_survive(self):
        text = "C:/b/a.o: C:/mame/src/a.cpp\n"
        self.assertEqual(license_check.parse_depfile(text), ["C:/mame/src/a.cpp"])

    def test_checks_headers_the_compiler_pulled_in(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "good.cpp").write_text("// license:BSD-3-Clause\n")
            (root / "bad.h").write_text("// license:GPL-2.0+\n")
            (root / "good.d").write_text("good.o: good.cpp bad.h\n")
            self.assertEqual(license_check.main(["--deps", tmp, "--base", tmp]), 1)

    def test_nothing_to_check_is_not_a_pass(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(license_check.main([tmp]), 2)


class GameListTests(unittest.TestCase):
    def setUp(self):
        self.games = build_command.load_games()

    def test_twenty_different_games(self):
        self.assertEqual(len(self.games), 20)
        self.assertEqual(len({g["set"] for g in self.games}), 20)

    def test_shared_driver_files_are_listed_once(self):
        sources = build_command.source_files(self.games)
        self.assertEqual(len(sources), 17)
        command = build_command.build_command(self.games)
        for source in sources:
            self.assertEqual(command.count(source), 1)

    def test_free_games_only_go_into_the_separate_test_program(self):
        free = build_command.load_free_games()
        self.assertEqual(len({g["set"] for g in free}), 19)
        self.assertFalse({g["set"] for g in free} & {g["set"] for g in self.games})
        normal = build_command.build_command(self.games)
        test = build_command.build_command(self.games, test=True)
        # Williams hardware is shared with Joust and Defender; the rest must stay out.
        only_free = set(build_command.source_files(free)) - set(build_command.source_files(self.games))
        self.assertIn("src/mame/bally/astrocde.cpp", only_free)
        for source in only_free:
            self.assertNotIn(source, normal)
            self.assertIn(source, test)
        self.assertIn("SUBTARGET=hodltest ", test)


if __name__ == "__main__":
    unittest.main()
