"""Tests for check_registry.py, on a small repository tree built for each test."""
import os
import shutil
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_registry  # noqa: E402

RUN_SH = """#!/usr/bin/env bash
TESTS=(
	alpha beta
	encoding
)
test_alpha() { true; }
test_beta()  { bash tests/beta/x.sh; }
test_encoding() { python3 -I tests/encoding/check-cp1252.py x.rc; }
# tests/common/ holds shared headers.
"""


def linux_workflow(name):
    return f"""name: {name} test
on:
    pull_request:
      paths:
        - tests/{name}/**
        - tests/run.sh
        - .github/workflows/{name}-test.yml
jobs:
    t:
        steps:
        -   run: bash tests/run.sh {name}
"""


WIN_WORKFLOW = """name: Win test
on:
  workflow_dispatch:
  workflow_call:
  pull_request:
    paths:
      - 'tests/win/**'
jobs:
  t:
    runs-on: windows-2022
"""

ALL_TESTS = """name: All tests
on:
    workflow_dispatch:
jobs:
    linux:
        steps:
        -   run: bash tests/run.sh all
    win:
        uses: ./.github/workflows/win-test.yml
"""

MSBUILD = """name: Build
jobs:
  b:
    steps:
    - run: python tests/encoding/check-cp1252.py x.rc
"""

README = """# Tests
| Name | Workflow |
|---|---|
| `alpha` | `alpha-test.yml` |
| `beta` | `beta-test.yml` |

Prose may mention `gamma`, `packaging` and `tests/orphan/`.

| Name | Location |
|---|---|
| `encoding` | `tests/encoding/` |

| Location | Workflow |
|---|---|
| `tests/win/Win.vcxproj` | `win-test.yml` |
"""


class RegistryTest(unittest.TestCase):
    def setUp(self):
        self.root = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.root)
        self.write('tests/run.sh', RUN_SH)
        self.write('tests/README.md', README)
        self.write('.github/workflows/alpha-test.yml', linux_workflow('alpha'))
        self.write('.github/workflows/beta-test.yml', linux_workflow('beta'))
        self.write('.github/workflows/win-test.yml', WIN_WORKFLOW)
        self.write('.github/workflows/all-tests.yml', ALL_TESTS)
        self.write('.github/workflows/msbuild.yml', MSBUILD)
        for d in ('alpha', 'beta', 'encoding', 'win'):
            self.write(f'tests/{d}/.keep', '')

    def write(self, path, text):
        full = os.path.join(self.root, path)
        os.makedirs(os.path.dirname(full), exist_ok=True)
        with open(full, 'w', newline='\n') as f:
            f.write(text)

    def edit(self, path, old, new):
        full = os.path.join(self.root, path)
        with open(full) as f:
            text = f.read()
        self.assertIn(old, text, path)
        self.write(path, text.replace(old, new, 1))

    def remove(self, path):
        os.remove(os.path.join(self.root, path))

    def problems(self):
        return check_registry.check(self.root)

    def test_complete_tree_has_no_problem(self):
        self.assertEqual(self.problems(), [])

    def test_test_without_function(self):
        self.edit('tests/run.sh', 'test_beta()  { bash tests/beta/x.sh; }\n', '')
        self.assertEqual(self.problems(), [
            "tests/run.sh: test 'beta' is in TESTS but has no function test_beta"])

    def test_function_without_test(self):
        self.edit('tests/run.sh', '\talpha beta\n', '\talpha\n')
        self.assertIn("tests/run.sh: function test_beta has no entry in TESTS", self.problems())

    def test_test_without_workflow(self):
        self.remove('.github/workflows/beta-test.yml')
        self.assertEqual(self.problems(), [
            "tests/README.md: names workflow beta-test.yml, which does not exist",
            "tests/run.sh: test 'beta' has no workflow that runs `tests/run.sh beta`;"
            " add .github/workflows/beta-test.yml"])

    def test_workflow_runs_unknown_test(self):
        self.write('.github/workflows/gamma-test.yml', linux_workflow('gamma'))
        self.edit('tests/README.md', '| `beta` |', '| `gamma` | `gamma-test.yml` |\n| `beta` |')
        self.write('tests/gamma/.keep', '')
        self.assertEqual(self.problems(), [
            ".github/workflows/gamma-test.yml: runs `tests/run.sh gamma`,"
            " but 'gamma' is not in TESTS of tests/run.sh"])

    def test_workflow_paths_miss_run_sh(self):
        self.edit('.github/workflows/alpha-test.yml', '        - tests/run.sh\n', '')
        self.assertEqual(self.problems(), [
            ".github/workflows/alpha-test.yml: its paths: do not list tests/run.sh (test 'alpha')"])

    def test_workflow_paths_miss_itself(self):
        self.edit('.github/workflows/alpha-test.yml', '        - .github/workflows/alpha-test.yml\n', '')
        self.assertEqual(self.problems(), [
            ".github/workflows/alpha-test.yml: its paths: do not list"
            " .github/workflows/alpha-test.yml (test 'alpha')"])

    def test_callable_workflow_not_called(self):
        self.edit('.github/workflows/all-tests.yml',
                  '    win:\n        uses: ./.github/workflows/win-test.yml\n', '')
        self.assertEqual(self.problems(), [
            ".github/workflows/all-tests.yml: does not call win-test.yml,"
            " the Windows test workflow of suite 'win'; add a job with uses: ./.github/workflows/win-test.yml"])

    def test_all_tests_calls_missing_workflow(self):
        self.edit('.github/workflows/all-tests.yml', 'win-test.yml', 'gone-test.yml')
        problems = self.problems()
        self.assertIn(".github/workflows/all-tests.yml: calls gone-test.yml,"
                      " which does not exist or has no workflow_call", problems)

    def test_all_tests_without_run_all(self):
        self.edit('.github/workflows/all-tests.yml', 'bash tests/run.sh all', 'echo')
        self.assertEqual(self.problems(), [
            ".github/workflows/all-tests.yml: does not run `tests/run.sh all`"])

    def test_test_missing_from_readme(self):
        self.edit('tests/README.md', '| `beta` | `beta-test.yml` |\n', '')
        self.assertEqual(self.problems(), [
            "tests/README.md: no table row lists workflow beta-test.yml (suite 'beta')",
            "tests/README.md: no table row starts with test 'beta'"])

    def test_directory_without_suite(self):
        self.write('tests/orphan/test_orphan.cpp', '')
        self.assertEqual(self.problems(), [
            "tests/: directory tests/orphan/ is used by no test (add it to tests/run.sh or to its workflow)"
            " and no workflow"])

    def test_workflow_neither_run_sh_nor_callable(self):
        self.write('.github/workflows/lost-test.yml', 'name: Lost\non:\n  pull_request:\njobs: {}\n')
        self.edit('tests/README.md', '| `tests/win/Win.vcxproj`', '| `tests/lost/`  | `lost-test.yml` |\n| `tests/win/Win.vcxproj`')
        self.assertEqual(self.problems(), [
            ".github/workflows/lost-test.yml: runs no `tests/run.sh` test and has no workflow_call,"
            " so neither a pull request nor all-tests.yml runs a registered suite through it"])

    def test_exception_must_stay_true(self):
        self.edit('.github/workflows/msbuild.yml', 'tests/encoding/check-cp1252.py', 'other.py')
        self.assertEqual(self.problems(), [
            "tests/run.sh: test 'encoding' is excused from a test workflow because msbuild.yml"
            " runs tests/encoding/check-cp1252.py, but msbuild.yml no longer runs it"])


    def test_row_removed_while_name_stays_in_prose(self):
        self.edit('tests/README.md', '| `beta` | `beta-test.yml` |\n', '')
        self.edit('tests/README.md', 'Prose may mention', 'Prose may mention `beta`, `beta-test.yml`,')
        self.assertEqual(self.problems(), [
            "tests/README.md: no table row lists workflow beta-test.yml (suite 'beta')",
            "tests/README.md: no table row starts with test 'beta'"])

    def test_workflow_name_inside_longer_name_is_not_listed(self):
        self.edit('tests/README.md', '| `beta` | `beta-test.yml` |', '| `beta` | `query-beta-test.yml` |')
        self.assertIn("tests/README.md: no table row lists workflow beta-test.yml (suite 'beta')",
                      self.problems())

    def test_readme_workflow_without_backticks_is_not_listed(self):
        self.edit('tests/README.md', '| `beta` | `beta-test.yml` |', '| `beta` | beta-test.yml |')
        self.assertEqual(self.problems(), [
            "tests/README.md: no table row lists workflow beta-test.yml (suite 'beta')"])

    def test_encoding_exception_is_stale_when_a_workflow_runs_it(self):
        self.write('.github/workflows/encoding-test.yml', linux_workflow('encoding'))
        self.edit('tests/README.md', '| `encoding` | `tests/encoding/` |',
                  '| `encoding` | `encoding-test.yml` |')
        self.assertEqual(self.problems(), [
            "tests/registry/check_registry.py: RUN_ELSEWHERE excuses test 'encoding',"
            " but encoding-test.yml now runs `tests/run.sh encoding`; remove the exception"])

    def test_packaging_exception_is_stale_when_run_sh_is_listed(self):
        self.write('.github/workflows/packaging-test.yml', linux_workflow('packaging'))
        self.edit('tests/run.sh', '\talpha beta\n', '\talpha beta packaging\n')
        self.edit('tests/run.sh', 'test_beta()', 'test_packaging() { true; }\ntest_beta()')
        self.edit('tests/README.md', '| `beta` |', '| `packaging` | `packaging-test.yml` |\n| `beta` |')
        self.write('tests/packaging/.keep', '')
        self.assertEqual(self.problems(), [
            "tests/registry/check_registry.py: NO_RUN_SH_IN_PATHS excuses packaging-test.yml,"
            " but its paths: now list tests/run.sh; remove the exception"])

    def test_packaging_workflow_must_still_list_itself(self):
        self.write('.github/workflows/packaging-test.yml',
                   linux_workflow('packaging').replace('        - tests/run.sh\n', '')
                   .replace('        - .github/workflows/packaging-test.yml\n', ''))
        self.edit('tests/run.sh', '\talpha beta\n', '\talpha beta packaging\n')
        self.edit('tests/run.sh', 'test_beta()', 'test_packaging() { true; }\ntest_beta()')
        self.edit('tests/README.md', '| `beta` |', '| `packaging` | `packaging-test.yml` |\n| `beta` |')
        self.write('tests/packaging/.keep', '')
        self.assertEqual(self.problems(), [
            ".github/workflows/packaging-test.yml: its paths: do not list"
            " .github/workflows/packaging-test.yml (test 'packaging')"])

    def test_commented_out_call_is_not_a_registration(self):
        self.write('.github/workflows/all-tests.yml', ALL_TESTS.replace(
            '    win:\n        uses: ./.github/workflows/win-test.yml\n',
            '    # win:\n    #     uses: ./.github/workflows/win-test.yml\n'))
        self.assertEqual(self.problems(), [
            ".github/workflows/all-tests.yml: does not call win-test.yml,"
            " the Windows test workflow of suite 'win'; add a job with uses: ./.github/workflows/win-test.yml"])

    def test_commented_out_path_and_run_are_not_registrations(self):
        self.edit('.github/workflows/alpha-test.yml', '        - tests/run.sh\n', '        # - tests/run.sh\n')
        self.edit('.github/workflows/beta-test.yml', 'run: bash tests/run.sh beta',
                  'run: echo   # bash tests/run.sh beta')
        problems = self.problems()
        self.assertIn(".github/workflows/alpha-test.yml: its paths: do not list tests/run.sh (test 'alpha')",
                      problems)
        self.assertIn("tests/run.sh: test 'beta' has no workflow that runs `tests/run.sh beta`;"
                      " add .github/workflows/beta-test.yml", problems)

    def test_commented_out_test_function_is_not_a_function(self):
        self.edit('tests/run.sh', 'test_beta()  { bash tests/beta/x.sh; }', '# test_beta()  { bash tests/beta/x.sh; }')
        self.assertEqual(self.problems(), [
            "tests/run.sh: test 'beta' is in TESTS but has no function test_beta"])

    def test_quoted_uses_and_flow_style_workflow_call(self):
        self.write('.github/workflows/all-tests.yml',
                   ALL_TESTS.replace('uses: ./.github', "uses: './.github").replace('win-test.yml', "win-test.yml'"))
        self.write('.github/workflows/win-test.yml',
                   "name: Win test\non: [ workflow_dispatch, workflow_call ]\njobs:\n  t:\n"
                   "    steps:\n    - run: ls tests/win/\n")
        self.assertEqual(self.problems(), [])

    def test_directory_named_only_in_readme(self):
        self.write('tests/orphan/test_orphan.cpp', '')
        self.edit('tests/README.md', 'Prose may mention', 'Prose may mention `tests/orphan/`,')
        self.assertEqual(self.problems(), [
            "tests/: directory tests/orphan/ is used by no test (add it to tests/run.sh or to its workflow)"
            " and no workflow"])

    def test_both_triggers_complete(self):
        self.write('.github/workflows/alpha-test.yml', both_triggers('alpha'))
        self.assertEqual(self.problems(), [])

    def test_push_trigger_for_another_branch(self):
        self.write('.github/workflows/alpha-test.yml',
                   both_triggers('alpha', push_branches="        - main\n        - 'prev-i/alpha-*'\n"))
        self.assertEqual(self.problems(), [
            ".github/workflows/alpha-test.yml: its push trigger has branches: main, prev-i/alpha-*;"
            " a test workflow starts on pushes to main only"])

    def test_push_trigger_for_tags_too(self):
        self.write('.github/workflows/alpha-test.yml',
                   both_triggers('alpha', push_branches="        - main\n      tags:\n        - 'v*'\n"))
        self.assertEqual(self.problems(), [
            ".github/workflows/alpha-test.yml: its push trigger has branches: main; tags: v*;"
            " a test workflow starts on pushes to main only"])

    def test_push_trigger_without_branches(self):
        self.write('.github/workflows/alpha-test.yml',
                   both_triggers('alpha').replace("      branches:\n        - main\n", ''))
        self.assertEqual(self.problems(), [
            ".github/workflows/alpha-test.yml: its push trigger names no branch;"
            " a test workflow starts on pushes to main only"])

    def test_windows_workflow_push_trigger_for_another_branch(self):
        self.edit('.github/workflows/win-test.yml', '  pull_request:',
                  "  push:\n    branches:\n      - 'prev-i/win-*'\n  pull_request:")
        self.assertEqual(self.problems(), [
            ".github/workflows/win-test.yml: its push trigger has branches: prev-i/win-*;"
            " a test workflow starts on pushes to main only"])

    def test_path_listed_under_one_trigger_only(self):
        self.write('.github/workflows/alpha-test.yml', both_triggers(
            'alpha', push_paths="        - tests/alpha/**\n        - .github/workflows/alpha-test.yml\n"))
        self.assertEqual(self.problems(), [
            ".github/workflows/alpha-test.yml: its push paths: do not list tests/run.sh (test 'alpha')"])

    def test_workflow_itself_listed_under_one_trigger_only(self):
        self.write('.github/workflows/alpha-test.yml', both_triggers(
            'alpha', push_paths="        - tests/alpha/**\n        - tests/run.sh\n"))
        self.assertEqual(self.problems(), [
            ".github/workflows/alpha-test.yml: its push paths: do not list"
            " .github/workflows/alpha-test.yml (test 'alpha')"])

    def test_trigger_without_a_path_filter_starts_on_every_change(self):
        text = both_triggers('alpha')
        start = text.index('      paths:\n', text.index('    push:'))
        self.write('.github/workflows/alpha-test.yml', text[:start] + text[text.index('jobs:'):])
        self.assertEqual(self.problems(), [])

    def test_trigger_with_ignored_paths_only(self):
        self.edit('.github/workflows/alpha-test.yml',
                  "      paths:\n        - tests/alpha/**\n        - tests/run.sh\n"
                  "        - .github/workflows/alpha-test.yml\n",
                  "      paths-ignore:\n        - docs/**\n")
        self.edit('.github/workflows/alpha-test.yml', 'run: bash tests/run.sh alpha',
                  'run: ls tests/alpha/ && bash tests/run.sh alpha')
        self.assertEqual(self.problems(), [
            ".github/workflows/alpha-test.yml: its paths: do not list"
            " .github/workflows/alpha-test.yml (test 'alpha')",
            ".github/workflows/alpha-test.yml: its paths: do not list tests/run.sh (test 'alpha')"])

    def test_workflow_with_neither_trigger(self):
        self.write('.github/workflows/alpha-test.yml',
                   "name: alpha test\non:\n    workflow_dispatch:\njobs:\n    t:\n        steps:\n"
                   "        -   run: ls tests/alpha/ && bash tests/run.sh alpha\n")
        self.assertEqual(self.problems(), [
            ".github/workflows/alpha-test.yml: has neither a pull_request nor a push trigger,"
            " so no change starts it (test 'alpha')"])

    def test_packaging_exception_is_stale_when_the_path_filter_is_dropped(self):
        self.write('.github/workflows/packaging-test.yml',
                   "name: packaging test\non:\n    pull_request:\njobs:\n    t:\n        steps:\n"
                   "        -   run: ls tests/packaging/ && bash tests/run.sh packaging\n")
        self.edit('tests/run.sh', '\talpha beta\n', '\talpha beta packaging\n')
        self.edit('tests/run.sh', 'test_beta()', 'test_packaging() { true; }\ntest_beta()')
        self.edit('tests/README.md', '| `beta` |', '| `packaging` | `packaging-test.yml` |\n| `beta` |')
        self.write('tests/packaging/.keep', '')
        self.assertEqual(self.problems(), [
            "tests/registry/check_registry.py: NO_RUN_SH_IN_PATHS excuses packaging-test.yml,"
            " but its paths: now list tests/run.sh; remove the exception"])

    def test_path_in_a_step_is_not_a_listed_path(self):
        self.edit('.github/workflows/alpha-test.yml', '        - tests/run.sh\n', '')
        self.edit('.github/workflows/alpha-test.yml', '        steps:\n',
                  '        steps:\n        - tests/run.sh\n')
        self.assertEqual(self.problems(), [
            ".github/workflows/alpha-test.yml: its paths: do not list tests/run.sh (test 'alpha')"])

    def use_trap(self, function):
        self.edit('tests/run.sh', 'test_alpha() { true; }\n', function)

    def test_trap_test_whose_workflow_lists_the_header(self):
        self.use_trap('test_alpha() { cxx c++14 trap tests/alpha/test_alpha.cpp; }\n')
        self.edit('.github/workflows/alpha-test.yml', '        - tests/run.sh\n',
                  '        - tests/run.sh\n        - tests/common/minmax_trap.h\n')
        self.assertEqual(self.problems(), [])

    def test_trap_test_whose_workflow_omits_the_header(self):
        self.use_trap('test_alpha() { cxx c++14 trap tests/alpha/test_alpha.cpp; }\n')
        self.assertEqual(self.problems(), [
            ".github/workflows/alpha-test.yml: its paths: do not list tests/common/minmax_trap.h (test 'alpha')"])

    def test_trap_header_listed_under_one_trigger_only(self):
        self.use_trap('test_alpha() { cxx c++14 trap tests/alpha/test_alpha.cpp; }\n')
        paths = "        - tests/alpha/**\n        - tests/run.sh\n        - .github/workflows/alpha-test.yml\n"
        text = both_triggers('alpha', push_paths=paths)
        self.write('.github/workflows/alpha-test.yml',
                   text.replace(paths, paths + "        - tests/common/minmax_trap.h\n", 1))
        self.assertEqual(self.problems(), [
            ".github/workflows/alpha-test.yml: its push paths: do not list tests/common/minmax_trap.h (test 'alpha')"])

    def test_trap_in_a_function_of_several_lines(self):
        self.use_trap('test_alpha() {\n\tlocal f\n\tfor f in tests/alpha/test_*.cpp; do\n'
                      '\t\tcxx c++14 trap "$f" || return 1\n\tdone\n}\n')
        self.assertEqual(self.problems(), [
            ".github/workflows/alpha-test.yml: its paths: do not list tests/common/minmax_trap.h (test 'alpha')"])

    def test_plain_build_needs_no_trap_header(self):
        self.use_trap('test_alpha() { cxx c++14 plain tests/alpha/test_alpha.cpp; }\n')
        self.assertEqual(self.problems(), [])

    def test_row_names_another_test_s_workflow(self):
        self.edit('tests/README.md', '| `alpha` | `alpha-test.yml` |', '| `alpha` | `beta-test.yml` |')
        self.edit('tests/README.md', '| `beta` | `beta-test.yml` |', '| `beta` | `beta-test.yml`, `alpha-test.yml` |')
        self.assertEqual(self.problems(), [
            "tests/README.md: the row of test 'alpha' does not name alpha-test.yml, the workflow that runs it"])


def both_triggers(name, push_branches="        - main\n", push_paths=None):
    """A workflow with the two triggers the Linux test workflows have."""
    paths = f"        - tests/{name}/**\n        - tests/run.sh\n        - .github/workflows/{name}-test.yml\n"
    return (f"name: {name} test\non:\n    pull_request:\n      paths:\n{paths}"
            f"    push:\n      branches:\n{push_branches}      paths:\n{paths if push_paths is None else push_paths}"
            f"jobs:\n    t:\n        steps:\n        -   run: bash tests/run.sh {name}\n")


class TriggersTest(unittest.TestCase):
    def test_mapping_with_four_space_events(self):
        self.assertEqual(check_registry.triggers(both_triggers('alpha')), {
            'pull_request': {'paths': ['tests/alpha/**', 'tests/run.sh', '.github/workflows/alpha-test.yml']},
            'push': {'branches': ['main'],
                     'paths': ['tests/alpha/**', 'tests/run.sh', '.github/workflows/alpha-test.yml']}})

    def test_mapping_with_two_space_events_quotes_and_nested_keys(self):
        text = ("name: Win\non:\n  workflow_dispatch:\n    inputs:\n      tag:\n        default: ''\n"
                "  workflow_call:\n  push:\n    branches:\n      - main\n      - 'prev-i/x-*'\n"
                "  pull_request:\n    paths:\n      - 'tests/win/**'\n\npermissions:\n  contents: read\n")
        self.assertEqual(check_registry.triggers(text), {
            'workflow_dispatch': {'inputs': []},
            'workflow_call': {},
            'push': {'branches': ['main', 'prev-i/x-*']},
            'pull_request': {'paths': ['tests/win/**']}})

    def test_flow_style(self):
        self.assertEqual(check_registry.triggers("on: [ workflow_dispatch, workflow_call ]\njobs:\n"),
                         {'workflow_dispatch': {}, 'workflow_call': {}})
        self.assertEqual(check_registry.triggers("on:\n  push:\n    branches: [main]\n"),
                         {'push': {'branches': ['main']}})

    def test_no_on_block(self):
        self.assertEqual(check_registry.triggers("name: x\njobs:\n"), {})


if __name__ == '__main__':
    unittest.main()
