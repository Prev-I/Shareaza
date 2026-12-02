# G1 trace and gtk-gnutella comparison Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Measure how well Shareaza does as a Gnutella 1 leaf, against gtk-gnutella, before any G1 protocol work.

**Architecture:**
- **In the client.** Behind the build flag `SHAREAZA_G1_TRACE`, a hook in `CPacket::SmartDump` turns every G1 message into a *bench-format* record. Each record goes into a bounded queue, and a writer thread drains the queue to `Data\G1Trace.bin`. Hit dispositions travel the same path as annotation records.
- **MFC-free parts.** The record encoding and the queue are portable headers with g++ tests, as `ReceiveBudget.h` is.
- **The tool.** A Python tool in `tools/g1-bench/`:
  - converts gtk-gnutella's packet dump into the bench format;
  - drives the queries;
  - writes a Markdown report with no addresses.

**Tech Stack:**
- C++ with MFC, Visual Studio 2022, toolset v143;
- g++ for the portable headers;
- Python 3.10 or later with the standard library only (`unittest`);
- GitHub Actions.

**Spec:** `docs/superpowers/specs/2026-11-30-g1-trace-bench-design.md`. It is the authority on what to build and why. This plan decides the names, formats and order.

## Global Constraints

- **Branch and pull requests:**
  - Work on `prev-i/g1-trace`, created from `prev-i/g1-trace-design`, so the spec and this plan travel in the first pull request.
  - **PR A** is Tasks 1-4, into `main`. **PR B** is Tasks 5-7, stacked on A. **PR C** is Task 8, the baseline document.
  - Create every pull request with `gh pr create --repo Prev-I/Shareaza`.
  - Once a pull request is handed over, push nothing more to it. Follow-ups go in a new pull request.
- **Build flag:**
  - Every C++ line this work adds to the client is inside `#ifdef SHAREAZA_G1_TRACE`. That includes includes, settings, members and calls. The portable headers are the only exception, and the client includes them only under the flag.
  - A build without the flag compiles exactly the code `main` compiles today. The reviewer checks this as a named item.
- **No behaviour change:** nothing new is sent on the network, and no existing default changes. The settings default to off.
- **Privacy and the public repository:**
  - Raw traces and captures are never committed. `.gitignore` ignores `*.g1b`, `G1Trace*.bin` and `tools/g1-bench/runs/`.
  - Test fixtures are synthetic. They use documentation addresses only (`192.0.2.0/24`, `198.51.100.0/24`, `2001:db8::/32`).
  - Nothing committed names the owner's machines, network, router or addresses, or any directory outside this repository.
- **gtk-gnutella:**
  - Its location, binary and configuration directory are always command-line arguments.
  - None of its code is copied. The tool is written from the formats described here.
- **Clients:** neither client is ever left running on the network unattended.
- **Bench format, version 1**, the single on-disk format the tool reads:
  - **File:** the magic `47 31 42 45 4E 43 48 01` (`"G1BENCH"` and version `1`), then records.
  - **Record:**
    - `u64 LE` Unix time in milliseconds;
    - `u8` kind: `0` for a message, `1` for an annotation.
  - **Message**, after the kind byte:
    - a 19-byte header:
      - `flags`: `UDP 0x01`, `TCP 0x02`, `IPV4 0x04`, `IPV6 0x08`, `TO 0x10`, `CTRL 0x20`;
      - 16 bytes of the **peer's** address: IPv4 big-endian in the first 4 bytes, the rest zero;
      - the port as `u16 BE`;
    - then the Gnutella message: a 23-byte header (GUID 16, type 1, TTL 1, hops 1, payload length `u32 LE`) and the payload.
  - **Annotation**, after the kind byte: a `u16 LE` length, then that many bytes of UTF-8.
- **Annotation texts:** tab-separated, and the first field names the line. Tabs and line breaks inside a field become spaces.
  - `start	<client>	<version>`: written once each time a trace is opened.
  - `hit	<muid as 32 lowercase hex>	<ip>:<port>	<sha1 base32 or ->	<disposition>	<reason>	<name>`, where `<disposition>` is one of `shown`, `bogus`, `filtered`, `dropped`.
  - `stop	<dropped records>	<dropped bytes>`: written when a trace is closed.
  - `dump-disabled`: written by the capture helper when gtk-gnutella's dump stopped by itself.
- **Fixed values:**
  - the client queue cap is 8 MiB of records waiting to be written;
  - the writer wakes every 250 ms;
  - the helper's sanity cap on a Gnutella payload is 1 MiB;
  - `Gnutella1.TraceMaxSize` defaults to 100 MB, with a range of 1 to 100 MB.
- **Local Windows build** on the measurement host. `<windows-clone>`, `<windows-clone-wsl-path>` and `<msbuild>` are that host's paths. The Windows clone is never edited by hand; it is only overwritten from this branch.
  - Copy the branch into the clone:
    ```bash
    git push -f <windows-clone-wsl-path> HEAD:refs/heads/local/g1-trace
    "/mnt/c/Program Files/Git/cmd/git.exe" -C '<windows-clone>' checkout -q --detach local/g1-trace
    ```
  - Build, with `<Flag>` set to `true` or `false`:
    ```bash
    /mnt/c/Windows/System32/WindowsPowerShell/v1.0/powershell.exe -NoProfile -Command '
    Set-Location <windows-clone>
    $msb = "<msbuild>"
    nuget restore vc143\Shareaza.sln -MSBuildPath (Split-Path $msb) | Out-Null
    $env:CL = "/D_SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING /DRELEASE_BUILD=1"
    & $msb vc143\Shareaza.sln /nologo /m /v:m /t:Build /p:Configuration=Release /p:Platform=x64 /p:DefineConstants=BUILDFROMMSBUILD /p:G1Trace=<Flag>
    "exit=$LASTEXITCODE"'
    ```
  - **Passes when** the only error is `MSB8066` for `setup\Installer_143.vcxproj`, because Inno Setup is not installed on purpose.

## Review Focus

1. **The trace is turned off and on again in one session.** The file gets a `stop` line, then a new `start` line, and stays readable. On reopening, the client appends to the existing file and writes the magic only to an empty file. Task 2 tests a file with two `start`/`stop` pairs, and Task 3 step 6 checks it by hand.
2. **The trace file cannot be written**: the disk is full, or the file is locked by a reader. The client neither blocks nor crashes. It logs one warning, stops tracing, and counts what it could not write. Task 3 step 7.
3. **Rotation in the middle of a session.** No record is split between `G1Trace.old.bin` and `G1Trace.bin`, and the reader takes both in order. Task 1 tests record framing, Task 2 the two-file read, and Task 3 step 6 checks it with `TraceMaxSize` 1.
4. **IPv6 peers.** The `SOCKADDR_IN6` overload writes `IPV6` and the 16 address bytes, and the reader prints the address back. Tests in Tasks 1 and 2.
5. **Malformed traffic in the report**: a truncated hit, a hit without a trailer, a name that is not UTF-8, or a trace cut short because the client was killed. The tool counts the bad message, keeps going, and reports the count. It also reports the truncated tail. Tests in Tasks 2 and 6.

---

### Task 1: Portable record encoding and queue

**Files:**
- Create: `shareaza/G1BenchFormat.h`, `shareaza/G1BenchQueue.h`. Both are MFC-free and header-only, and carry the GPL header used by `ReceiveBudget.h`.
- Create: `tests/g1-trace/test_g1_trace.cpp`, `.github/workflows/g1-trace-test.yml`. The workflow is a copy of `receive-budget-test.yml`, with its paths changed to the two headers and the test.

**Interfaces:**
- Produces (namespace `G1Bench`):
  - `constexpr uint8_t kMagic[8]`;
  - `enum Flag : uint8_t { UDP = 0x01, TCP = 0x02, IPV4 = 0x04, IPV6 = 0x08, TO = 0x10, CTRL = 0x20 };`
  - `void AppendMagic(std::vector<uint8_t>& out);`
  - `void AppendMessage(std::vector<uint8_t>& out, uint64_t nTimeMs, bool bUDP, bool bOutgoing, const uint8_t* pAddr, size_t nAddrLen, uint16_t nPort, const uint8_t* pMessage, size_t nMessageLen);` Here `nAddrLen` is 4 or 16, `nPort` is in host order, and `pMessage` is the 23-byte header plus the payload.
  - `void AppendAnnotation(std::vector<uint8_t>& out, uint64_t nTimeMs, const std::string& sUtf8);` It cuts the text to at most 65535 bytes, at a UTF-8 character boundary.
  - `class Queue { public: explicit Queue(size_t nCapBytes); bool Push(std::vector<uint8_t>&& oRecord); void TakeAll(std::vector<std::vector<uint8_t>>& oOut); uint64_t DroppedRecords() const; uint64_t DroppedBytes() const; };`
    - It is guarded by a `std::mutex`.
    - `Push` returns false, and counts the drop, when the bytes waiting would pass the cap.

- [ ] **Step 1: Write the failing tests** in the style of `test_receive_budget.cpp`, with `Check(cond, name)`:
  - `magic`: `AppendMagic` gives exactly `47 31 42 45 4E 43 48 01`.
  - `ipv4 outgoing udp`: for `192.0.2.10`, port 6346, a 23-byte message, `bUDP` and `bOutgoing`, at time `0x0102030405060708`:
    - the size is `8 + 1 + 19 + 23` bytes;
    - the time bytes are `08 07 06 05 04 03 02 01`;
    - the kind is `00` and the flags are `0x15`;
    - the address is `C0 00 02 0A`, followed by 12 zero bytes;
    - the port is `18 CA`;
    - the message follows unchanged.
  - `ipv6 incoming tcp`: for `2001:db8::1`, the flags are `0x0A` and all 16 address bytes are kept.
  - `annotation`: `"start\tShareaza\t2.7"` gives kind `01`, length `12 00` (18 bytes), then the text.
  - `annotation cut`: 70000 bytes of `"é"` give a length of at most 65535 that is even, so no character is split.
  - `queue cap`: `Queue(100)` accepts 60 bytes, then refuses 50 bytes with `DroppedRecords()==1` and `DroppedBytes()==50`. After `TakeAll`, it accepts 50 bytes.
- [ ] **Step 2: Run, and check that it fails to compile:** `g++ -std=c++14 -Wall -Wextra -Werror -I shareaza -o /tmp/g1t tests/g1-trace/test_g1_trace.cpp && /tmp/g1t`. Expected: `G1BenchFormat.h: No such file`.
- [ ] **Step 3: Implement** both headers with the interfaces above.
- [ ] **Step 4: Run the same command.** Expected: `g1 trace: all tests passed`, exit 0.
- [ ] **Step 5: Commit:** `test: add the G1 bench record encoding and queue`.

### Task 2: Bench reader, Gnutella decoder and dump CLI

**Files:**
- Create in `tools/g1-bench/`:
  - `benchfmt.py`;
  - `gnutella.py`;
  - `dump.py`, the CLI;
  - `tests/__init__.py`, `tests/test_benchfmt.py`, `tests/test_gnutella.py`.
- Modify: `.gitignore` with the patterns in Global Constraints.
- Create: `.github/workflows/g1-bench-test.yml`. On `ubuntu-latest` it runs `python3 -m unittest discover -s tools/g1-bench/tests -t tools/g1-bench`. The paths are `tools/g1-bench/**` and the workflow file.

**Interfaces:**
- Produces, in `benchfmt.py`:
  - `MAGIC`;
  - `@dataclass Message(time_ms: int, flags: int, addr: str, port: int, raw: bytes)`, with properties `outgoing`, `udp` and `ipv6`;
  - `@dataclass Annotation(time_ms: int, text: str)`;
  - `@dataclass TraceRead(records: list, truncated_bytes: int)`;
  - `read_trace(paths: list[str]) -> TraceRead`:
    - it reads the files in order, and accepts the magic only at the start of each file;
    - a short tail sets `truncated_bytes` and ends that file;
    - a wrong magic raises `TraceFormatError`;
  - `encode_message(time_ms, outgoing, udp, addr: str, port, raw) -> bytes` and `encode_annotation(time_ms, text) -> bytes`, the same layout as Task 1.
- Produces, in `gnutella.py`:
  - the type constants `PING=0x00`, `PONG=0x01`, `BYE=0x02`, `QRP=0x30`, `VENDOR=0x31`, `VENDOR_STD=0x32`, `PUSH=0x40`, `QUERY=0x80`, `HIT=0x81`;
  - `parse_header(raw) -> Header(guid: bytes, type: int, ttl: int, hops: int, length: int)`;
  - `parse_query(payload) -> Query(text: str, urns: list[str])`;
  - `parse_hit(payload) -> Hit(ip: str, port: int, results: list[Result(name: str, size: int, sha1: str | None)], vendor: str | None, push: bool | None, servent_guid: bytes)`. It raises `MalformedMessage`.
  - `parse_vendor(payload) -> (vendor: str, selector: int, version: int)`;
  - `pong_vendor(payload) -> str | None`, read from the GGEP `VC` item;
  - `ggep_items(data) -> list[(id: str, value: bytes)]`.
- The push flag follows Shareaza's own parser, `QueryHit.cpp:1300-1310`: the trailer's second flag byte says whether `G1_QHD_PUSH` is meaningful, and the first gives its value. Names are decoded as UTF-8 with `errors="replace"`.
- `dump.py FILE...` prints one line per record: time, direction, transport, `addr:port`, then the type and summary, or the annotation text. It ends with a line giving the truncated tail.

- [ ] **Step 1: Write the failing tests.**
  - `test_round_trip_ipv4` and `test_round_trip_ipv6`: `encode_message` followed by `read_trace` returns the same fields. Use `192.0.2.10:6346` and `[2001:db8::1]:6346`.
  - `test_two_files_in_order`: two files, each with its own magic, read as `[a.bin, b.bin]`, keep the record order across both files.
  - `test_two_sessions_one_file`: `start`, a message, `stop`, `start`, a message, `stop` in one file give 6 records.
  - `test_truncated_tail`: a file cut 5 bytes into its last record gives all the earlier records and `truncated_bytes == 5`.
  - `test_bad_magic`: raises `TraceFormatError`.
  - `test_hit_decode`: a hand-built hit with 2 results, one carrying `urn:sha1:` in its extension block, vendor `RAZA`, and the push flag meaningful and set, decodes to those values.
  - `test_hit_without_trailer`: `push is None` and `vendor is None`.
  - `test_hit_truncated`: raises `MalformedMessage`.
  - `test_query_text`: query flags, then `"linux iso\0"`, gives `text == "linux iso"`.
  - `test_pong_vc`: a GGEP block holding `VC` = `GTKG` plus a version byte gives `"GTKG"`.
- [ ] **Step 2: Run the test command above.** Expected: fails with `ModuleNotFoundError: benchfmt`.
- [ ] **Step 3: Implement** `benchfmt.py`, `gnutella.py` and `dump.py`.
- [ ] **Step 4: Run the tests.** Expected: `OK`.
- [ ] **Step 5: Commit:** `feat: add the G1 bench reader and decoder`.

### Task 3: The trace in the client

**Files:**
- Create: `shareaza/G1Trace.h`, `shareaza/G1Trace.cpp`. Add both to `Shareaza_143.vcxproj` and `.filters`, next to `G1Packet.*`. The `.cpp` body is wrapped in `#ifdef SHAREAZA_G1_TRACE`.
- Modify:
  - `shareaza/Shareaza_143.vcxproj`: an `ItemDefinitionGroup Condition="'$(G1Trace)' == 'true'"` adds `SHAREAZA_G1_TRACE` to `ClCompile` `PreprocessorDefinitions`;
  - `shareaza/Settings.h` and `Settings.cpp`: in `sGnutella1`, `bool Trace;` and `DWORD TraceMaxSize;`, registered as `Add( _T("Gnutella1"), _T("Trace"), &Gnutella1.Trace, false );` and `Add( _T("Gnutella1"), _T("TraceMaxSize"), &Gnutella1.TraceMaxSize, 100*Mega, Mega, 1, 100, _T(" MB") );`. Both are under the flag;
  - `shareaza/Packet.cpp`: both `CPacket::SmartDump` overloads;
  - `shareaza/Shareaza.cpp`: `ExitInstance`;
  - `.github/workflows/msbuild.yml`: one extra matrix leg, `x64` `Release` with `/p:G1Trace=true`. The existing legs pass `/p:G1Trace=false`.
- Not modified: `release.yml`. Released installers are built without the flag.

**Interfaces:**
- Consumes `G1Bench::AppendMagic`, `AppendMessage`, `AppendAnnotation` and `Queue` from Task 1.
- Produces `class CG1Trace` and its global `G1Trace` (declared `extern` in `G1Trace.h`):
  - `void OnPacket(CG1Packet* pPacket, const SOCKADDR_IN* pHost, BOOL bUDP, BOOL bOutgoing);`
  - the same for `const SOCKADDR_IN6*`;
  - `void OnHit(const CQueryHit* pHit, LPCSTR pszDisposition, LPCSTR pszReason);`
  - `void Shutdown();`
- Behaviour:
  - `OnPacket` returns at once unless `Settings.Gnutella1.Trace` is on. Otherwise it serialises the message with `CG1Packet::ToBuffer` into a local `CBuffer`, stamps it with the Unix time in ms (from `GetSystemTimeAsFileTime`), and calls `Queue::Push`. It takes no lock other than the queue's.
  - The writer is a `std::thread` started at the first record. It wakes every 250 ms or on `Shutdown`, and then:
    - opens `Settings.General.UserPath + "\Data\G1Trace.bin"` for appending, writing the magic only if the file is empty, then `start	Shareaza	<version>`;
    - writes what `TakeAll` returns, whole records only;
    - rotates to `G1Trace.old.bin` before a record that would pass `TraceMaxSize`, then writes the magic and `start` again;
    - when the setting goes off, writes `stop	<n>	<bytes>` from the queue's drop counters and closes the file.
  - On a write or open error it logs one `MSG_ERROR`, stops tracing until the setting is turned off and on again, and counts what it discards as drops.
  - `Shutdown()` drains the queue, writes `stop` and joins the thread. It is called in `CShareazaApp::ExitInstance` before `Network.Clear()`.
- In `CPacket::SmartDump`, after the three member assignments: `#ifdef SHAREAZA_G1_TRACE if ( m_nProtocol == PROTOCOL_G1 ) G1Trace.OnPacket( static_cast< CG1Packet* >( this ), pAddress, bUDP, bOutgoing ); #endif`.

- [ ] **Step 1: Check the paths** (spec § 1). Confirm that every G1 send and receive reaches `SmartDump`: `G1Neighbour.cpp:235` and `:339`, `G1Packet.cpp:541`, `Datagrams.cpp:450`, `:523`, `:562`, `:647`. Search for other `CG1Packet` sends, for example `Datagrams.Send` callers with a `CG1Packet`. Record any gap in the pull request body, and add a `SmartDump` call only where one is missing.
- [ ] **Step 2: Implement** the files and edits above.
- [ ] **Step 3: Build without the flag** (`<Flag>` = `false`). Expected: `exit=1`, with `MSB8066` the only error.
- [ ] **Step 4: Build with the flag** (`<Flag>` = `true`). Same expected result.
- [ ] **Step 5: Run it.**
  - Install the flagged build on the measurement host.
  - In Advanced settings, set G1 on, G2, eD2k, BitTorrent and DC++ off, and `Gnutella1.Trace` on.
  - Connect for 5 minutes, then close the client.
  - Run `python3 tools/g1-bench/dump.py <Data>/G1Trace.bin`. Expected:
    - a `start` line;
    - pings, pongs and a QRP from at least one ultrapeer;
    - a closing `stop	0	0`;
    - `truncated 0`.
- [ ] **Step 6: Turning off and on, and rotation** (Review Focus 1 and 3).
  - Turn `Trace` off and on again while connected: `dump.py` shows `stop` then `start`, and no errors.
  - Set `TraceMaxSize` to 1 and stay connected until `G1Trace.old.bin` appears. Then `dump.py G1Trace.old.bin G1Trace.bin` reads both with `truncated 0`.
- [ ] **Step 7: A write error** (Review Focus 2). With the client tracing, open `G1Trace.bin` in another process with no sharing, for example PowerShell `[IO.File]::Open(path,'Open','Read','None')`, and wait 2 seconds. Expected:
  - one `MSG_ERROR` in the System window;
  - the client stays responsive;
  - the network keeps running.

  Release the file, then turn `Trace` off and on: tracing resumes.
- [ ] **Step 8: Commit:** `feat: trace G1 traffic to a file in builds with SHAREAZA_G1_TRACE`.

### Task 4: Hit dispositions

**Files:**
- Modify the decision points for G1 hits under the flag. They start at:
  - `G1Packet.cpp:854-881` (UDP hits) and `CG1Neighbour::OnHit` (`G1Neighbour.cpp:1362`): `dropped` with reason `security` or `invalid`, and `bogus`;
  - `CMatchList::AddHits` (`MatchObjects.cpp:201`, `:264-268`): `bogus` with reason `schema`;
  - the window filter test (`MatchObjects.cpp:853`): `filtered` with reason `window-filter`;
  - otherwise `shown`.
- Only hits with `m_nProtocol == PROTOCOL_G1` whose `m_oSearchID` belongs to a local search are recorded.

**Interfaces:**
- Consumes `G1Trace.OnHit` from Task 3, which formats the `hit` annotation from Global Constraints.
- A hit that reaches more than one point is recorded once, at the last point it reaches.

- [ ] **Step 1: Map the path.** List every point where a G1 hit for a local search is discarded or hidden, with file and line, in the pull request body. Where two outcomes cannot be told apart, use the broader label (spec § 2).
- [ ] **Step 2: Implement** the `OnHit` calls.
- [ ] **Step 3: Build** with and without the flag, as in Task 3. Same expected result.
- [ ] **Step 4: Run it.** Use the flagged build with `Trace` on, search for `linux` on G1 for 2 minutes, then close the client. Expected from the `hit` lines of `dump.py G1Trace.bin`:
  - one `hit` line per result the window shows, all with the search's MUID;
  - the number of `shown` lines equals the window's result count;
  - with the window filter hiding something (for example a minimum size), `filtered` lines appear.
- [ ] **Step 5: Commit:** `feat: record the fate of each G1 hit in the trace`.
- [ ] **Step 6: Open PR A** (Tasks 1-4) and hand it over. The body lists:
  - the build commands;
  - the Step 1 lists from Tasks 3 and 4;
  - the named review item "an unflagged build compiles the same code as `main`".

### Task 5: gtk-gnutella capture helper

**Files:**
- Create: `tools/g1-bench/gtk_capture.py`, `tools/g1-bench/tests/test_gtk_capture.py`.

**Interfaces:**
- Consumes `encode_message` and `encode_annotation` from Task 2.
- Produces `convert_stream(read: Callable[[int], bytes], write: Callable[[bytes], None], now_ms: Callable[[], int]) -> CaptureStats(records: int, out_of_step: bool)`. For each record it:
  - reads 19 header bytes, then 19 more if the first has `TO` set, and keeps the `TO` header (or the only one);
  - reads 23 bytes of Gnutella header and the payload whose length is in bytes 19-22;
  - writes one message record stamped `now_ms()`.

  A length above 1 MiB, or end-of-file inside a record, sets `out_of_step` and stops the conversion. A clean end-of-file at a record boundary returns normally.
- CLI: `gtk_capture.py --gtkg BIN --config-dir DIR --out FILE`. It:
  - creates `packets_rx.dump` and `packets_tx.dump` in `DIR` as FIFOs;
  - checks through `BIN --shell` that `dump_rx_addrs`, `dump_tx_from_addrs` and `dump_tx_to_addrs` are empty, and refuses to start otherwise;
  - writes the magic and `start	gtk-gnutella	<version>`;
  - turns on `dump_received_gnutella_packets` and `dump_transmitted_gnutella_packets`;
  - converts both FIFOs in two threads into `FILE`, under a lock so records stay whole.

  On Ctrl-C it turns both properties off and writes `stop	0	0`. If a dump property goes off by itself, which it checks every 10 s, it writes `dump-disabled`. Read the shell's command syntax in `src/shell/` of the given gtk-gnutella checkout.

- [ ] **Step 1: Write the failing tests:**
  - `test_rx_record`: one 19-byte header, 23 bytes and a 5-byte payload give one record with `outgoing == False`.
  - `test_tx_record_drops_from`: a `TO` header, a `FROM` header with `198.51.100.7`, and a message give one record whose address is the `TO` header's and whose `outgoing == True`.
  - `test_ctrl_kept`: `TO|CTRL` flags survive.
  - `test_oversize_out_of_step`: a payload length of `0x00200000` gives `out_of_step == True` and nothing written for that record.
  - `test_eof_mid_record`: `out_of_step == True`, and the earlier records are kept.
- [ ] **Step 2: Run the unit tests.** Expected: `ModuleNotFoundError: gtk_capture`.
- [ ] **Step 3: Implement** `gtk_capture.py`.
- [ ] **Step 4: Run the unit tests.** Expected: `OK`.
- [ ] **Step 5: Try it.**
  - Build gtk-gnutella topless (`./build.sh --topless`) in its own checkout, then start it as a leaf that shares nothing.
  - Run the helper for 5 minutes, then Ctrl-C.
  - Run `dump.py FILE`. Expected: `start`, pongs from ultrapeers with vendor `GTKG` or others, `stop`, `truncated 0`.
- [ ] **Step 6: Commit:** `feat: convert gtk-gnutella packet dumps to the bench format`.

### Task 6: Report

**Files:**
- Create: `tools/g1-bench/report.py`, `tools/g1-bench/tests/test_report.py`.

**Interfaces:**
- Consumes `read_trace` (Task 2), the `gnutella.py` parsers (Task 2), and the slots file from Task 7: JSON, `[{"query": str, "start_ms": int, "end_ms": int}]`, with times in each client's own Unix ms.
- Produces `build_report(shareaza: TraceRead, gtkg: TraceRead, slots: list[dict], notes: list[str]) -> str`, the Markdown. The CLI is `report.py --shareaza F... --gtkg F... --slots S --out R.md [--note TEXT]...`.
- Rules:
  - **Logical query:** an outgoing `QUERY` inside a slot belongs to that slot when its text, case-folded and split on whitespace, gives the same word set as the slot's query. Other outgoing queries in the slot are counted as `unmatched queries`.
  - **Hits:** a hit belongs to the slot whose matched MUIDs include its GUID.
  - **Per slot and client:** sends, hits, distinct files (SHA1 when present, otherwise case-folded name and size), distinct responding hosts, firewalled responders (`push is True`), hits by `TCP` or `UDP`, time from the first send to the first hit, and hits in 10-second windows from the first send.
  - **Per session:** ultrapeers connected (distinct TCP peers with traffic) per minute, vendor codes from pongs and hits, and vendor-message `(vendor, selector, version)` counts received. For Shareaza, the disposition totals from `hit` annotations, plus malformed-message and truncated-byte counts.
  - **Ratios:** per slot, Shareaza ÷ gtk-gnutella for distinct files and distinct hosts. Show `n/a` when gtk-gnutella got zero.
  - **No addresses:** neither IP addresses nor GUIDs appear in the output.
  - **Notes:** each `--note` goes first, under `## Conditions`.

- [ ] **Step 1: Write the failing tests** on synthetic traces built with `encode_message`:
  - `test_grouping`: a slot `"Linux ISO"` with Shareaza sending `"linux iso"` twice (2 MUIDs) and gtk-gnutella once gives sends `2` and `1`, and hits to both MUIDs counted together.
  - `test_unmatched`: a SHA1-only query in the slot counts as `unmatched queries: 1`.
  - `test_distinct_files`: two hits with the same SHA1 from two hosts give distinct files `1` and hosts `2`.
  - `test_ratio_na`: gtk-gnutella with zero files gives `n/a`.
  - `test_malformed_counted`: a truncated hit increases `malformed` by 1, and the other hits are still counted (Review Focus 5).
  - `test_no_addresses`: the report contains none of the IP strings used in the fixtures and no 32-hex GUID.
  - `test_dispositions`: 3 `shown` and 1 `bogus` give those totals.
- [ ] **Step 2: Run the unit tests.** Expected: `ModuleNotFoundError: report`.
- [ ] **Step 3: Implement** `report.py`.
- [ ] **Step 4: Run the unit tests.** Expected: `OK`.
- [ ] **Step 5: Commit:** `feat: report G1 search metrics for Shareaza and gtk-gnutella`.

### Task 7: Driver, query list and procedure

**Files:**
- Create in `tools/g1-bench/`: `drive.py`, `queries.txt`, `README.md`, `tests/test_drive.py`.

**Interfaces:**
- Produces the slots file consumed by Task 6. The CLI is `drive.py --queries queries.txt --spacing SECONDS --gtkg BIN (--shareaza-exe PATH | --manual) --out slots.json`.
- For each query, in order, `drive.py`:
  - records `start_ms`;
  - starts the search in both clients: `search add <query>` in gtk-gnutella; in Shareaza, the method chosen in Step 1, or with `--manual`, it prints `TYPE NOW: <query>` and waits for Enter;
  - sleeps `--spacing`;
  - records `end_ms`.
- `queries.txt` holds one query per line and `#` comments: about 20 queries mixing common media keywords, Linux-distribution and freely licensed file names, and a few rare terms (spec § 4).

- [ ] **Step 1: Choose how to drive Shareaza** (spec § 3.2). Try `Shareaza.exe "magnet:?kt=linux%20iso"` against the running client.
  - If it starts a G1 search with no click, use it.
  - Otherwise try `/remote/search` with `Remote.Enable` on and a long random password, only for the test, and turn `Remote.Enable` off afterwards.
  - If neither works unattended, `--manual` is the method.

  Record the result in `README.md`.
- [ ] **Step 2: Find the spacing.** Read gtk-gnutella's search rate limit and leaf ultrapeer-count properties in its source. Choose a spacing that respects both clients' limits, at least 60 s. Record the properties and the spacing in `README.md`.
- [ ] **Step 3: Write the failing test.** `test_slots`: with the clock and the two starters replaced by fakes, 3 queries at spacing 10 give 3 slots, 10 s long, in order, with both starters called once per query.
- [ ] **Step 4: Run the unit tests.** Expected: `ModuleNotFoundError: drive`.
- [ ] **Step 5: Implement** `drive.py` and `queries.txt`.
- [ ] **Step 6: Run the unit tests.** Expected: `OK`.
- [ ] **Step 7: Write `README.md`**, the procedure from spec § 4:
  - host prerequisites: two forwarded ports, TCP and UDP, one per client, and WSL mirrored networking or an equivalent forward;
  - the reachability check, through Shareaza's *Help → Connection test* and gtk-gnutella's firewall status;
  - client setup, including the same ultrapeer count, `Gnutella1.NumHubs` and gtk-gnutella's property from Step 2;
  - warm-up and its limit;
  - the run, with the commands for `gtk_capture.py`, `drive.py` and `report.py`;
  - the session rules from spec § 4;
  - "never leave either client running unattended".
- [ ] **Step 8: Commit:** `docs: add the G1 bench driver and procedure`.
- [ ] **Step 9: Open PR B** (Tasks 5-7), stacked on PR A, and hand it over.

### Task 8: Baseline

**Files:**
- Create: `docs/g1-bench/<date>-baseline.md`.

- [ ] **Step 1: Run three sessions** that count, at different times of day, following `tools/g1-bench/README.md`, with a flagged build of `main` taken once PR A is merged. Keep the raw files in `tools/g1-bench/runs/`, which is ignored.
- [ ] **Step 2: Write the report.**
  - For each session, add `report.py` output, with the session's conditions as `--note` lines: reachability, ultrapeer counts, warm-up time and drops. Sessions that do not count appear in an appendix.
  - Write a summary: the median and quartiles of the two ratios over all queries and the three sessions.
  - Add a short reading: where Shareaza falls behind, and which of OOB, GUESS, query status or vendor messages the data points at.
- [ ] **Step 3: Check privacy:** `grep -E '([0-9]{1,3}\.){3}[0-9]{1,3}|[0-9a-f]{32}' docs/g1-bench/*.md` finds nothing.
- [ ] **Step 4: Commit:** `docs: record the G1 search baseline`. Then open PR C and hand it over.
