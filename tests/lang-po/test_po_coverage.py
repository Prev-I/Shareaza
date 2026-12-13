import contextlib
import io
import json
import os
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import po_coverage as coverage  # noqa: E402

T, F, U = "translated", "fuzzy", "untranslated"

HEADER = 'msgid ""\nmsgstr ""\n"Project-Id-Version: x\\n"\n\n'

PO = HEADER + '''#: a
msgid "one"
msgstr "uno"

#: b
#, fuzzy
msgid "two"
msgstr "due?"

#: c
msgid "three"
msgstr ""

#: d
msgid "long "
"text"
msgstr "testo "
"lungo"

#: e
#, fuzzy
msgid "five"
msgstr ""

#~ msgid "gone"
#~ msgstr "andato"
'''


class Parse(unittest.TestCase):
    def test_statuses_multiline_and_exclusions(self):
        # header and the obsolete entry are left out; fuzzy with empty msgstr is untranslated
        self.assertEqual(coverage.parse_po(PO), {
            "one": "translated", "two": "fuzzy", "three": "untranslated",
            "long text": "translated", "five": "untranslated"})

    def test_counts_are_over_the_pot_and_stale_is_apart(self):
        pot = {"one": "untranslated", "two": "untranslated", "three": "untranslated",
               "long text": "untranslated", "five": "untranslated", "missing": "untranslated"}
        po = coverage.parse_po(PO)
        po["old"] = "translated"
        n = coverage.counts(pot, po)
        self.assertEqual((n["translated"], n["fuzzy"], n["untranslated"], n["total"]),
                         (2, 1, 3, 6))
        self.assertEqual((n["stale"], n["coverage"]), (1, 33.3))

    def test_coverage_is_truncated_not_rounded(self):
        pot = {str(i): U for i in range(2500)}
        po = {str(i): T for i in range(2499)}
        self.assertEqual(coverage.counts(pot, po)["coverage"], 99.9)

    def test_empty_catalogue(self):
        self.assertEqual(coverage.counts({}, {})["coverage"], 0.0)

    def test_crlf_text(self):
        self.assertEqual(coverage.parse_po(PO.replace("\n", "\r\n"))["one"], "translated")


class Compare(unittest.TestCase):
    def test_regressions_new_and_removed(self):
        base_pot = {"a": U, "b": U, "c": U, "d": U, "old": U}
        base_po = {"a": T, "b": T, "c": T, "d": U, "old": T}
        pot = {"a": U, "b": U, "c": U, "d": U, "n1": U, "n2": U}
        po = {"a": T, "b": F, "n1": T}  # b fuzzy, c gone from the .po, n2 absent
        r = coverage.compare(base_pot, base_po, pot, po)
        # "old" left the pot: not a regression
        self.assertEqual(r["regressions"], ["b", "c"])
        self.assertEqual((r["new_source"], r["new_source_translated"],
                          r["new_source_remaining"]), (2, 1, 1))
        self.assertEqual(r["removed_source"], 1)

    def test_old_untranslated_is_not_new(self):
        r = coverage.compare({"a": U}, {"a": U}, {"a": U}, {"a": U})
        self.assertEqual((r["regressions"], r["new_source"], r["removed_source"]), ([], 0, 0))


class Markdown(unittest.TestCase):
    def test_regression_list_is_escaped_and_headed(self):
        row = {"catalogue": "default-xx.po", "translated": 0, "fuzzy": 0, "untranslated": 1,
               "total": 1, "stale": 0, "coverage": 0.0, "regressions": ["a\nb\tc`d\\"],
               "new_source_translated": 0, "new_source_remaining": 0, "removed_source": 0}
        text = coverage.markdown([row], "REV")
        self.assertTrue(text.startswith("## Translation coverage"))
        self.assertIn("- ``a\\nb\\tc`d\\\\``", text)
        self.assertEqual(len(text.splitlines()), 10)

    def test_rows_for_new_and_removed_catalogues(self):
        rows = [{"catalogue": "default-new.po", "translated": 1, "fuzzy": 0, "untranslated": 0,
                 "total": 1, "stale": 0, "coverage": 100.0, "new_catalogue": True},
                {"catalogue": "default-old.po", "removed_catalogue": True}]
        text = coverage.markdown(rows, "REV")
        self.assertIn("| default-new.po | 1 | 0 | 0 | 100.0% | 0 | new catalogue | - | - |", text)
        self.assertIn("| default-old.po | - | - | - | - | - | removed catalogue | - | - |", text)


def hermetic_env():
    """The test repository's git: no GIT_* variables and no user or system config."""
    env = coverage.git_env()
    env.update(GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM="1")
    return env


def pot_text(*ids):
    return HEADER + "".join(f'msgid "{i}"\nmsgstr ""\n\n' for i in ids)


def po_text(**entries):
    return HEADER + "".join(f'msgid "{i}"\nmsgstr "{s}"\n\n' for i, s in entries.items())


class GitBase(unittest.TestCase):
    """The command line against a throwaway repository, with --base."""

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.repo = tmp.name
        os.makedirs(os.path.join(self.repo, "Languages"))
        patch = mock.patch.object(coverage, "ROOT", self.repo)
        patch.start()
        self.addCleanup(patch.stop)

    def git(self, *cmd):
        subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t",
                        "-c", "commit.gpgsign=false", "-c", f"core.hooksPath={os.devnull}", *cmd],
                       cwd=self.repo, env=hermetic_env(), check=True, capture_output=True)

    def write(self, name, text):
        with open(os.path.join(self.repo, "Languages", name), "w", encoding="utf-8") as f:
            f.write(text)

    def commit(self, message):
        self.git("add", "-A")
        self.git("commit", "-q", "-m", message)

    def run_main(self, *argv):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = coverage.run(list(argv))
        return code, out.getvalue(), err.getvalue()

    def test_end_to_end(self):
        self.git("init", "-q")
        self.write("default-en.pot", pot_text("a", "b"))
        self.write("default-xx.po", po_text(a="A", b="B"))
        self.commit("base")
        self.write("default-en.pot", pot_text("a", "b", "c"))
        self.write("default-xx.po", po_text(a="A", b="", c="") + 'msgid "stale"\nmsgstr "S"\n')
        rows = coverage.report(["Languages/default-xx.po"], "HEAD")
        self.assertEqual(self.run_main("--base", "HEAD", "--json")[0], 0)
        self.assertEqual(self.run_main("--base", "HEAD", "--fail-on-regression")[0], 3)
        self.assertEqual(self.run_main()[0], 0)
        row = rows[0]
        self.assertEqual((row["translated"], row["untranslated"], row["total"], row["stale"]),
                         (1, 2, 3, 1))
        self.assertEqual(row["regressions"], ["b"])
        self.assertEqual((row["new_source"], row["new_source_remaining"]), (1, 1))
        self.assertIn("| 1 | 0/1 | 0 |", coverage.markdown(rows, "HEAD"))
        json.dumps(rows)

    def test_new_and_removed_catalogues(self):
        self.git("init", "-q")
        self.write("default-en.pot", pot_text("a"))
        self.write("default-old.po", po_text(a="A"))
        self.commit("base")
        os.remove(os.path.join(self.repo, "Languages", "default-old.po"))
        self.write("default-new.po", po_text(a="A"))
        code, out, _ = self.run_main("--base", "HEAD", "--fail-on-regression")
        self.assertEqual(code, 3)
        self.assertIn("| default-new.po | 1 | 0 | 0 | 100.0% | 0 | new catalogue | - | - |", out)
        self.assertIn("| default-old.po | - | - | - | - | - | removed catalogue | - | - |", out)

    def test_missing_pot_at_base_exits_2(self):
        self.git("init", "-q")
        self.write("default-xx.po", po_text(a="A"))
        self.commit("base")
        self.write("default-en.pot", pot_text("a"))
        code, _, err = self.run_main("--base", "HEAD")
        self.assertEqual(code, 2)
        self.assertIn("does not exist at HEAD", err)

    def test_bad_base_exits_2(self):
        self.git("init", "-q")
        self.write("default-en.pot", pot_text("a"))
        for base in ("--base=--upload-pack=x", "--base=nonexistent"):
            self.assertEqual(self.run_main(base)[0], 2)

    def test_crash_exits_2_not_regression(self):
        with mock.patch.object(coverage, "report", side_effect=RuntimeError("boom")):
            code, _, err = self.run_main("--base", "HEAD", "--fail-on-regression")
        self.assertEqual(code, 2)
        self.assertIn("RuntimeError: boom", err)


if __name__ == "__main__":
    unittest.main()
