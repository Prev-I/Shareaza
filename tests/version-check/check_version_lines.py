"""Checks the four version lines of shareaza/Shareaza.rc.

Usage: python3 -I tests/version-check/check_version_lines.py [--tag v<version>-previ.<N>]

The four lines must give one version. From 2.8 on, each number must also fit
the field in which other clients receive it (docs/RELEASING.md § Version
lines): the second number up to 15, the third up to 7 and the fourth up to 35.
With --tag, the tag must name the same version; run it before pushing a
release tag. Each problem is printed on a line, and the exit code is 1 if
there is one.
"""
import os
import re
import sys

RC = 'shareaza/Shareaza.rc'

LINES = {
    'FILEVERSION': r'^\s*FILEVERSION\s+(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*$',
    'PRODUCTVERSION': r'^\s*PRODUCTVERSION\s+(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*$',
    '"FileVersion"': r'^\s*VALUE\s+"FileVersion"\s*,\s*"(\d+)\.(\d+)\.(\d+)\.(\d+)"\s*$',
    '"ProductVersion"': r'^\s*VALUE\s+"ProductVersion"\s*,\s*"(\d+)\.(\d+)\.(\d+)\.(\d+)"\s*$',
}
TAG = re.compile(r'^v(\d+)\.(\d+)\.(\d+)\.(\d+)-previ\.\d+$')

# The highest value of each number, from the first network line on.
FIRST_LINE = (2, 8)
LIMITS = ((1, 'second', 15, 'the Gnutella vendor field holds it in 4 bits'),
          (2, 'third', 7, 'eDonkey2000 has 3 bits for it'),
          (3, 'fourth', 35, 'a BitTorrent peer ID has one character for it'))


def dotted(version):
    return '.'.join(str(n) for n in version)


def check(text, tag=None):
    problems = []
    found = {}
    for name, pattern in LINES.items():
        matches = re.findall(pattern, text, re.M)
        if len(matches) != 1:
            problems.append(f"{RC}: {len(matches)} {name} lines with four numbers, not one")
        else:
            found[name] = tuple(int(n) for n in matches[0])
    if problems:
        return problems

    versions = sorted(set(found.values()))
    if len(versions) > 1:
        lines = ', '.join(f"{name} {dotted(version)}" for name, version in found.items())
        return [f"{RC}: the four version lines differ: {lines}"]

    version = versions[0]
    if version[:2] >= FIRST_LINE:
        for index, name, limit, reason in LIMITS:
            if version[index] > limit:
                problems.append(f"{RC}: the {name} number of {dotted(version)} is over {limit}: {reason}")
    if tag is not None:
        match = TAG.match(tag)
        if not match:
            problems.append(f"tag {tag}: a release tag is v<four numbers>-previ.<N>")
        elif tuple(int(n) for n in match.groups()) != version:
            problems.append(f"tag {tag}: {RC} says {dotted(version)}")
    return problems


if __name__ == '__main__':
    arguments = sys.argv[1:]
    if arguments and (len(arguments) != 2 or arguments[0] != '--tag'):
        sys.exit(__doc__)
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
    with open(os.path.join(root, RC), encoding='cp1252') as f:
        found_problems = check(f.read(), arguments[1] if arguments else None)
    for problem in found_problems:
        print(problem)
    sys.exit(1 if found_problems else 0)
