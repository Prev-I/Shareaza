# Tests

Where the fork's tests live, how to run them, and which workflow runs them.
Each workflow runs on pull requests that touch the test or the files it
builds; its `paths:` list is the authority on what triggers it.

## Linux tests

Most tests are one C++ file that compiles client headers with g++ and runs.
Run them from the repository root:

```bash
g++ -std=c++14 -Wall -Wextra -Werror -include tests/common/minmax_trap.h \
    -I shareaza -o /tmp/t tests/cobs/test_cobs.cpp && /tmp/t
```

Leave out `-include` where the table says no, and use `-std=c++17` where it
says C++17.

| Location | Standard | Trap header | Extra | Workflow |
|---|---|---|---|---|
| `tests/cobs/` | C++14 | yes | | `cobs-test.yml` |
| `tests/diagnostics/` | C++14 | no | one binary per `test_*.cpp` | `diagnostics-test.yml` |
| `tests/g1-guess/` | C++14 | yes | | `g1-guess-test.yml` |
| `tests/g1-trace/` | C++14 | no | | `g1-trace-test.yml` |
| `tests/ggep-read/` | C++14 | yes | | `ggep-read-test.yml` |
| `tests/inflate-bound/` | C++14 | yes | links the bundled zlib, built with ASan and UBSan; see the workflow | `inflate-bound-test.yml` |
| `tests/ip-lists/` | C++14 | yes | three test files, then `python3 -I tests/ip-lists/check_shipped_guids.py`, which reads the git history and needs a full clone | `ip-lists-test.yml` |
| `tests/query-hash/` | C++14 | yes | | `query-hash-test.yml` |
| `tests/receive-budget/` | C++14 | no | | `receive-budget-test.yml` |
| `tests/release-notes/` | C++17 | no | two test files | `release-notes-test.yml` |

`tests/common/minmax_trap.h` defines `min` and `max` as macros, the way
`windows.h` leaves them in the client build, so a header that only compiles
without them fails here too.

The GeoIP tests run as a script:

| Location | Command | Workflow |
|---|---|---|
| `tests/geoip/` | `bash tests/geoip/run_all.sh`; the workflow first installs `debian-archive-keyring` | `geoip-test.yml` |

## Windows tests

Visual Studio projects, built on their own with MSBuild and run on a Windows
runner; `Shareaza.sln` does not include them. Their workflows pass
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
| `tests/hashlib/HashLibTest_143.vcxproj` | `hashlib-test.yml`; it builds HashLib.dll and checks its SHA1, MD4, MD5, Tiger tree and ED2K digests on Win32 and x64; the workflow also runs `python -I tests/hashlib/gen_vectors.py --check`, which confirms the generated rows against independent implementations; `HashLibTest.exe --bench [MiB]` times each algorithm (CI runs it once as a smoke test) |
| `tests/regexp/RegExpTest_143.vcxproj` | `regexp-test.yml`; it builds RegExp.dll and runs `RegExp::Match` and `RegExp::Split` over the rows of `tests/regexp/cases.tsv` on Win32 and x64; the workflow first runs `node tests/regexp/check_cases.mjs tests/regexp/cases.tsv`, which confirms the `ecma` rows against Node's RegExp (`pinned` rows record RegExp.dll's own result and are skipped) |
| `tests/keywords/KeywordTest_143.vcxproj` | `keyword-test.yml`; it compiles `shareaza/Keywords.h` without MFC and runs `MakeKeywords` and `BuildWordTable` over the rows of `tests/keywords/cases.tsv` on Win32 and x64; `intent` rows were written from the documented purpose, `pinned` rows record what the code gives |

One script check runs on the Windows build runner, as a step of `msbuild.yml`:

| Location | Command |
|---|---|
| `tests/encoding/` | `python tests/encoding/check-cp1252.py shareaza/Shareaza.rc setup/scripts/main.iss` |

## Tests kept beside their tool

| Location | Command | Workflow |
|---|---|---|
| `packaging/test_render.py` | `python3 -I -m unittest discover -v -s packaging` | `packaging-test.yml` |
| `tools/g1-bench/tests/` | `python3 -m unittest discover -s tools/g1-bench/tests -t tools/g1-bench` | `g1-bench-test.yml` |
