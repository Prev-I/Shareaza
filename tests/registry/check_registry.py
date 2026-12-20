"""Checks that every test suite of the fork is registered everywhere it must be.

Usage, from the repository root: python3 -I tests/registry/check_registry.py

A suite is registered in up to four places: tests/run.sh (its name in TESTS and
its function test_<name>), a workflow of its own (.github/workflows/<name>-test.yml),
.github/workflows/all-tests.yml, and tests/README.md. A test workflow starts on
pushes to main only, and a change to a file it must list starts each of its
pull_request and push triggers. Each
problem is printed as "<file to fix>: <what is missing or stale>", and the exit
code is 1 if there is one.
"""
import os
import re
import sys

WORKFLOWS = '.github/workflows'
TRAP = 'tests/common/minmax_trap.h'
TRIGGERS = ('pull_request', 'push')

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


def run_sh_trap_tests(text):
    """The tests whose function builds with the trap header: `cxx <standard> trap ...`.

    Reads a function as tests/run.sh writes them: on one line, or closed by a } in the first column.
    """
    found = []
    lines = text.splitlines()
    for i, line in enumerate(lines):
        start = re.match(r'^test_([a-z0-9-]+)\s*\(\)\s*\{(.*)$', line)
        if not start:
            continue
        body = [start.group(2)]
        if not start.group(2).rstrip().endswith('}'):
            for later in lines[i + 1:]:
                if later.startswith('}'):
                    break
                body.append(later)
        if re.search(r'\bcxx\s+\S+\s+trap\b', '\n'.join(body)):
            found.append(start.group(1))
    return found


def unquoted(value):
    return value.strip().strip('\'"')


def triggers(text):
    """The events of a workflow's on: block, each with its lists, such as branches and paths.

    Reads the block by indentation, which is enough for the two shapes the workflows use:
    a mapping of events, or `on: [push, workflow_call]`.
    """
    lines = text.splitlines()
    for i, line in enumerate(lines):
        head = re.match(r'^[\'"]?on[\'"]?\s*:\s*(.*)$', line)
        if head:
            break
    else:
        return {}
    inline = head.group(1).strip()
    if inline:
        return {unquoted(e): {} for e in inline.strip('[]').split(',') if e.strip()}
    events = {}
    event = key = event_indent = key_indent = None
    for line in lines[i + 1:]:
        if not line.strip():
            continue
        indent = len(line) - len(line.lstrip(' '))
        if indent == 0:
            break
        body = line.strip()
        if event_indent is None:
            event_indent = indent
        if body.startswith('-'):
            if key is not None:
                events[event][key].append(unquoted(body[1:]))
        elif indent == event_indent:
            event, key, key_indent = unquoted(body.split(':', 1)[0]), None, None
            events[event] = {}
        elif key_indent is None or indent == key_indent:
            key_indent = indent
            name, _, value = body.partition(':')
            key, value = unquoted(name), value.strip()
            if value.startswith('['):
                events[event][key] = [unquoted(v) for v in value.strip('[]').split(',') if v.strip()]
            else:
                events[event][key] = [unquoted(value)] if value else []
        else:
            key = None
    return events


def covers(trigger, path):
    """Whether a change to the path starts the trigger: it has no path filter, or lists the path."""
    if 'paths' not in trigger:
        return 'paths-ignore' not in trigger
    return path in trigger['paths']


def path_problems(wf, on, path):
    """A problem for each of the pull_request and push triggers that a change to the path does not start."""
    listed = f'{WORKFLOWS}/{wf}'
    present = [e for e in TRIGGERS if e in on]
    missing = [e for e in present if not covers(on[e], path)]
    if missing and missing == present:
        return [f"{listed}: its paths: do not list {path} (test '{suite(wf)}')"]
    return [f"{listed}: its {event} paths: do not list {path} (test '{suite(wf)}')" for event in missing]


def push_problem(wf, on):
    """A test workflow starts on pushes to main only."""
    push = on.get('push')
    filters = ('branches', 'branches-ignore', 'tags', 'tags-ignore')
    if push is None or {k: push[k] for k in filters if k in push} == {'branches': ['main']}:
        return []
    has = '; '.join(f"{k}: {', '.join(push[k])}" for k in filters if k in push)
    names = f"has {has}" if has else "names no branch"
    return [f"{WORKFLOWS}/{wf}: its push trigger {names}; a test workflow starts on pushes to main only"]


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
    trap_tests = run_sh_trap_tests(run_sh)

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
        on = triggers(text)
        problems.extend(push_problem(wf, on))
        if ran:
            if not any(e in on for e in TRIGGERS):
                problems.append(f"{WORKFLOWS}/{wf}: has neither a pull_request nor a push trigger,"
                                f" so no change starts it (test '{suite(wf)}')")
            problems.extend(path_problems(wf, on, f'{WORKFLOWS}/{wf}'))
            if wf in NO_RUN_SH_IN_PATHS:
                if any(covers(on[e], 'tests/run.sh') for e in TRIGGERS if e in on):
                    problems.append(f"tests/registry/check_registry.py: NO_RUN_SH_IN_PATHS excuses {wf},"
                                    " but its paths: now list tests/run.sh; remove the exception")
            else:
                problems.extend(path_problems(wf, on, 'tests/run.sh'))
            if any(name in trap_tests for name in ran):
                problems.extend(path_problems(wf, on, TRAP))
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

    in_readme = {wf for row in rows for cell in row for wf in backticked(cell)}
    for name in names:
        own = [row for row in rows if row and row[0] == f'`{name}`']
        if not own:
            problems.append(f"tests/README.md: no table row starts with test '{name}'")
        elif (run_by.get(name) in in_readme
              and not any(run_by[name] in backticked(cell) for row in own for cell in row)):
            problems.append(f"tests/README.md: the row of test '{name}' does not name {run_by[name]},"
                            " the workflow that runs it")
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
