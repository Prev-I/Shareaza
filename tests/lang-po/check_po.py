"""Check the translations in Languages/default-*.po against their English text.

Each translated entry that is not marked fuzzy must keep:
- the `%` specifiers of the English text, in order, and its number of `|`
  separators: SkinTranslate compares these and writes the English text into
  the skin when they differ;
- its backslashes. In a string-table text (refs string;N) the client turns
  `\\n` into a line break, so those may differ; it shows any other backslash
  as it is;
- for a menu item, a tab and the text after it, as in the English text.

Usage: python3 -I tests/lang-po/check_po.py [Languages/default-xx.po ...]
With no argument it checks every default-*.po next to default-en.pot.
Exit code 1 lists each failing entry; 0 means all pass.
"""
import glob
import os
import re
import sys

# The characters SkinTranslate's isspec() accepts after `%` (after any `.`, `+`, `-`).
SPEC_CHARS = set("aAcCdeEfgGhinoplsSIwxXZ0123456789#")
# Flags, width, precision and length before the conversion letter of a printf specifier.
CONVERSION = re.compile(r"[-+ #0]*[0-9]*(?:\.[0-9]+)?(?:I64|ll|l|h)?([A-Za-z])")
# Integer conversions read the same argument; their sign does not change its size.
SAME_KIND = {"i": "d", "u": "d"}
ESCAPES = {"n": "\n", "t": "\t", '"': '"', "\\": "\\", "r": "\r"}


def unquote(text):
    text = text.strip()
    if not (text.startswith('"') and text.endswith('"')):
        raise ValueError(f"not a quoted string: {text}")
    out, i, body = [], 0, text[1:-1]
    while i < len(body):
        if body[i] == "\\" and i + 1 < len(body):
            out.append(ESCAPES.get(body[i + 1], "\\" + body[i + 1]))
            i += 2
        else:
            out.append(body[i])
            i += 1
    return "".join(out)


def read_po(path):
    """Yield a dict (line, refs, flags, msgid, msgstr) for each live entry of a file."""
    with open(path, encoding="utf-8") as po:
        yield from parse_entries(po, path)


def parse_entries(lines, name):
    """Yield the live entries of an iterable of .po lines; name is for error messages."""
    entry, field = None, None

    def done(entry):
        return entry and entry["msgid"] is not None and not entry["obsolete"]

    for number, raw in enumerate(lines, 1):
        line = raw.rstrip("\r\n")
        if not line.strip():
            if done(entry):
                yield entry
            entry, field = None, None
            continue
        # An entry ends at a blank line; a comment or msgid right after a
        # msgstr starts the next one, as SkinTranslate reads it.
        if entry is not None and entry["msgstr"] is not None and (
                line.startswith("#") or line.startswith("msgid ")):
            if done(entry):
                yield entry
            entry, field = None, None
        if entry is None:
            entry = {"line": number, "refs": [], "flags": [], "obsolete": False,
                     "msgid": None, "msgstr": None}
        if line.startswith("#~"):
            entry["obsolete"] = True
        elif line.startswith("#:"):
            entry["refs"] += line[2:].split()
        elif line.startswith("#,"):
            entry["flags"] += [f.strip() for f in line[2:].split(",")]
        elif line.startswith("#"):
            pass
        elif line.startswith("msgid "):
            field, entry["msgid"] = "msgid", unquote(line[6:])
        elif line.startswith("msgstr "):
            field, entry["msgstr"] = "msgstr", unquote(line[7:])
        elif line.startswith('"') and field:
            entry[field] += unquote(line)
        else:
            raise ValueError(f"{name}:{number}: unexpected line: {line}")
    if done(entry):
        yield entry


def specifiers(text):
    found = []
    for i, ch in enumerate(text):
        if ch == "%":
            j = i + 1
            while j < len(text) and text[j] in ".+-":
                j += 1
            if j < len(text) and text[j] in SPEC_CHARS:
                # SkinTranslate compares text[i + 1]; the conversion letter
                # also tells %.2f from %.2s, which the client would misread.
                conversion = CONVERSION.match(text, i + 1)
                letter = conversion.group(1) if conversion else None
                found.append((text[i + 1], SAME_KIND.get(letter, letter)))
    return found


def backslashes(text, line_breaks):
    """Count backslashes, leaving out the \\n line breaks of a string-table text."""
    text = text.replace("\\\\", "")
    return len(re.findall(r"\\(?!n)" if line_breaks else r"\\", text))


def shortcut(text):
    return text.rsplit("\t", 1)[1] if "\t" in text else None


def problems(refs, msgid, msgstr):
    found = []
    if specifiers(msgid) != specifiers(msgstr) or msgid.count("|") != msgstr.count("|"):
        found.append("% specifiers or | separators differ from the English text")
    # Only string-table texts (refs string;N) get \n turned into a line break.
    line_breaks = all(ref.startswith("string;") for ref in refs)
    if backslashes(msgid, line_breaks) != backslashes(msgstr, line_breaks):
        found.append("its backslashes differ from the English text")
    if any(";item;" in ref for ref in refs) and shortcut(msgid) != shortcut(msgstr):
        found.append("a menu item: its tab, or the text after it, differs from the English text")
    return found


def check(path):
    failures = []
    for entry in read_po(path):
        if not entry["msgid"] or not entry["msgstr"] or "fuzzy" in entry["flags"]:
            continue
        for problem in problems(entry["refs"], entry["msgid"], entry["msgstr"]):
            failures.append(f"{path}:{entry['line']}: {' '.join(entry['refs'][:1])}: {problem}")
    return failures


def main(paths):
    if not paths:
        here = os.path.dirname(os.path.abspath(__file__))
        paths = sorted(glob.glob(os.path.join(here, "..", "..", "Languages", "default-*.po")))
        paths = [os.path.relpath(p) for p in paths]
    failures = [line for path in paths for line in check(path)]
    for line in failures:
        print(line)
    print(f"checked {len(paths)} catalogues: {len(failures)} problems")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
