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
