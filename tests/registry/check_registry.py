"""Checks that every test suite of the fork is registered everywhere it must be.

Usage, from the repository root: python3 -I tests/registry/check_registry.py

A suite is registered in up to four places: tests/run.sh (its name in TESTS and
its function test_<name>), a workflow of its own (.github/workflows/<name>-test.yml),
.github/workflows/all-tests.yml, and tests/README.md. Each problem is printed as
"<file to fix>: <what is missing or stale>", and the exit code is 1 if there is one.
"""
import os
import re
import sys

WORKFLOWS = '.github/workflows'

# Tests that no test workflow runs, and the workflow step that runs them instead.
RUN_ELSEWHERE = {
    'encoding': ('msbuild.yml', 'tests/encoding/check-cp1252.py'),
}

# Workflows that run a tests/run.sh test but leave tests/run.sh out of their paths:,
# so that a change to the script does not start them.
NO_RUN_SH_IN_PATHS = {
    'packaging-test.yml',  # its other jobs install a published release
}


def read(root, path):
    with open(os.path.join(root, path), encoding='utf-8') as f:
        return f.read()


def read_code(root, path):
    """A script or workflow without its comments: a commented-out line registers nothing."""
    text = re.sub(r'^\s*#.*$', '', read(root, path), flags=re.M)
    return re.sub(r'[ \t]+#.*$', '', text, flags=re.M)


def suite(wf):
    return wf[:-len('-test.yml')]


def run_sh_tests(text):
    """The names in TESTS=( ... ), and the names of the test_<name> functions."""
    block = re.search(r'^TESTS=\((.*?)^\)', text, re.M | re.S)
    names = block.group(1).split() if block else []
    functions = re.findall(r'^test_([a-z0-9-]+)\s*\(\)', text, re.M)
    return names, functions


def lists_path(text, path):
    pattern = r'^\s*-\s*[\'"]?' + re.escape(path) + r'[\'"]?\s*$'
    return re.search(pattern, text, re.M) is not None


def is_callable(text):
    return (re.search(r'^\s*workflow_call\s*:', text, re.M) is not None
            or re.search(r'^\s*on\s*:\s*\[[^\]]*\bworkflow_call\b', text, re.M) is not None)


def readme_rows(text):
    """The cells of each markdown table row of the README."""
    rows = []
    for line in text.splitlines():
        if line.startswith('|'):
            rows.append([cell.strip() for cell in line.strip().strip('|').split('|')])
    return rows


def backticked(cell):
    return re.findall(r'`([^`]+)`', cell)


def check(root):
    problems = []
    run_sh = read_code(root, 'tests/run.sh')
    rows = readme_rows(read(root, 'tests/README.md'))
    names, functions = run_sh_tests(run_sh)

    for name in names:
        if name not in functions:
            problems.append(f"tests/run.sh: test '{name}' is in TESTS but has no function test_{name}")
    for name in functions:
        if name not in names:
            problems.append(f"tests/run.sh: function test_{name} has no entry in TESTS")

    workflows = sorted(f for f in os.listdir(os.path.join(root, WORKFLOWS)) if f.endswith('-test.yml'))
    code = {f: read_code(root, f'{WORKFLOWS}/{f}')
            for f in os.listdir(os.path.join(root, WORKFLOWS)) if f.endswith(('.yml', '.yaml'))}
    run_by = {}
    for wf in workflows:
        text = code[wf]
        ran = [n for n in re.findall(r'tests/run\.sh[ \t]+([a-z0-9][a-z0-9-]*)', text) if n != 'all']
        for name in ran:
            run_by.setdefault(name, wf)
            if name not in names:
                problems.append(f"{WORKFLOWS}/{wf}: runs `tests/run.sh {name}`,"
                                f" but '{name}' is not in TESTS of tests/run.sh")
        if ran:
            listed = f'{WORKFLOWS}/{wf}'
            if not lists_path(text, listed):
                problems.append(f"{listed}: its paths: do not list {listed} (test '{suite(wf)}')")
            if wf in NO_RUN_SH_IN_PATHS:
                if lists_path(text, 'tests/run.sh'):
                    problems.append(f"tests/registry/check_registry.py: NO_RUN_SH_IN_PATHS excuses {wf},"
                                    " but its paths: now list tests/run.sh; remove the exception")
            elif not lists_path(text, 'tests/run.sh'):
                problems.append(f"{listed}: its paths: do not list tests/run.sh (test '{suite(wf)}')")
        elif not is_callable(text):
            problems.append(f"{WORKFLOWS}/{wf}: runs no `tests/run.sh` test and has no workflow_call,"
                            " so neither a pull request nor all-tests.yml runs a registered suite through it")

    for name in names:
        if name in RUN_ELSEWHERE:
            wf, command = RUN_ELSEWHERE[name]
            if name in run_by:
                problems.append(f"tests/registry/check_registry.py: RUN_ELSEWHERE excuses test '{name}',"
                                f" but {run_by[name]} now runs `tests/run.sh {name}`; remove the exception")
            elif wf not in code or command not in code[wf]:
                problems.append(f"tests/run.sh: test '{name}' is excused from a test workflow because {wf}"
                                f" runs {command}, but {wf} no longer runs it")
        elif name not in run_by:
            problems.append(f"tests/run.sh: test '{name}' has no workflow that runs `tests/run.sh {name}`;"
                            f" add {WORKFLOWS}/{name}-test.yml")

    all_tests = code.get('all-tests.yml', '')
    if not re.search(r'tests/run\.sh\s+all\b', all_tests):
        problems.append(f"{WORKFLOWS}/all-tests.yml: does not run `tests/run.sh all`")
    called = re.findall(r'uses:\s*[\'"]?\./\.github/workflows/([\w.-]+)', all_tests)
    for wf in called:
        if wf not in code or not is_callable(code[wf]):
            problems.append(f"{WORKFLOWS}/all-tests.yml: calls {wf}, which does not exist or has no workflow_call")
    for wf in workflows:
        if wf not in called and is_callable(code[wf]):
            problems.append(f"{WORKFLOWS}/all-tests.yml: does not call {wf}, the Windows test workflow"
                            f" of suite '{suite(wf)}'; add a job with uses: ./{WORKFLOWS}/{wf}")

    for name in names:
        if not any(row and row[0] == f'`{name}`' for row in rows):
            problems.append(f"tests/README.md: no table row starts with test '{name}'")
    for wf in workflows:
        if not any(wf in backticked(cell) for row in rows for cell in row):
            problems.append(f"tests/README.md: no table row lists workflow {wf} (suite '{suite(wf)}')")
    readme = read(root, 'tests/README.md')
    for wf in sorted(set(re.findall(r'`([a-z0-9-]+-test\.yml)`', readme))):
        if wf not in workflows:
            problems.append(f"tests/README.md: names workflow {wf}, which does not exist")

    referenced = run_sh + '\n'.join(code.values())
    tests_dir = os.path.join(root, 'tests')
    for d in sorted(os.listdir(tests_dir)):
        if os.path.isdir(os.path.join(tests_dir, d)) and f'tests/{d}/' not in referenced:
            problems.append(f"tests/: directory tests/{d}/ is used by no test (add it to tests/run.sh or to its workflow)"
                            " and no workflow")

    return sorted(problems)


if __name__ == '__main__':
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
    found = check(root)
    for problem in found:
        print(problem)
    sys.exit(1 if found else 0)
