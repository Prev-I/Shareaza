# Shareaza (Prev-I fork)

Shareaza is a peer-to-peer client for Windows that speaks Gnutella2, Gnutella,
eDonkey2000, BitTorrent, DC++ and HTTP, written in C++ with MFC. This
repository is an unofficial, public fork, maintained by Prev-I in the
Gnutella2 Community organization. The project it was forked from is no longer
active and takes no changes. `README.md` says what the fork is for, how
to verify its releases and how to build it.

These instructions are for anyone, human or agent, who changes the fork.

## Branches, pull requests, releases

- `master` is the code as imported and stays untouched. Work reaches `main`
  through a pull request.
- Work in a git worktree of your own, `.worktrees/<task>` (git-ignored), on a
  branch `prev-i/<task>`. Two tasks never share a worktree or a build.
- Open pull requests with `gh pr create --repo gnutella2-community/Shareaza --base main`.
  Without `--repo`, `gh` targets the repository this one was forked from.
- Once a pull request is handed over for review, push nothing more to it. A
  follow-up is a new pull request.
- A version bump is a pull request of its own that changes the four version
  lines in `shareaza/Shareaza.rc`. Run the cp1252 check afterwards (see
  *Code*) and `tests/run.sh version-check`, which checks that the four lines
  agree and fit the limits in `docs/RELEASING.md`.
- Releases come in version lines, one per network: 2.8 Gnutella, 2.9 eD2k and
  Kad, 2.10 BitTorrent, 2.11 Gnutella2, 2.12 Direct Connect. A line is
  released in stages, each planned as a GitHub milestone. The third number is
  the stage and the fourth counts the releases within it: 2.8.0.0 is the first
  Gnutella release, 2.8.0.1 another release of that stage, and 2.8.1.0 the
  first release of the next stage. Every stage of a line is released before
  the next line starts. `docs/RELEASING.md` says more.
- Release tags are `v<version>-previ.N`, pushed by name:
  `git push origin v<version>-previ.N`. Never `git push --tags`: any `v*.*.*`
  tag starts `release.yml`, and a clone may still hold the former upstream's
  tags.
- The release procedure is `docs/RELEASING.md`.

## Public texts

Everything pushed here is public, and GitHub keeps pushed commits reachable.

- Commit messages, pull request texts, issues, release notes, docs and code
  comments describe a fixed defect's class and the function it was in, never
  which input reaches it.
- Texts that are harmless one by one can name an input together. Read a new
  text beside the fork's history and its other docs, not on its own.
- A security fix, and any text about code whose fix withholds its input, is
  reviewed for this before its first push.
- Vulnerabilities are reported as `SECURITY.md` describes, never in an issue.

## Building

- The reference build is `.github/workflows/release.yml`. `README.md`
  § *Building* lists what a hand build needs: Visual Studio 2022 with the v143
  toolset and its ATL and MFC libraries, Inno Setup 6 for the installer, and
  NuGet.
- `msbuild.yml` builds Win32 and x64, each in Release and Debug, and x64
  Release once more with the G1 trace. Locally, x64 Release is enough unless
  the change touches:
  - pointer sizes, struct layout or `#ifdef _WIN64`: build Win32 too;
  - `_DEBUG`, `ASSERT`/`TRACE`-only code or Debug-only members: build Debug too;
  - project files: rebuild.
- A build passes when MSBuild logs no error. Without Inno Setup, the
  Installer project's MSB8066 is the one error allowed; MSBuild then exits
  non-zero, so read the log rather than the exit status. Report the result,
  the errors and any new warnings, not just "it builds".

## Code

- **C++14.** No project sets `LanguageStandard`, so MSVC v143 compiles at its
  default, C++14. The g++ tests build with `-std=c++14`; only
  `tests/release-notes` uses `-std=c++17`. Product code stays within C++14.
- **MFC and Unicode.** `CString`, `_T("...")`, `BOOL`/`TRUE`, `LPCTSTR`, tabs,
  spaces inside parentheses: `if ( ! bOK )`. Match the file around the change.
- **Change only what the task needs.** Where MFC or an existing container owns
  an object (settings items, `CWnd` objects freed in `PostNcDestroy`, pointer
  `CList`s), follow that ownership. Problems in legacy code you do not
  otherwise touch are reported, not fixed in passing.
- **No `std::min(` or `std::max(`** in a header the product includes. The MFC
  build includes `windows.h` without `NOMINMAX`, so both are macros there.
  Write `(std::min)( a, b )`.
- **Warnings.** The solution builds with about 300 legacy warnings. Add none in
  the files you touch; check the build log for them.
- **File encodings.** Most `.rc` and `.iss` files are in a legacy code
  page: `shareaza/Shareaza.rc` and `setup/scripts/main.iss` are Windows-1252,
  and `setup/scripts/repair.iss` mixes others. A few are UTF-8 or UTF-16,
  such as `setup/scripts/dep.iss` and `MiniUPnPc/MiniUPnPc.rc`. Keep the
  encoding each file has. Edit them by targeted replacement, never a
  whole-file rewrite, and check that `git diff` shows only the lines you
  meant. After editing either Windows-1252 file, run
  `python3 -I tests/encoding/check-cp1252.py shareaza/Shareaza.rc setup/scripts/main.iss`.

### Changing a setting's default

`CSettings::Item::Save()` writes every setting to the registry, so a client
that has run once keeps the old default. A changed default in `Add(...)`
reaches new installs only. When existing installs must get the new value too:

1. Raise `#define SMART_VERSION` in `shareaza/Settings.cpp` by one, to `<N>`.
2. In `CSettings::SmartUpgrade()`, add a block after the last
   `if ( General.SmartVersion < ... )` block. It must stay inside
   `if ( General.SmartVersion < SMART_VERSION )` and come before
   `General.SmartVersion = SMART_VERSION;`. A block after that line never runs:

   ```cpp
   		if ( General.SmartVersion < <N> )
   		{
   			// <version>: why the stored value must be replaced.
   			SetDefault( &<Section>.<Name> );
   		}
   ```

If the setting is one of those `packaging/upgrade-checks.ps1` writes and
classifies after an upgrade, add the migration to that script too.

A migration overrides a value the user may have chosen. If the owner has not
said which installs the change should reach, ask the owner before adding one.

## Tests

`tests/README.md` lists every test and the workflow that runs it. A new test
adds a row there. `tests/run.sh <name>` runs a Linux test and `tests/run.sh all`
runs them all; a new Linux test also adds its name to `TESTS` and its
function `test_<name>` in that script.

- **Pure logic** goes into an MFC-free, header-only file that the `.cpp` calls,
  such as `shareaza/ReceiveBudget.h`. Its test is a standalone program in
  `tests/<area>/`, built with g++ on Linux or WSL from the repository root
  (`tests/run.sh` does this for the existing tests):

  ```bash
  g++ -std=c++14 -Wall -Wextra -Werror -include tests/common/minmax_trap.h \
      -I shareaza -o /tmp/<task>-<name> tests/<area>/test_<name>.cpp && /tmp/<task>-<name>
  ```

  `tests/common/minmax_trap.h` defines `min` and `max` the way `windows.h`
  does, so g++ catches what would break the MSVC build.
- **Win32-bound logic** that needs no MFC gets a console project under
  `tests/<area>/`, such as `tests/diagnostics/DiagTest_143.vcxproj`. It stays
  out of `Shareaza.sln` and is built by its own workflow.
- Each test area has its own workflow, `.github/workflows/<area>-test.yml`,
  copied from the closest one (`cobs-test.yml` for one g++ program, which calls
  `tests/run.sh`; `diag-test.yml` for a console project). Set its
  push branches to `main` only, and list in its `paths:` what the test reads:
  the header under test, the test directory and the workflow itself, and for
  a test that `tests/run.sh` runs also `tests/run.sh` and, when the test is
  built with it, `tests/common/minmax_trap.h`.
- `tests/README.md` § *Registering a test* says what each kind of test
  registers, and names the two exceptions: `encoding` has no workflow of its
  own, and `packaging-test.yml` leaves `tests/run.sh` out of its `paths:`.
  `tests/run.sh registry` checks the registration.
- Run a test and see it fail without the fix before claiming the fix works.
- clang-tidy works on MFC-free headers and tests. MFC sources cannot be linted
  outside Windows; there the MSVC build and its warnings are the check.

## Protocol code: test first

Tests keep the fork's protocol code correct, and the oracle runs against real
clients (`docs/ORACLE.md`, `docs/oracle-windows/`) keep it interoperable. New
or changed protocol logic is written test-first.

**Scope:** code that parses, builds, frames or negotiates protocol data,
including: Gnutella (G1) and Gnutella2 (G2) packets, eDonkey2000 (eD2k),
BitTorrent and DC++ packets, GGEP, COBS, handshakes, HTTP requests and
transfers, bencode and torrent metadata, query hash tables, protocol
compression, datagram reassembly, discovery and GWebCache requests, the
BitTorrent DHT and eD2k Kademlia, and the tools in `tools/g1-bench/` and
`tools/client-scenarios/`. Vendored code such as `shareaza/dht/` is tested
where the fork calls it.

- Put the logic in an MFC-free header with its own g++ test (see *Tests*), or
  for the tools in Python with `unittest`. The MFC code calls the header.
- Before the first test, write down what is tested: the header's public
  interface and the protocol rules it must hold. Tests go through that
  interface, never into internals.
- Work one rule at a time:
  1. Write the test. Its expected values come from a source independent of
     the code: the protocol documentation, a capture from an oracle run or a
     real client, a known literal. Never compute them the way the code does.
     Never commit a raw capture: take only the fields the test needs, with no
     peer address, GUID or user content.
  2. Run it and see it fail on an assertion, and quote that failure in the
     pull request. For new code, add an empty stub first, so the test
     compiles and fails on the assertion rather than on a missing name.
  3. Write the least code that makes it pass. Run the test and its workflow.
- Refactor only with the tests green, in a commit of its own, checked in review.
- A bug in protocol code gets a test that reproduces it before the fix. If no
  test can reach it, the pull request says why and what checked the fix
  instead.
- For a security fix, *Public texts* overrides every other rule in this
  section. No test data, test name, quoted failure, broken-rule run or "why no
  test" statement may show the input. A test that reproduces the defect from
  its input stays outside this repository, and the pull request says only that
  the fix was checked outside it.
- Each pull request that changes protocol logic records one run in which a
  deliberately broken rule makes the tests fail.
- An existing test is never edited to make it pass. A pull request that
  changes one says why.
- The MFC code around the header is checked in review and by the oracle runs.

## Design documents and plans

- A design document goes in `docs/design/YYYY-MM-DD-<topic>-design.md`,
  committed, whatever tool or skill wrote it. This overrides a tool's default
  location, such as superpowers' `docs/superpowers/specs/`.
- An implementation plan goes beside its design, as
  `docs/design/YYYY-MM-DD-<topic>-plan.md`, while the work is open. This
  overrides `docs/superpowers/plans/`.
- When the work ships, its plan is removed (see `docs/RELEASING.md`); git
  history keeps it. The design stays: it records the decisions and the
  rejected options, which are written down nowhere else.
- Both are public texts, and *Public texts* applies to them.
- One design stays outside `docs/design/`:
  `docs/g1/2026-12-06-guess-design.md`, which code and tools point to.
- `docs/design/README.md` lists the designs with their status, and the G1
  documents in `docs/g1/` and `docs/g1-bench/`. A new design adds its row.
  When the work ships, the release goes into the row and into the design's
  status line, if it has one.
- `tests/run.sh docs` checks the names in `docs/design/` and the rows of
  the index. In the documents that are not dated, it also checks that links
  and paths lead to files in the repository.
