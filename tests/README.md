# Tests

Where the fork's tests live, how to run them, and which workflow runs them.
Each workflow runs on pull requests that touch the test or the files it
builds; its `paths:` list is the authority on what triggers it. `docs-test.yml`
has no such list and runs on every change.

## Running the tests

`tests/run.sh` builds and runs the tests that run on Linux, from any directory:

```bash
tests/run.sh --list          # the names
tests/run.sh cobs ggep-read  # the named tests
tests/run.sh all             # every one of them
```

`all` stands alone: given with other names, it is an unknown name.

It runs every test it is given, prints a `PASS` or `FAIL` line for each, and
exits non-zero if any failed. An unknown name exits with code 2. Binaries are
built in a temporary directory that is removed on exit. The script is the
authority on each test's compiler flags; the tables below say what each test
is.

Each Linux workflow calls `tests/run.sh <name>`. The workflow
`all-tests.yml` is started by hand, for example before a release: it runs
`tests/run.sh all` in one job and calls the Windows test workflows below as
reusable workflows. It leaves out `packaging-test.yml`, which installs a
published release. `packaging-test.yml` calls `tests/run.sh packaging` but does
not list the script in its `paths:`, so a change to the script does not start
its install jobs.

The tests need g++ (C++17 capable), gcc, Python 3, and `git` with the full
history for `ip-lists`. The `geoip` test also needs the
`debian-archive-keyring` package and network access.

## Linux tests

Most tests are one C++ file that compiles client headers with g++ and runs.

| Name | Standard | Trap header | Extra | Workflow |
|---|---|---|---|---|
| `busy-wait` | C++14 | yes | | `busy-wait-test.yml` |
| `bzip-bound` | C++14 | yes | links the bundled bzip2, built with ASan and UBSan | `bzip-bound-test.yml` |
| `cobs` | C++14 | yes | | `cobs-test.yml` |
| `collection-kind` | C++14 | yes | | `collection-kind-test.yml` |
| `collection-page` | C++14 | yes | | `collection-page-test.yml` |
| `connect-back` | C++14 | yes | | `connect-back-test.yml` |
| `diagnostics` | C++14 | no | one binary per `tests/diagnostics/test_*.cpp` | `diagnostics-test.yml` |
| `discovery-count` | C++14 | yes | reads the shipped `Data/DefaultServices.dat` | `discovery-count-test.yml` |
| `discovery-pace` | C++14 | yes | | `discovery-pace-test.yml` |
| `export-format` | C++14 | yes | | `export-format-test.yml` |
| `external-address` | C++14 | yes | | `external-address-test.yml` |
| `g1-extension` | C++14 | yes | built with ASan and UBSan | `g1-extension-test.yml` |
| `g1-guess` | C++14 | yes | | `g1-guess-test.yml` |
| `g1-header` | C++14 | yes | built with ASan and UBSan | `g1-header-test.yml` |
| `g1-search` | C++14 | yes | | `g1-search-test.yml` |
| `g1-trace` | C++14 | no | | `g1-trace-test.yml` |
| `g1-udp-intake` | C++14 | yes | | `g1-udp-intake-test.yml` |
| `g2-query-ack` | C++14 | yes | | `g2-query-ack-test.yml` |
| `g2-udp-intake` | C++14 | yes | | `g2-udp-intake-test.yml` |
| `g2-addressed` | C++14 | yes | | `g2-addressed-test.yml` |
| `g2-hit-address` | C++14 | yes | | `g2-hit-address-test.yml` |
| `g2-hit-name` | C++14 | yes | built with ASan and UBSan | `g2-hit-name-test.yml` |
| `g2-hit-urn` | C++14 | yes | built with ASan and UBSan | `g2-hit-urn-test.yml` |
| `ggep-read` | C++14 | yes | | `ggep-read-test.yml` |
| `host-cache-load` | C++14 | yes | | `host-cache-load-test.yml` |
| `html-text` | C++14 | yes | | `html-text-test.yml` |
| `inflate-bound` | C++14 | yes | one binary per `tests/inflate-bound/test_*.cpp`, each linked to the bundled zlib, built with ASan and UBSan | `inflate-bound-test.yml` |
| `ip-lists` | C++14 | yes | three test files, then `python3 -I tests/ip-lists/check_shipped_guids.py`, which reads the git history and needs a full clone | `ip-lists-test.yml` |
| `job-queue` | C++14 | yes | | `job-queue-test.yml` |
| `neighbour-broadcast` | C++14 | yes | | `neighbour-broadcast-test.yml` |
| `panel-display` | C++14 | yes | | `panel-display-test.yml` |
| `push-limit` | C++14 | yes | | `push-limit-test.yml` |
| `push-schedule` | C++14 | yes | | `push-schedule-test.yml` |
| `packet-grow` | C++14 | yes | | `packet-grow-test.yml` |
| `query-hash` | C++14 | yes | | `query-hash-test.yml` |
| `reachability` | C++14 | yes | | `reachability-test.yml` |
| `query-relay` | C++14 | yes | | `query-relay-test.yml` |
| `receive-budget` | C++14 | no | | `receive-budget-test.yml` |
| `release-notes` | C++17 | no | two test files | `release-notes-test.yml` |
| `source-network` | C++14 | yes | | `source-network-test.yml` |
| `source-time` | C++14 | yes | | `source-time-test.yml` |
| `string-search` | C++14 | yes | | `string-search-test.yml` |
| `thread-slot` | C++14 | yes | | `thread-slot-test.yml` |
| `version-check` | C++14 | yes | two test files for `shareaza/VersionCompare.h`, which the update check uses: the order of version numbers, and how a release name is read into one; one for `shareaza/UpdateCheckRule.h`: who is asked about the update check, when a check is due, and which copies Scoop installed; then `python3 -I tests/version-check/check_version_lines.py`, which checks that the four version lines of `shareaza/Shareaza.rc` give one version and, from 2.8 on, that its numbers fit the limits in `docs/RELEASING.md` § *Version lines*; with `--tag <tag>` it also checks that a release tag names that version | `version-check-test.yml` |
| `web-address` | C++14 | yes | | `web-address-test.yml` |
| `xml-char` | C++14 | yes | | `xml-char-test.yml` |

The sources are in `tests/<name>/`. `tests/common/minmax_trap.h` defines `min`
and `max` as macros, the way `windows.h` leaves them in the client build, so a
header that only compiles without them fails here too.

Five tests run as scripts:

| Name | What it runs | Workflow |
|---|---|---|
| `geoip` | `tests/geoip/run_all.sh`; the workflow first installs `debian-archive-keyring` | `geoip-test.yml` |
| `lang-po` | `python3 -I -m unittest discover -s tests/lang-po`, then `python3 -I tests/lang-po/check_po.py`, which checks every translated, non-fuzzy entry of `Languages/default-*.po` against its English text: the `%` specifiers in order with their conversion letter and the number of `|` separators (SkinTranslate drops a translation that differs), the backslashes (a string-table text may differ in its `\n` line breaks), and the tab of a menu item. `tests/lang-po/po_coverage.py` is a report, not a check: per catalogue the translated, fuzzy and untranslated counts and the coverage over the `default-en.pot` msgids (`manifest-*` included), and with `--base <rev>` the regressions (translated at `<rev>`, no longer), new source strings, removed ones and removed catalogues; `--json`, `--fail-on-regression` (exit 3; any error exits 2). The workflow writes it to the job summary against the pull request's base (on a push, the commit before it, or `HEAD~1`) and flags a regression as a warning, without failing | `lang-po-test.yml` |
| `registry` | `python3 -I -m unittest discover -s tests/registry`, then `python3 -I tests/registry/check_registry.py`, which checks that every suite is registered: see *Registering a test* below | `registry-test.yml` |
| `docs` | `python3 -I -m unittest discover -s tests/docs`, then `python3 -I tests/docs/check_docs.py`, which checks the fork's documents against the tracked files. In each tracked `.md` file it checks every relative link, every path in backticks that starts with a top-level directory and every `.yml` or `.yaml` name. It leaves out a file whose name starts with a date, which describes the repository as it was, and the files in its `NOT_READ`. It also checks the names of the files in `docs/design/`, a design beside each plan and a row in `docs/design/README.md` for each design; that `CLAUDE.md` only imports `AGENTS.md`; and that no raw trace or capture of the G1 bench is tracked. A path that a document names on purpose although it is not in the repository goes in the script's `NOT_IN_REPO`, with the reason | `docs-test.yml` |
| `wiring` | `python3 -I -m unittest discover -s tests/wiring`, the tests of `tests/wiring/wiring.py`; the workflow then runs the script on the client's code: see *Calls to tested rules* below | `wiring-test.yml` |

### Calls to tested rules

The g++ tests check the rules in the headers, not the `.cpp` files that call
them. `tests/wiring/wiring.py` compares two versions of the code as text and
reports where the client uses a tested rule less, or differently. Its help
(`--help`) says what it reads as a use. Before a branch is pushed, run it
against the point where the branch left `main`:

```bash
python3 -I tests/wiring/wiring.py --base "$(git merge-base origin/main HEAD)"
```

The workflow runs the same comparison on each pull request that touches
`shareaza/` or `tests/`, against its base, and on `main` after a merge,
against `main` before it. It writes the report to the job summary. The job
fails when:

- a name is used fewer times in all than before. If that is intended, the
  change adds the row that the report prints to `tests/wiring/intended.tsv`, so
  that it is reviewed with the rest. A row counts only in the change that adds
  it. It covers the name's total, whichever place lost the use, so read the
  places in the report;
- the code is not as `tests/wiring/texts.tsv` says. That table is for a rule in
  no tested header: a text that a file must hold, or must not hold. A change
  that rewrites such a line updates its row.

Uses that moved or changed, and lost uses the script is not sure of, are listed
for the reviewer and do not fail the job. Both tables and the report are public
texts (`AGENTS.md` § *Public texts*), and a row gives no reason.

A row holds the numbers of the day it was written. When `main` gains or loses a
use of the same name before the change is merged, the run on `main` fails:
check the report, and then no fix is needed, since the next change is compared
with the new `main`.

Limits:

- The script compares text and does not understand the code. It does not tell
  whether a call that is still there is right, or made in the right order. A
  call replaced by another call of the same name in the same function shows
  only as changed.
- A renamed variable or function shows as lost, although its calls are there.
- Overloads, macros and aliases can hide a use, or show one that is not there.
  So can unusual formatting, such as a parenthesis on the line after the name.
- The callers of a function are listed one level up. They are not for a name
  that more than three classes define, nor for a function whose definition does
  not start in the first column, as in a class or an indented namespace. A
  function outside a class is followed in its own file only.
- What the tested headers use of each other is not listed.
- It reads `.cpp`, `.h` and `.inl` files only.

## Windows tests

Visual Studio projects, built on their own with MSBuild and run on a Windows
runner; `Shareaza.sln` does not include them. `tests/run.sh` does not run them;
`all-tests.yml` calls their workflows. Their workflows pass
`/p:SolutionDir=<repository>/vc143/`, so each program lands in
`vc143\<project>\<platform>\<configuration>\`.

The table-driven ones, `tests/regexp/` and `tests/keywords/`, read their
`cases.tsv` through `tests/common/case_table.h`: UTF-8, tab-separated, `#`
comment lines, and `%09`, `%0A` and `%25` as the only escapes. A malformed row
or a file without rows ends the program with exit code 2.

| Location | Workflow |
|---|---|
| `tests/tls/TlsTest_143.vcxproj` | `tls-test.yml`; it also starts local TLS servers (`tests/tls/tls_server.py`, `tests/tls/openssl_driver.py`) and needs network access |
| `tests/diagnostics/DiagTest_143.vcxproj` | `diag-test.yml` |
| `tests/web-request/WebRequestTest_143.vcxproj` | `web-request-test.yml`; it sends nothing: it checks how `shareaza/WebRequest.h` splits an address |
| `tests/hashlib/HashLibTest_143.vcxproj` | `hashlib-test.yml`; it builds HashLib.dll and checks its SHA1, MD4, MD5, Tiger tree and ED2K digests on Win32 and x64; the workflow also runs `python -I tests/hashlib/gen_vectors.py --check`, which confirms the generated rows against independent implementations; `HashLibTest.exe --bench [MiB]` times each algorithm (CI runs it once as a smoke test) |
| `tests/regexp/RegExpTest_143.vcxproj` | `regexp-test.yml`; it builds RegExp.dll and runs `RegExp::Match` and `RegExp::Split` over the rows of `tests/regexp/cases.tsv` on Win32 and x64; the workflow first runs `node tests/regexp/check_cases.mjs tests/regexp/cases.tsv`, which confirms the `ecma` rows against Node's RegExp (`pinned` rows record RegExp.dll's own result and are skipped) |
| `tests/keywords/KeywordTest_143.vcxproj` | `keyword-test.yml`; it compiles `shareaza/Keywords.h` without MFC and runs `MakeKeywords` and `BuildWordTable` over the rows of `tests/keywords/cases.tsv` on Win32 and x64; `intent` rows were written from the documented purpose, `pinned` rows record what the code gives |
| `Languages/tools/SkinTranslate/SkinTranslate_143.vcxproj`, `Languages/tools/SkinUpdate/SkinUpdate_143.vcxproj` | `lang-tools-test.yml`; it builds the two language tools on Win32 and runs `tests/lang-tools/check.sh`, which regenerates `default-en.pot` and every `default-*.xml` in a temporary copy of `Languages/` and compares them with the committed files, ignoring CR and the `POT-Creation-Date` line; it fails when a `.po` has other `#:` references than `default-en.pot` (not merged) or a `default-*.xml` has no `.po`; it also runs SkinUpdate once (exit code, output file, no `Error:` or `Unknown ID` in its log). `Languages/README.md` describes the pipeline |

One script check runs on the Windows build runner, as a step of `msbuild.yml`.
`tests/run.sh` also runs it, by the name `encoding`:

| Name | Location | Command |
|---|---|---|
| `encoding` | `tests/encoding/` | `python tests/encoding/check-cp1252.py shareaza/Shareaza.rc setup/scripts/main.iss` |

`client-scenarios.yml` runs the built client. `msbuild.yml` calls it after its builds, for the x64
Release installer: the client loads a prepared host cache and answers queries from a local peer.
`tools/client-scenarios/README.md` lists the scenarios and says how to add one.

## Tests kept beside their tool

Python `unittest` suites. `tests/run.sh` runs them by the names `packaging`,
`g1-bench` and `client-scenarios`.

| Name | Location | Command | Workflow |
|---|---|---|---|
| `packaging` | `packaging/test_render.py` | `python3 -I -m unittest discover -v -s packaging` | `packaging-test.yml`: Windows install jobs and four `upgrade-*` jobs, see `packaging/README.md` |
| `g1-bench` | `tools/g1-bench/tests/` | `python3 -m unittest discover -s tools/g1-bench/tests -t tools/g1-bench` | `g1-bench-test.yml` |
| `client-scenarios` | `tools/client-scenarios/tests/` | `python3 -m unittest discover -s tools/client-scenarios/tests -t tools/client-scenarios` | `client-scenarios-test.yml` |

## Registering a test

A new test is registered in each place that applies to it:

| Kind | `tests/run.sh` | Its own workflow | `all-tests.yml` | `tests/README.md` |
|---|---|---|---|---|
| Linux test | its name in `TESTS` and a function `test_<name>` | `<name>-test.yml` runs `tests/run.sh <name>` and lists `tests/run.sh` and itself in the `paths:` of each `pull_request` and `push` trigger it has; a `push` trigger is for `main` | through `tests/run.sh all` | its name and its workflow, in one row |
| Windows test | | `<area>-test.yml`, with `workflow_call:`; a `push` trigger, if it has one, is for `main` | a job with `uses:` | its project and its workflow |

`tests/registry/check_registry.py` checks, from the files alone:

- every name in `TESTS` has a function `test_<name>` in `tests/run.sh`, and the
  reverse;
- every `*-test.yml` that runs a `tests/run.sh` test names a test in `TESTS`,
  and every test in `TESTS` has such a workflow;
- each `pull_request` and `push` trigger of such a workflow lists
  `tests/run.sh` and the workflow itself in its `paths:`, and
  `tests/common/minmax_trap.h` too when `tests/run.sh` builds the test with the
  trap header. A trigger without `paths:` and `paths-ignore:` starts on every
  change and needs no list. Such a workflow has at least one of the two
  triggers;
- a `push` trigger of a `*-test.yml` has `branches:` with `main` alone, and no
  `tags:`;
- every other `*-test.yml` has `workflow_call:` and is called by `all-tests.yml`,
  which also runs `tests/run.sh all`;
- the first cell of a table row here is `` `<name>` `` for each test in `TESTS`,
  and that row names the workflow that runs the test; a table cell names each
  `*-test.yml` in backticks; no backticked `*-test.yml` here is missing from
  the workflows;
- every directory under `tests/` is mentioned as `tests/<directory>/` in
  `tests/run.sh` or in a workflow.

Comments in the script and the workflows count for nothing. Each problem it
prints starts with the file to fix, and names the suite where one is involved. The `registry` test
runs it.

It has two exceptions, written in the script. It checks that each still holds,
and reports it as stale when it does not:

- `encoding` has no test workflow: `msbuild.yml` runs its check as a step. The
  exception is stale once a `*-test.yml` runs `tests/run.sh encoding`.
- `packaging-test.yml` leaves `tests/run.sh` out of its `paths:`, so that a
  change to the script does not start its install jobs. It still lists itself.
  The exception is stale once it lists `tests/run.sh`.
