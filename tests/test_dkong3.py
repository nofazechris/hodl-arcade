import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))

import remove_dkong3

SOURCE = """void dkong_state::keep()
{
}

void dkong_state::drop(int x)
{
    if (x)
    {
    }
}

int after;
"""


class CutTests(unittest.TestCase):
    def test_removes_one_whole_function_and_nothing_else(self):
        out = remove_dkong3.function(SOURCE, "drop")
        self.assertEqual(out, "void dkong_state::keep()\n{\n}\n\nint after;\n")

    def test_stops_when_the_source_is_not_as_expected(self):
        with self.assertRaises(remove_dkong3.Unexpected):
            remove_dkong3.function(SOURCE, "missing")
        with self.assertRaises(remove_dkong3.Unexpected):
            remove_dkong3.drop_lines(SOURCE, "after", 2)


if __name__ == "__main__":
    unittest.main()
