"""Tests for check_docs.py, on a small repository tree built for each test."""
import os
import shutil
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_docs  # noqa: E402

AGENTS = """# Rules
The procedure is `docs/RELEASING.md`, the tests are in `tests/`, and
`alpha-test.yml` runs `tests/alpha/test_alpha.cpp`. A tool would write to
`docs/elsewhere/`. A new test goes in `tests/<area>/`, and `tests/alpha/**`
is a pattern. `Prev-I/scoop-bucket` is another repository, and `windows.h`
is not a path.

```bash
g++ -o /tmp/x tests/missing/test_missing.cpp
```
"""

INDEX = """# Designs
| Design |
|---|
| [One](2026-01-02-one-design.md) |
| [Rules](../../AGENTS.md#rules), [site](https://example.org/x.md) |
| [Release](/docs/RELEASING.md "the procedure"), [the tests](../../tests/alpha/) |
"""

AUDIT = "A record: `tests/removed/old.cpp` and [a report](gone.md).\n"

FILES = {
    'AGENTS.md': AGENTS,
    'CLAUDE.md': '@AGENTS.md\n',
    'docs/RELEASING.md': 'Release.\n',
    'docs/design/README.md': INDEX,
    'docs/design/2026-01-02-one-design.md': 'Old text names `tests/gone/`.\n',
    'docs/AUDIT.md': AUDIT,
    'tests/alpha/test_alpha.cpp': '',
    '.github/workflows/alpha-test.yml': '',
}
NOT_READ = {'docs/AUDIT.md': 'a record'}
NOT_IN_REPO = {'AGENTS.md': {'docs/elsewhere/': 'a tool default'}}


class DocsTest(unittest.TestCase):
    def setUp(self):
        self.root = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.root)
        self.tracked = []
        for path, text in FILES.items():
            self.write(path, text)

    def write(self, path, text):
        full = os.path.join(self.root, path)
        os.makedirs(os.path.dirname(full), exist_ok=True)
        with open(full, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
        if path not in self.tracked:
            self.tracked.append(path)

    def edit(self, path, old, new):
        with open(os.path.join(self.root, path), encoding='utf-8') as f:
            text = f.read()
        self.assertIn(old, text, path)
        self.write(path, text.replace(old, new, 1))

    def untrack(self, path):
        self.tracked.remove(path)

    def problems(self):
        return check_docs.check(self.root, self.tracked, NOT_READ, NOT_IN_REPO)

    def test_complete_tree_has_no_problem(self):
        self.assertEqual(self.problems(), [])

    def test_named_file_is_missing(self):
        self.untrack('docs/RELEASING.md')
        self.assertEqual(self.problems(), [
            "AGENTS.md: names `docs/RELEASING.md`, which is not in the repository",
            "docs/design/README.md: links to /docs/RELEASING.md, which is not in the repository"])

    def test_file_on_disk_but_not_tracked_is_missing(self):
        self.untrack('tests/alpha/test_alpha.cpp')
        self.write('tests/alpha/other.cpp', '')
        self.assertEqual(self.problems(), [
            "AGENTS.md: names `tests/alpha/test_alpha.cpp`, which is not in the repository"])

    def test_named_directory_is_missing(self):
        self.edit('AGENTS.md', 'the tests are in `tests/`', 'the tools are in `tests/tools/`')
        self.assertEqual(self.problems(), [
            "AGENTS.md: names `tests/tools/`, which is not in the repository"])

    def test_named_workflow_is_missing(self):
        self.untrack('.github/workflows/alpha-test.yml')
        self.assertEqual(self.problems(), [
            "AGENTS.md: names `alpha-test.yml`, which is neither a workflow nor a file beside the document"])

    def test_named_yml_file_beside_the_document(self):
        self.write('docs/RELEASING.md', 'The manifest is `manifest.yml`.\n')
        self.assertEqual(self.problems(), [
            "docs/RELEASING.md: names `manifest.yml`, which is neither a workflow nor a file beside the document"])
        self.write('docs/manifest.yml', '')
        self.assertEqual(self.problems(), [])

    def test_link_is_broken(self):
        self.edit('docs/design/README.md', '](../../AGENTS.md#rules)', '](../AGENTS.md#rules)')
        self.assertEqual(self.problems(), [
            "docs/design/README.md: links to ../AGENTS.md, which is not in the repository"])

    def test_link_out_of_the_repository(self):
        self.edit('docs/design/README.md', '](../../AGENTS.md#rules)', '](../../../AGENTS.md)')
        self.assertEqual(self.problems(), [
            "docs/design/README.md: links to ../../../AGENTS.md, which is not in the repository"])

    def test_link_from_the_root_is_broken(self):
        self.edit('docs/design/README.md', '](/docs/RELEASING.md "the procedure")', '](/RELEASING.md "the procedure")')
        self.assertEqual(self.problems(), [
            "docs/design/README.md: links to /RELEASING.md, which is not in the repository"])

    def test_image_is_missing(self):
        self.write('docs/RELEASING.md', 'Release. ![the dialog](img/dialog%20box.png)\n')
        self.assertEqual(self.problems(), [
            "docs/RELEASING.md: links to img/dialog box.png, which is not in the repository"])
        self.write('docs/img/dialog box.png', '')
        self.assertEqual(self.problems(), [])

    def test_new_document_is_read(self):
        self.write('tools/README.md', 'Run `tests/beta/run.sh`.\n')
        self.assertEqual(self.problems(), [
            "tools/README.md: names `tests/beta/run.sh`, which is not in the repository"])

    def test_dated_document_is_not_read(self):
        self.write('docs/2026-03-04-report.md', 'It measured `tests/removed/`.\n')
        self.assertEqual(self.problems(), [])

    def test_document_in_not_read_is_gone(self):
        self.untrack('docs/AUDIT.md')
        self.assertEqual(self.problems(), [
            "tests/docs/check_docs.py: NOT_READ names docs/AUDIT.md, which is not in the repository;"
            " remove the entry"])

    def test_exception_for_a_document_that_is_not_read(self):
        self.untrack('AGENTS.md')
        self.edit('docs/design/README.md', '[Rules](../../AGENTS.md#rules), ', '')
        self.assertEqual(self.problems(), [
            "tests/docs/check_docs.py: NOT_IN_REPO names AGENTS.md, which the check does not read;"
            " remove the entry"])

    def test_exception_is_stale_when_the_path_exists(self):
        self.write('docs/elsewhere/x.md', '')
        self.assertEqual(self.problems(), [
            "tests/docs/check_docs.py: NOT_IN_REPO excuses `docs/elsewhere/` in AGENTS.md,"
            " but it is in the repository; remove the exception"])

    def test_exception_is_stale_when_the_document_drops_the_path(self):
        self.edit('AGENTS.md', '`docs/elsewhere/`', 'another place')
        self.assertEqual(self.problems(), [
            "tests/docs/check_docs.py: NOT_IN_REPO excuses `docs/elsewhere/` in AGENTS.md,"
            " which no longer names it; remove the exception"])

    def test_design_without_a_row(self):
        self.write('docs/design/2026-02-03-two-design.md', '')
        self.assertEqual(self.problems(), [
            "docs/design/README.md: has no row that links 2026-02-03-two-design.md"])

    def test_row_with_a_dotted_link(self):
        self.edit('docs/design/README.md', '](2026-01-02-one-design.md)', '](./2026-01-02-one-design.md)')
        self.assertEqual(self.problems(), [])

    def test_row_with_a_link_from_the_root(self):
        self.edit('docs/design/README.md', '](2026-01-02-one-design.md)', '](/docs/design/2026-01-02-one-design.md)')
        self.assertEqual(self.problems(), [])

    def test_design_with_another_name(self):
        self.write('docs/design/two.md', '')
        self.assertEqual(self.problems(), [
            "docs/design/two.md: a design is named YYYY-MM-DD-<topic>-design.md"
            " and its plan YYYY-MM-DD-<topic>-plan.md"])

    def test_plan_beside_its_design_needs_no_row(self):
        self.write('docs/design/2026-01-02-one-plan.md', '')
        self.assertEqual(self.problems(), [])

    def test_plan_without_its_design(self):
        self.write('docs/design/2026-02-03-two-plan.md', '')
        self.assertEqual(self.problems(), [
            "docs/design/2026-02-03-two-plan.md: has no design beside it; expected 2026-02-03-two-design.md"])

    def test_claude_md_with_rules_of_its_own(self):
        self.write('CLAUDE.md', '@AGENTS.md\n\nAlways answer in verse.\n')
        self.assertEqual(self.problems(), [
            "CLAUDE.md: holds more than the line @AGENTS.md; the rules go in AGENTS.md"])

    def test_raw_capture_is_tracked(self):
        self.write('tools/g1-bench/runs/s1/gtkg.g1b', '')
        self.write('docs/G1Trace.old.bin', '')
        self.assertEqual(self.problems(), [
            "docs/G1Trace.old.bin: a raw trace or capture is tracked; they are never committed",
            "tools/g1-bench/runs/s1/gtkg.g1b: a raw trace or capture is tracked; they are never committed"])


if __name__ == '__main__':
    unittest.main()
