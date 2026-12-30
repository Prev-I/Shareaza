# Client scenarios

Checks of a running client that no unit test can make. Python 3 and its standard library are enough.
[The design](../../docs/design/2026-12-30-client-scenarios-design.md) says why each scenario works as it does.

| Scenario | Before the client starts | Check |
|---|---|---|
| Saved host cache | `hostcache_scenario.py prepare FILE` writes `Data\HostCache.dat` of the client's profile | after the client closed: `hostcache_scenario.py check FILE` |
| Text of an incoming query | `query_scenario.py prepare DIR` writes a file into the shared folder `DIR` | `query_scenario.py check PORT`, started before the client, which then gets the link `shareaza:host:127.0.0.1:PORT` |

`check` prints what it found and exits with 1 when the client is wrong or does not answer in time.

The settings each scenario needs are in the design. Never run them on a profile you use: the first
one replaces the host cache.

The tools' own tests run on Linux: `tests/run.sh client-scenarios`.

## On a runner

`Run-Scenarios.ps1` prepares a profile for each scenario, starts and closes the installed client and
runs both checks. `msbuild.yml` runs it on each x64 Release build through `client-scenarios.yml`,
which can also be started by hand with the ID of a build run. The script replaces the user's
Shareaza settings, empties two of the installed files and changes the firewall, and puts nothing
back. So it refuses to run anywhere but on a GitHub-hosted runner, unless
`SHAREAZA_DISPOSABLE_PROFILE` is 1: set that only in a virtual machine you throw away.

To add a scenario:

1. Write a script with the commands `prepare` and `check`, and its tests in `tests/`, test-first.
2. Add a section to `Run-Scenarios.ps1` with its own folder and settings.
3. Break the fix it checks in a local build, and quote the run that fails in the pull request. Not
   for a security fix: see `AGENTS.md` § *Public texts*.
