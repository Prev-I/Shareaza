# Scenarios on the built client

Date: 2026-12-30. Issue: #265. Status: tools and workflow written.

The g++ tests check the rules in the headers. This work checks, on a running client, that the MFC
code applies them. The first two scenarios cover the saved host cache (#230, #234) and the text of
incoming Gnutella queries (#229, #233).

## Parts

| Part | Where | Tested by |
|---|---|---|
| Reader and writer of `HostCache.dat` | `tools/client-scenarios/hostcache.py` | `tests/run.sh client-scenarios` |
| Scenario 1, host cache | `tools/client-scenarios/hostcache_scenario.py` | the same |
| Local Gnutella peer | `tools/client-scenarios/peer.py` | the same |
| Scenario 2, query text | `tools/client-scenarios/query_scenario.py` | the same |
| Profile, start, stop and checks on Windows | `tools/client-scenarios/Run-Scenarios.ps1`, `.github/workflows/client-scenarios.yml` | the workflow itself |

Each scenario has two commands, `prepare` and `check`. `check` exits with 1 and says what is wrong,
or what it was waiting for when its time ran out. The Python code uses the standard library only
and takes the message decoder from `tools/g1-bench/gnutella.py`.

## Scenario 1: the saved host cache

The prepared file has seven records, one for each list the client keeps, and an eighth of a protocol
that has no list, in second place. Every record has two hosts. The client starts with every network
off and with `Connection.AutoConnect` off, so its network never runs and no host is contacted,
pruned or added. After it closes, the file must have seven records in the client's order, each with
its own two hosts. A file that is still the prepared one is reported separately: the client did not
save.

Decisions:

- **The records are not in the client's order,** so a client that goes by a record's place in the
  file fails too.
- **No list is left empty.** The client fills most empty lists from its default servers.
- **The hosts are in 192.0.2.0/24,** which is reserved for documentation.
- **The check is membership:** which address and port is in which list.

## Scenario 2: the text of an incoming query

The scenario's own peer is a Gnutella ultrapeer that listens on 127.0.0.1, and the client connects to
it as a leaf. The shared file's name has an ASCII word and a word with other letters.

The peer first asks for the ASCII word, again and again until the file is found. That shows that the
client runs, is connected, hashed the file and answers queries. Only then does it ask for the other
word, in UTF-8. So a failure says which of the two went wrong, and a slow start is not taken for a
wrong text. The hit is recognised by the file's SHA-1.

Two more checks keep a wrong client or a wrong profile from passing. The hit for the ASCII word must carry the
file's name in ANSI: a name in UTF-8 means that `Gnutella1.QueryHitUTF8` is on or that the machine's ANSI
code page is UTF-8, and either would hide the fault. And a query with a third word, which has other
letters too and is not in the name, must find nothing.

**A link makes the client connect.** The peer starts first, then the client, with
`shareaza:host:127.0.0.1:PORT` on its command line. `PORT` is not the client's own `Connection.InPort`. The
profile needs, beside the settings of the next two sections:

| Setting | Value | Why |
|---|---|---|
| `Settings.AlwaysOpenURLs` | 1 | the link needs no click |
| `Connection.IgnoreOwnIP` | 0 | by default the client opens no Gnutella connection to its own machine |
| `Gnutella.SpecifyProtocol` | 0 | such a link names Gnutella2, and the peer speaks Gnutella only |
| `Gnutella1.EnableAlways` | 1 | |
| `Gnutella1.QueryHitUTF8` | 0 | the text of a query must not depend on it |
| `Connection.AutoConnect` | 0 | the link connects; nothing else should |
| `Downloads.CompletePath` | the folder given to `prepare` | a client with no saved library shares it |

The link also switches Gnutella2 on until the client closes. With no host and no cache to ask, that
network has nobody to contact.

## The profile

Each start has a new profile folder and its settings are written to the registry beforehand, so no earlier
run is needed. A client that has run has saved a host cache and a discovery list. For a start
without dialogs: `Settings.FirstRun` 0, `Windows.RunWizard`, `Windows.RunWarnings` and `Windows.RunPromote` 1, and
`Settings.Upgrade` 0, or the client copies its installer into the shared folder.
`Settings.CloseMode` 1 makes the client exit when its window is closed, and `Connection.RandomPort` 0
keeps its port away from the peer's.

In a trial on a Windows PC on 2026-12-30 both scenarios passed with these settings, on the released
2.8.0.0 (x64) with emptied default lists.

## No contact outside the runner

Three measures work together:

1. The profile turns the other networks off, with the update check, UPnP, the DHT and
   `Connection.EnableMulticast`.
2. The client's default lists, `DefaultServices.dat` and `DefaultServers.dat`, are emptied, so it
   knows no web cache and no server.
3. Windows Firewall rules block the traffic of `Shareaza.exe` with other machines, both ways. They
   are the backstop for the first two. The script first shows on a copy of curl that the outgoing
   rule works on the runner.

Windows services look up names and search for UPnP devices on behalf of a program, and the rules do
not cover those. Only the first two measures prevent them: the profile and the empty lists leave the
client no name to look up but the runner's own.

The script also lists the client's TCP connections while a scenario runs and fails when one leaves
the machine. It does not see UDP, nor a connection that opens and closes between two looks, so this
is only an additional check.

## The build under review

`msbuild.yml` already builds each pull request that changes code, and uploads the x64 Release
installer. The scenarios are a reusable workflow, `client-scenarios.yml`, that a second job of
`msbuild.yml` calls once the builds have passed. It installs that artifact, and can also be started by
hand with the ID of a run whose installer it takes.

Rejected:

- **A build of its own:** about eight more minutes of a Windows runner for the same bytes.
- **A step in the oracle's workflow:** its runs take 17 and 25 minutes and test released builds.
- **`workflow_run` after the build:** its result does not show in the pull request.

## Starts and time limits

Each scenario has its own start and its own profile: the first needs every network off, and the
second needs Gnutella on. The first closes the client after 15 s. Every wait has a limit: 180 s for the client to start, connect and share the
file, 20 s for one answer, and the oracle's repeated `taskkill` without `/F` to close it. In the
trial the second scenario passed 26 s after the start, and the client closed at the first request.

## Proof

Before the workflow is merged, each scenario must fail on a build in which one of the fixes it names is
broken on purpose, one at a time. The pull request will quote those runs.
