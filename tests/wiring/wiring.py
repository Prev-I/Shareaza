"""Report where the client stopped using, or changed how it uses, its tested rules.

The g++ tests compile MFC-free headers of shareaza/ and check the rules in them,
apart from the .cpp files that call those rules. This script reads two versions
of the code as text, lists where the client uses what the tested headers declare,
and compares the lists.

Usage, from the repository root:

    python3 -I tests/wiring/wiring.py --base REV

compares the git revision REV with the files in the working directory, and prints
a Markdown summary. For a branch, REV is `git merge-base origin/main HEAD`.

A use is one of:
- a qualified name, Namespace::Function or a value of a scoped enum;
- a global name that a tested header declares;
- a call through a variable whose declared type comes from a tested header, or is
  a pointer to such a type or a template of it;
- call:Function, a call of a function that is defined in a .cpp file and holds one
  of the uses above: a member function when at most three classes define that
  name, another function in its own file only. A function whose definition does
  not start in the first column is not followed.
Comments, string contents and `#if 0` blocks do not count, nor does what the
tested headers use of each other.

The summary lists each use as:
- lost: the name is used fewer times in all than before;
- moved: a place lost a use, and the name is used as often in all, or more;
- changed: a place has as many uses or more, and the text of one is another. The
  text is the line, and the next ones while a parenthesis is open;
- unsure: a lost use of a name that may stand for something else.

Two tables beside the script take part. Each is tab-separated, and # starts a
comment line:
- texts.tsv: number, file under shareaza/, text. The file must hold the text that
  many times or more; 0 means that it must not hold it. A line break or a run of
  spaces counts as one space.
- intended.tsv: name, uses before, uses after. A lost use that a change makes on
  purpose. The numbers are those of all places together, as the summary has them.
  Only the rows that REV does not have count, so old rows do nothing.

Exit codes: 0 nothing to fix, 1 a lost use, other than an unsure one, that
intended.tsv does not record, or a text that is not as texts.tsv says, 2 the
script failed.
"""
import argparse
import collections
import io
import os
import re
import subprocess
import sys
import tarfile

CODE = ('.cpp', '.h', '.inl')
TEXTS = 'tests/wiring/texts.tsv'
INTENDED = 'tests/wiring/intended.tsv'
MAX_CLASSES = 3     # a function name that more classes define is not followed to its callers
MAX_LISTED = 100    # lines of one section of the summary
KEYWORDS = set('''if for while switch return else do catch sizeof static_assert defined operator
    namespace class struct typedef using extern template enum union case throw delete new inline
    static const constexpr virtual goto public private protected friend'''.split())

Place = collections.namedtuple('Place', 'name file function')
# {Place: [text]}, {Place}, {(file, or '' for every file, function whose callers are listed)}, {header}
Uses = collections.namedtuple('Uses', 'texts unsure callers headers')


class WiringError(Exception):
    pass


# ---- Reading a version of the code

def wanted(path):
    return path.startswith(('shareaza/', 'tests/')) and path.endswith(CODE) or path in (TEXTS, INTENDED)


def decode(raw):
    for encoding in ('utf-8-sig', 'cp1252'):
        try:
            return raw.decode(encoding)
        except UnicodeDecodeError:
            pass
    return raw.decode('latin-1')


def files_at(revision):
    """{path: text} of the files the script reads, at a git revision."""
    git = subprocess.run(['git', 'archive', '--format=tar', revision, 'shareaza', 'tests'],
                         stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if git.returncode != 0:
        raise WiringError(f'git cannot read {revision}: {git.stderr.decode(errors="replace").strip()}')
    with tarfile.open(fileobj=io.BytesIO(git.stdout)) as tar:
        return {m.name: decode(tar.extractfile(m).read()) for m in tar if m.isfile() and wanted(m.name)}


def files_here():
    """The same for the working directory."""
    files = {}
    for top in ('shareaza', 'tests'):
        for folder, _, names in os.walk(top):
            for name in names:
                path = os.path.join(folder, name).replace(os.sep, '/')
                if wanted(path):
                    with open(path, 'rb') as f:
                        files[path] = decode(f.read())
    return files


# ---- Reading C++ as text

TOKEN = re.compile(r'\b(?:u8|[uUL])?R"([^()\\\s]{0,16})\(.*?\)\1"|//[^\n]*|/\*.*?(?:\*/|\Z)|"(?:\\.|[^"\\\n])*"?|\'(?:\\.|[^\'\\\n])*\'?', re.S)


def without_comments(text, strings):
    """The text without comments and `#if 0` blocks, and without what its strings hold unless `strings`.

    Line breaks and columns stay.
    """
    def replace(match):
        token = match.group(0)
        if token[0] == '/':
            return re.sub(r'[^\n]', ' ', token)
        if strings or len(token) < 2:
            return token
        return token[0] + re.sub(r'[^\n]', ' ', token[1:-1]) + token[-1]
    lines = TOKEN.sub(replace, text).split('\n')
    depth = 0       # of the #if blocks inside a block that is left out
    for i, line in enumerate(lines):
        directive = re.match(r'\s*#\s*(\w+)\s*(.*)', line)
        word, condition = directive.groups() if directive else ('', '')
        if depth:
            if word.startswith('if'):
                depth += 1
            elif word == 'endif' or depth == 1 and (word == 'else' or word == 'elif' and condition.strip() != '0'):
                depth -= 1
            lines[i] = ''
        elif word == 'if' and condition.strip() == '0':
            depth = 1
            lines[i] = ''
    return '\n'.join(lines)


def declared(text):
    """What a header declares at global scope: its namespaces and scoped enums, its names, its types."""
    scopes, names, types = set(), set(), set()
    depth, enum = 0, None
    for line in without_comments(text, False).split('\n'):
        line = ' '.join(line.split())
        if line.startswith('#'):
            continue
        if depth == 0:
            scope = re.match(r'(?:inline\s+)?namespace\s+(\w+)|enum\s+(?:class|struct)\s+(\w+)', line)
            type_ = (re.match(r'(?:typedef\s+)?(?:class|struct|union|enum)\s+(\w+)', line)
                     or re.match(r'typedef\b[^;(]*?\b(\w+)\s*;', line)
                     or re.match(r'using\s+(\w+)\s*=', line))
            constant = re.match(r'(?:(?:static|extern|inline)\s+)*const(?:expr)?\s+[\w:<>*\s]+?\b(\w+)\s*[=\[;]', line)
            function = re.match(r'[\w:<>*&,\s]*?\b(\w+)\s*\(', line)
            if scope:
                scopes.add(scope.group(1) or scope.group(2))
            elif type_:
                types.add(type_.group(1))
            elif constant:
                names.add(constant.group(1))
            elif function and function.group(1) not in KEYWORDS and not function.group(1).isupper():
                names.add(function.group(1))    # a name in capitals is a macro
            if not scope and re.match(r'(?:typedef\s+)?enum\b', line):
                enum = depth
        if enum is not None:
            body = line.split('{', 1)[1] if '{' in line else line if depth > enum else ''
            for value in body.split('}', 1)[0].split(','):
                value = re.match(r'\s*([A-Za-z_]\w*)\s*(?:=|$)', value)
                if value:
                    names.add(value.group(1))
        depth += line.count('{') - line.count('}')
        if enum is not None and depth <= enum and '}' in line:
            enum = None
            alias = re.match(r'[^}]*}\s*(\w+)\s*;', line)    # typedef enum { ... } Name;
            if alias:
                types.add(alias.group(1))
    return scopes, names | types, types


FUNCTION = re.compile(r'(?:[\w*&<>:,~]+\s+)*?[*&]*((?:\w+::)+~?\w+|\w+)\s*\(')
DECLARATION = re.compile(r'\s*(?!(?:return|else|throw|case)\b)\w[\w:<>*&,\s]*[\s*&]')     # what precedes the name in one
CLASS = re.compile(r'(?:class|struct)\s+(?:\w+\s+)*?(\w+)\s*(?::|$|\{)')


def lines_of(path, text):
    """[(function, code, text)] for each line of a client file.

    code is the line without comments and string contents. text is the same line with its strings,
    and with the lines that follow it while a parenthesis is open. Of two definitions of one name in
    a file, the second is numbered (CDatagrams::Send#2). In a header the function is the class.
    """
    code = without_comments(text, False).split('\n')
    full = without_comments(text, True).split('\n')
    found, seen, function = [], collections.Counter(), ''
    for i, line in enumerate(code):
        if line[:1] not in ('', ' ', '\t', '#', '{', '}') and not line.rstrip().endswith(';'):
            match = (FUNCTION if path.endswith('.cpp') else CLASS).match(line)
            name = match.group(1) if match else ''
            if name and name not in KEYWORDS and not name.isupper():
                seen[name] += 1
                function = f'{name}#{seen[name]}' if seen[name] > 1 and path.endswith('.cpp') else name
        if line.lstrip().startswith('#'):
            continue
        last, open_ = i, line.count('(') - line.count(')')
        while open_ > 0 and last + 1 < len(code) and last - i < 20:
            last += 1
            open_ += code[last].count('(') - code[last].count(')')
        found.append((function, line, ' '.join(' '.join(full[i:last + 1]).split())))
    return found


# ---- The uses in a version

def one_of(words):
    return '(?:' + '|'.join(sorted(map(re.escape, words), key=len, reverse=True)) + ')' if words else r'(?!)'


def tested_headers(files):
    """The headers of shareaza/ that a test includes."""
    client = {os.path.basename(p) for p in files if re.fullmatch(r'shareaza/[^/]+\.(?:h|inl)', p)}
    included = set()
    for path, text in files.items():
        if path.startswith('tests/') and path.endswith(CODE):
            for name in re.findall(r'^[ \t]*#[ \t]*include[ \t]*["<]([^">\n]+)', without_comments(text, True), re.M):
                included.add(name.replace('\\', '/').rsplit('/', 1)[-1])
    return client & included


def short_name(function):
    return function.split('#')[0].rsplit('::', 1)[-1]


def find_uses(files, follow=()):
    """The Uses in a version. `follow` has more callers to list, as in Uses."""
    headers = tested_headers(files)
    scopes, names, types = set(), set(), set()
    for header in headers:
        for found, more in zip((scopes, names, types), declared(files['shareaza/' + header])):
            found |= more

    client = {p[len('shareaza/'):]: lines_of(p, text) for p, text in sorted(files.items())
              if p.startswith('shareaza/') and p[len('shareaza/'):] not in headers and p.endswith(CODE)}

    # Variables of a tested type. One declared in a header counts in every file.
    tested_type = re.compile(r'(?:::)?(?:' + one_of(scopes) + r'::\w+(?:::\w+)?|' + one_of(types) + r')')
    within = re.compile(r'(?<![\w:])' + tested_type.pattern + r'(?![\w:])')
    declaration = re.compile(r'(?<![\w:.>])((?:::)?[A-Za-z_][\w:]*)(?:\s*<([^;<>]*)>)?(?:\s*(?:\*+&?|&)\s*|\s+)(?:const\s+)?'
                             r'([A-Za-z_]\w*)\s*(?=[;=,\[(){]|$)')
    everywhere, local, other = set(), collections.defaultdict(set), collections.defaultdict(set)
    for path, lines in client.items():
        for _, code, _ in lines:
            for match in declaration.finditer(code):
                type_, inner, first = match.groups()
                if type_ in KEYWORDS or first in KEYWORDS:
                    continue
                more = re.findall(r',\s*[*&]*\s*(\w+)\s*(?=[,;=])', code[match.end():].split(';')[0] + ';') \
                    if code[match.end():match.end() + 1] == ',' else []     # Type first, more;
                found = {name for name in [first] + more if name not in names}
                if not tested_type.fullmatch(type_) and not within.search(inner or ''):    # Pointer< Type > first
                    other[path] |= found
                elif path.endswith('.cpp'):
                    local[path] |= found
                else:
                    everywhere |= found

    texts, unsure = collections.defaultdict(list), set()
    qualified = re.compile(r'(?<![\w:])(?:::)?(' + one_of(scopes) + r'::\w+(?:::\w+)?)')
    plain = re.compile(r'(?<![\w:.>])(?:::)?(' + one_of(names) + r')\b')
    in_headers = set().union(*(found for path, found in other.items() if not path.endswith('.cpp')))
    members = {path: re.compile(r'(?<!\w)(' + one_of(everywhere | local[path]) + r')\s*(?:\[[^\]]*\]\s*)?(?:\.|->)\s*(\w+)')
               for path in client}
    for path, lines in client.items():
        for function, code, text in lines:
            for name in qualified.findall(code) + plain.findall(code):
                texts[Place(name, path, function)].append(text)
            for variable, called in members[path].findall(code):
                place = Place(f'{variable}.{called}', path, function)
                texts[place].append(text)
                if variable in other[path] or variable in in_headers and variable not in local[path]:
                    unsure.add(place)

    # The callers of the client functions that hold a use, one level up.
    classes = collections.defaultdict(set)
    for path, lines in client.items():
        for function in {function for function, _, _ in lines if '::' in function and path.endswith('.cpp')}:
            classes[short_name(function)].add(function.split('#')[0])
    callers = set(follow)
    for place in texts:
        name = short_name(place.function)
        if '::' not in place.function:
            if name and place.file.endswith('.cpp'):
                callers.add((place.file, name))
        elif len(classes[name]) <= MAX_CLASSES and name[0] != '~' \
                and f'::{name}::' not in f'::{place.function.split("#")[0].rsplit("::", 1)[0]}::':
            callers.add(('', name))
    for path, lines in client.items():
        call = re.compile(r'(?<![\w:~])(?:\w+::)*(' + one_of({name for file, name in callers if file in ('', path)}) + r')\s*\(')
        for function, code, text in lines:
            if code[:1] in (' ', '\t'):     # not a definition or a declaration at file scope
                for match in call.finditer(members[path].sub('', code)):
                    name = match.group(1)
                    if path.endswith('.h') and DECLARATION.fullmatch(code[:match.start()]):
                        continue
                    place = Place('call:' + name, path, function)
                    texts[place].append(text)
                    if (path, name) not in callers and len(classes[name]) != 1:
                        unsure.add(place)
    return Uses(texts, unsure, callers, headers)


# ---- The tables

def table(files, path, columns):
    rows = []
    for number, line in enumerate(files.get(path, '').splitlines(), 1):
        if line.strip() and not line.startswith('#'):
            row = tuple(cell.strip() for cell in line.split('\t'))
            if len(row) != len(columns) or not all(row) \
                    or not all(cell.isdigit() for cell, column in zip(row, columns) if column.startswith('uses')):
                raise WiringError(f'{path}:{number}: want {", ".join(columns)}, separated by tabs')
            rows.append(row)
    return rows


def check_texts(files):
    """The rows of texts.tsv that the code does not hold to."""
    wrong = []
    for times, path, text in table(files, TEXTS, ('uses', 'file', 'text')):
        if 'shareaza/' + path not in files:
            raise WiringError(f'{TEXTS}: there is no shareaza/{path}')
        times = int(times)
        code = without_comments(files['shareaza/' + path], True)
        found = ' '.join(code.split()).count(' '.join(text.split()))
        if found < times or times == 0 and found:
            want = f'{times} or more' if times else 'none'
            wrong.append(f'`{path}`: {found} of ``{text}``, want {want}')
    return wrong


# ---- The comparison

def where(place):
    return f'`{place.file}` {place.function or "(no function)"}'


def compare(old_files, new_files):
    """(summary, failed) for two versions, each a {path: text}."""
    old = find_uses(old_files)
    if not old.headers:
        raise WiringError('the base has no tested header, so no use could be reported as lost')
    new = find_uses(new_files, old.callers)

    before, after = collections.Counter(), collections.Counter()
    for total, uses in ((before, old), (after, new)):
        for place, texts in uses.texts.items():
            total[place.name] += len(texts)
    gained = collections.defaultdict(list)
    for place, texts in sorted(new.texts.items()):
        if len(texts) > len(old.texts.get(place, ())):
            gained[place.name].append(where(place))

    recorded = collections.Counter(table(new_files, INTENDED, ('name', 'uses before', 'uses after')))
    recorded -= collections.Counter(table(old_files, INTENDED, ('name', 'uses before', 'uses after')))

    lost, intended, unsure, moved, changed = {}, {}, {}, [], []
    less = [place for place, texts in old.texts.items() if len(new.texts.get(place, ())) < len(texts)]
    sure = {place.name for place in less if place not in old.unsure}
    for place, texts in sorted(old.texts.items()):
        name, now = place.name, new.texts.get(place, [])
        if len(now) < len(texts):
            line = f'{where(place)}: {len(texts)} to {len(now)}'
            if after[name] >= before[name]:
                moved.append(f'`{name}`: {line}; now also in {", ".join(gained[name])}')
                continue
            row = (name, str(before[name]), str(after[name]))
            group = intended if row in recorded else lost if name in sure else unsure
            group.setdefault(row, []).append(line)
        gone, come = (list((collections.Counter(a) - collections.Counter(b)).elements())
                      for a, b in ((texts, now), (now, texts)))
        if len(now) >= len(texts) and gone:
            changed.append(f'`{name}`: {where(place)}\n' + '\n'.join(
                [f'  - before: ``{text}``' for text in gone] + [f'  - after: ``{text}``' for text in come]))

    wrong = check_texts(new_files)
    failed = bool(lost or wrong)
    out = ['## Calls to tested rules', '']

    def section(title, lines):
        if lines:
            out.extend([f'### {title}', ''] + [f'- {line}' for line in lines[:MAX_LISTED]])
            if len(lines) > MAX_LISTED:
                out.append(f'- and {len(lines) - MAX_LISTED} more')
            out.append('')

    def by_name(group):
        return [f'`{name}`, {was} to {now} in all\n' + '\n'.join(f'  - {line}' for line in lines)
                for (name, was, now), lines in group.items()]

    section('Lost', by_name(lost))
    if lost:
        out += [f'If this is intended, add these rows to `{INTENDED}`, separated by tabs:', '', '```']
        out += ['\t'.join(row) for row in lost] + ['```', '']
    section(f'Not as `{TEXTS}` says', wrong)
    section('Lost, and recorded as intended', by_name(intended))
    section('Lost, unsure: the name may stand for something else', by_name(unsure))
    section('Moved', moved)
    section('Changed', changed)
    if len(out) == 2:
        out += ['No use was lost, moved or changed.', '']
    out.append(f'{len(new.headers)} tested headers, {sum(after.values())} uses, {sum(before.values())} before.')
    return '\n'.join(out), failed


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--base', required=True, metavar='REV', help='the git revision to compare with')
    args = parser.parse_args()
    try:
        summary, failed = compare(files_at(args.base), files_here())
    except WiringError as error:
        print(f'wiring: {error}', file=sys.stderr)
        return 2
    print(summary)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
