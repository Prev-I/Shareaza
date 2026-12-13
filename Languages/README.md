# Languages

The client's text is in `default-en.xml`. Every other language is a pair of
files: a `default-<code>.po` that translators edit, and a `default-<code>.xml`
that the client loads and that is generated from the `.po`. `default-en.pot` is
the template of all `.po` files.

## Tools

Two programs, built from source in `Languages/tools/`. The repository holds no
binaries of them.

| Tool | What it does | Used by |
|---|---|---|
| `SkinTranslate` | `default-en.xml` to `default-en.pot`; `default-en.xml` and a `.po` to the translated `.xml` | `update pot.cmd`, `update all xml.cmd` |
| `SkinUpdate` | reads `shareaza\resource.h` and `shareaza\Shareaza.rc` and writes the strings, dialogs and menus of the client as `default-en-updated.xml`, with warnings about orphan IDs | `update skin.cmd` |

Build them with Visual Studio 2022 (toolset v143), as Release Win32:

```
msbuild vc143\SkinTranslate.sln /p:Configuration=Release /p:Platform=Win32
msbuild vc143\SkinUpdate.sln /p:Configuration=Release /p:Platform=Win32
```

The programs land in `vc143\SkinTranslate\Win32\Release\SkinTranslate.exe` and
`vc143\SkinUpdate\Win32\Release\SkinUpdate.exe`. The scripts below run them
from there and stop with a message naming the solution when one is missing.

## Pipeline

Run the scripts in `Languages\`, in this order:

1. `update pot.cmd` runs `SkinTranslate default-en.xml default-en.pot`.
2. `update all po.cmd` merges the new `default-en.pot` into every `.po`:
   `msgmerge --no-escape --quiet --no-wrap --update --backup=off --no-fuzzy-matching X.po default-en.pot`.
   `msgmerge` comes from GNU gettext: Poedit installs it on Windows (the script
   looks in Poedit's folder, then on the `PATH`), and the `gettext` package
   provides it on Linux and WSL.
3. `update all xml.cmd` runs `SkinTranslate default-en.xml X.po default-X.xml`
   for every `.po`.

The order matters. `SkinTranslate` finds the translation of each entry of
`default-en.xml` by the `#:` reference in the `.po` first, and by the message
text second. Some references are positions, such as `control;7` in a dialog:
the position is counted per dialog, document or toolbar, except for submenus,
whose numbers share one counter across all menus.
A `.po` that was not merged with the current `.pot` still holds the old
references, so after the first entry that was added or removed in
`default-en.xml`, positions point at the wrong entries and the tool takes their
text. In a trial run, regenerating the Italian `.xml` without step 2 gave the
new Certificates link in the settings the label of the Uploads link. Run step 2
after every change to `default-en.xml`, and step 3 only after it.

`update skin.cmd` is separate. It reads the client's resources and writes
`default-en-updated.xml`, which a developer compares with `default-en.xml` by
hand; nothing in the pipeline consumes it. `SkinUpdate` needs the MFC header
`afxres.h` as a second `.h` argument: it holds IDs such as `AFX_IDS_APP_TITLE`,
and strings with an ID it does not know are left out. The script finds the file
through `%VCToolsInstallDir%` or `vswhere`; Visual Studio's "C++ MFC" component
provides it.

## Running the tools from WSL

A Windows program runs from WSL through Windows interop. Call the `.exe` by its
path, with paths relative to the current directory:

```bash
cd Languages
<clone>/vc143/SkinTranslate/Win32/Release/SkinTranslate.exe default-en.xml default-en.pot
msgmerge --no-escape --quiet --no-wrap --update --backup=off --no-fuzzy-matching default-it.po default-en.pot
```

The `.xml` files `SkinTranslate` writes have CRLF line ends (MSXML saves them
so); the `.pot` it writes has LF. The repository stores these files with LF
(`.gitattributes` sets `* text=auto`), so Git converts them on `git add`, and
`git diff` shows no difference from the line endings. A file the tool writes
shows up in `git status` only if its text changed. To compare a file by hand,
drop the CR first: `diff <(tr -d '\r' < new.xml) default-it.xml`.

## Check in CI

The workflow `lang-tools-test.yml` builds both solutions and runs
`tests/lang-tools/check.sh`. It regenerates `default-en.pot` and every
`default-*.xml` in a temporary copy of `Languages/` and compares them with the
committed files, ignoring CR and the `POT-Creation-Date` line. It also runs
`SkinUpdate` once, with `afxres.h`, and requires exit code 0, an output file,
and no `Error:` or `Unknown ID` line in its log. Before that, it requires that
every `.po` holds the same `#:` references as `default-en.pot`, so a `.xml`
regenerated from a `.po` that was not merged (step 2) fails even when the
`.xml` matches, and that every `default-*.xml` has a `.po`. The check reads
files with either line end. A change to `default-en.xml`, a `.po` or a tool
therefore fails the check until the committed files match what the tools
produce, which steps 1 to 3 above guarantee when run in order.

A second check needs no Windows. `tests/lang-po/check_po.py`, run by
`lang-po-test.yml` and by `tests/run.sh lang-po`, reads every `.po` and fails
on a translated entry that is not marked fuzzy when:

- its `%` specifiers, in order, or its number of `|` separators differ from the
  English text. `SkinTranslate` reports such an entry as "Ill-formated" and
  writes the English text into the skin. A literal `%` before a digit, `#`, or
  a letter that can start a printf conversion counts as a specifier, as it
  does for `SkinTranslate`: write "100 %" or reword. The check also compares
  the conversion letter, so `%.2f` and `%.2s` differ; `d`, `i` and `u` count
  as one;
- its backslashes differ from the English text. In a string-table text (refs
  `string;N`) the client turns `\n` into a line break, so those may differ;
  elsewhere, and for any other backslash, the client shows the text as it is;
- it is a menu item with a tab, or a text after the tab, that the English text
  does not have.

Run it on a catalogue after editing it:
`python3 -I tests/lang-po/check_po.py Languages/default-it.po`.

## Translation coverage

`check_po.py` checks the translations that exist. For the work that remains,
`python3 -I tests/lang-po/po_coverage.py` prints, for each catalogue, the
translated, fuzzy and untranslated counts and the coverage, counted over the
msgids of `default-en.pot` (the `manifest-*` entries are counted too; the
header and obsolete `#~` entries are not). The coverage is truncated to one
decimal, so 99.96% shows as 99.9%. A msgid only in the `.po` is *stale* and
reported apart. With `--base <rev>` it also compares with the catalogues at that
git revision and reports, per language, the regressions (translated at `<rev>`,
now fuzzy, untranslated or missing, with the msgid still in `default-en.pot`),
the new source strings apart from older untranslated ones, and the removed
source strings. A `default-*.po` that exists at `<rev>` and is gone is a
*removed catalogue* row and counts as a regression. `--json` prints JSON;
`--fail-on-regression` exits 3 on a regression. Any error (a base that is not a
commit, a git failure, a crash) exits 2.
`lang-po-test.yml` writes the report to the job summary against the pull
request's base (on a push, the commit before the push, or `HEAD~1` when that is
not available) and warns on a regression without failing the job: a report for
translators, not a gate.
