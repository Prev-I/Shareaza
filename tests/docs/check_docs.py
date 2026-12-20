"""Checks that the fork's documents agree with the repository.

Usage: python3 -I tests/docs/check_docs.py

It reads the tracked files only (`git ls-files`), and checks that:

- in each Markdown document, a relative link, a path in backticks that starts
  with a top-level directory, and a .yml or .yaml file name in backticks all
  name something that is in the repository. A document whose name starts with
  a date is not read: it describes the repository as it was. Nor is one in
  NOT_READ;
- each file in docs/design/ is named YYYY-MM-DD-<topic>-design.md or -plan.md,
  a plan has its design beside it, and docs/design/README.md links each design;
- CLAUDE.md holds only the import of AGENTS.md;
- no raw trace or capture of the G1 bench is tracked.

Each problem is printed as "<file to fix>: <what is wrong>", and the exit code
is 1 if there is one.
"""
import fnmatch
import os
import re
import subprocess
import sys
import urllib.parse

# Documents that are not read, and why. Every other tracked .md file is read,
# unless its name starts with a date: a design or a report describes the
# repository as it was on that date.
NOT_READ = {
    'docs/SECURITY-AUDIT.md': 'the audit, a record of the code as it was audited',
    'zlibwapi/zlib/README-cmake.md': "bundled with zlib, about zlib's own tree",
}
DATED = re.compile(r'^\d{4}-\d{2}-\d{2}-')

# Paths a document names that are not in the repository, and why. The check
# reports an entry as stale once the document no longer names the path, or the
# path exists.
NOT_IN_REPO = {
    'AGENTS.md': {
        'docs/superpowers/specs/': 'a tool default that the rule overrides',
        'docs/superpowers/plans/': 'a tool default that the rule overrides',
    },
    'docs/ORACLE.md': {
        'Data/Shareaza.log': "a file in the client's user profile",
    },
    'docs/oracle-windows/README.md': {
        'docs/field-test-plan.md': 'a document of another repository',
    },
    'tools/g1-bench/README.md': {
        'tools/g1-bench/runs/': 'a git-ignored directory of local sessions',
    },
}

# AGENTS.md § Protocol code: a raw capture is never committed.
RAW = ('*.g1b', 'G1Trace*.bin', 'tools/g1-bench/runs/*')

DESIGNS = 'docs/design'
DESIGN_NAME = re.compile(r'^(\d{4}-\d{2}-\d{2}-[a-z0-9][a-z0-9-]*)-(design|plan)\.md$')
PATH = re.compile(r'^[\w.@+-]+(/[\w.@+-]+)+/?$')
WORKFLOW = re.compile(r'^[\w.-]+\.ya?ml$')


def directories(tracked):
    found = set()
    for path in tracked:
        while '/' in path:
            path = path.rsplit('/', 1)[0]
            found.add(path)
    return found


def prose(text):
    """A document without its fenced code blocks, which hold commands, not references."""
    return re.sub(r'^[ \t]*(```|~~~).*?^[ \t]*\1', '', text, flags=re.M | re.S)


def links(text):
    """The targets of the inline Markdown links to files, without #anchor or "title".

    A target that starts with / is read from the repository root, as GitHub does.
    """
    targets = re.findall(r'\]\(\s*<?([^)\s>]+)>?(?:\s+"[^"]*")?\s*\)', prose(text))
    files = [urllib.parse.unquote(t.split('#')[0]) for t in targets
             if not re.match(r'[a-zA-Z][a-zA-Z0-9+.-]*:|#', t)]
    return [f for f in files if f]


def resolve(here, target):
    """The repository path a link in directory `here` leads to."""
    if target.startswith('/'):
        return os.path.normpath(target.lstrip('/')).replace(os.sep, '/')
    return os.path.normpath(os.path.join(here, target)).replace(os.sep, '/')


def backticked(text):
    return re.findall(r'`([^`\n]+)`', prose(text))


def check_references(root, doc, tracked, dirs, excused):
    problems = []
    with open(os.path.join(root, doc), encoding='utf-8') as f:
        text = f.read()
    here = os.path.dirname(doc)
    top = {path.split('/')[0] for path in tracked if '/' in path}

    for target in links(text):
        path = resolve(here, target)
        if path not in tracked and path not in dirs and path != '.':
            problems.append(f"{doc}: links to {target}, which is not in the repository")

    # A path is recognised by its first part, a top-level directory. Text such as
    # `owner/repository` or `releases/latest` is then left alone, and so is a path
    # that is relative to the document.
    names = backticked(text)
    for token in sorted(set(names)):
        if PATH.match(token) and token.split('/')[0] in top:
            exists = token.rstrip('/') in tracked or token.rstrip('/') in dirs
            if token in excused:
                if exists:
                    problems.append(f"tests/docs/check_docs.py: NOT_IN_REPO excuses `{token}` in {doc},"
                                    " but it is in the repository; remove the exception")
            elif not exists:
                problems.append(f"{doc}: names `{token}`, which is not in the repository")
        elif WORKFLOW.match(token):
            places = (f'.github/workflows/{token}', f'{here}/{token}' if here else token, token)
            if not any(place in tracked for place in places):
                problems.append(f"{doc}: names `{token}`, which is neither a workflow nor a file beside the document")
    for token in excused:
        if token not in names:
            problems.append(f"tests/docs/check_docs.py: NOT_IN_REPO excuses `{token}` in {doc},"
                            " which no longer names it; remove the exception")
    return problems


def check_designs(root, tracked):
    problems = []
    names = sorted(path[len(DESIGNS) + 1:] for path in tracked
                   if path.startswith(DESIGNS + '/') and '/' not in path[len(DESIGNS) + 1:])
    index = f'{DESIGNS}/README.md'
    linked = []
    if index in tracked:
        with open(os.path.join(root, index), encoding='utf-8') as f:
            linked = [resolve(DESIGNS, target) for target in links(f.read())]
    for name in names:
        if name == 'README.md':
            continue
        match = DESIGN_NAME.match(name)
        if not match:
            problems.append(f"{DESIGNS}/{name}: a design is named YYYY-MM-DD-<topic>-design.md"
                            " and its plan YYYY-MM-DD-<topic>-plan.md")
        elif match.group(2) == 'plan':
            design = f'{match.group(1)}-design.md'
            if design not in names:
                problems.append(f"{DESIGNS}/{name}: has no design beside it; expected {design}")
        elif f'{DESIGNS}/{name}' not in linked:
            problems.append(f"{index}: has no row that links {name}")
    return problems


def check(root, tracked, not_read=None, not_in_repo=None):
    not_read = NOT_READ if not_read is None else not_read
    not_in_repo = NOT_IN_REPO if not_in_repo is None else not_in_repo
    tracked = set(tracked)
    dirs = directories(tracked)
    problems = []

    read = sorted(path for path in tracked if path.endswith('.md')
                  and path not in not_read and not DATED.match(os.path.basename(path)))
    for doc in read:
        problems.extend(check_references(root, doc, tracked, dirs, not_in_repo.get(doc, {})))
    for doc in not_read:
        if doc not in tracked:
            problems.append(f"tests/docs/check_docs.py: NOT_READ names {doc}, which is not in the repository;"
                            " remove the entry")
    for doc in not_in_repo:
        if doc not in read:
            problems.append(f"tests/docs/check_docs.py: NOT_IN_REPO names {doc}, which the check does not read;"
                            " remove the entry")

    problems.extend(check_designs(root, tracked))

    if 'CLAUDE.md' in tracked:
        with open(os.path.join(root, 'CLAUDE.md'), encoding='utf-8') as f:
            if f.read().strip() != '@AGENTS.md':
                problems.append("CLAUDE.md: holds more than the line @AGENTS.md; the rules go in AGENTS.md")

    for path in sorted(tracked):
        if any(fnmatch.fnmatch(path, pattern) or fnmatch.fnmatch(os.path.basename(path), pattern)
               for pattern in RAW):
            problems.append(f"{path}: a raw trace or capture is tracked; they are never committed")

    return sorted(problems)


def tracked_files(root):
    out = subprocess.run(['git', '-C', root, 'ls-files', '-z'], check=True, capture_output=True).stdout
    return [path for path in out.decode('utf-8').split('\0') if path]


if __name__ == '__main__':
    top_dir = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
    found = check(top_dir, tracked_files(top_dir))
    for problem in found:
        print(problem)
    sys.exit(1 if found else 0)
