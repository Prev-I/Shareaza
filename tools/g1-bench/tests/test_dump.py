import contextlib
import io
import os
import tempfile
import unittest

import dump
from benchfmt import MAGIC, encode_annotation


class DumpTest(unittest.TestCase):
    def run_dump(self, data):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "a.bin")
            with open(path, "wb") as f:
                f.write(data)
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(dump.main([path]), 0)
        return out.getvalue().splitlines()

    def test_damaged_line_is_always_printed(self):
        lines = self.run_dump(MAGIC + encode_annotation(1, "start\tX\t1"))
        self.assertIn("truncated tail: 0 bytes", lines)
        self.assertIn("damaged: 0 bytes in 0 spans", lines)

    def test_damaged_line_counts_damage(self):
        lines = self.run_dump(MAGIC + encode_annotation(1, "start\tX\t1") + bytes([9]) * 40)
        self.assertIn("damaged: 40 bytes in 1 spans", lines)


if __name__ == "__main__":
    unittest.main()
