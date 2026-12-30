# Design documents

A design records what was decided for a piece of work, who decided it, and which options were
rejected. `AGENTS.md` § *Design documents and plans* says how a design is named and when its plan
is removed.

A design describes the work as it was decided on its date. Only its status line changes afterwards. Where
a later document changed something, the table names it. The release rules are in
[`docs/RELEASING.md`](../RELEASING.md), whatever an older design says about version numbers.

| Date | Design | Status |
|---|---|---|
| 2026-10-26 | [HTTPS downloads over Schannel](2026-10-26-schannel-https-design.md) | Shipped in `v2.7.10.6-previ.4` |
| 2026-11-08 | [previ.5: nothing sent that the user did not choose, and version 2.7.11.0](2026-11-08-previ5-privacy-design.md) | Shipped in `v2.7.11.0-previ.5` |
| 2026-11-08 | [previ.6: reviewer follow-ups, README, and version 2.7.11.1](2026-11-08-previ6-followups-design.md) | Shipped in `v2.7.11.1-previ.6` |
| 2026-11-09 | [previ.7: real release builds, safer update notices, caches, and version 2.7.11.2](2026-11-09-previ7-design.md) | Shipped in `v2.7.11.2-previ.7` |
| 2026-11-10 | [previ.8: verifiable releases, deferred minor fixes, and version 2.7.11.3](2026-11-10-previ8-design.md) | Shipped in `v2.7.11.3-previ.8` |
| 2026-11-14 | [Local hang and crash diagnostics](2026-11-14-local-hang-diagnostics-design.md) | Shipped in `v2.7.11.4-previ.9` |
| 2026-11-15 | [About dialog: full history and restored characters](2026-11-15-about-history-design.md) | Shipped in `v2.7.11.5-previ.10` |
| 2026-11-15 | [Current country data: DB-IP via Debian, libGeoIP 1.6.12](2026-11-15-geoip-dbip-design.md) | Shipped in `v2.7.11.5-previ.10` |
| 2026-11-16 | [previ.10: subscribable IP lists, current bogon checks, deferred fixes, and version 2.7.11.5](2026-11-16-previ10-design.md) | Shipped in `v2.7.11.5-previ.10` |
| 2026-11-19 | [previ.11: the update download bypasses IP filtering, deferred fixes, and version 2.7.11.6](2026-11-19-previ11-design.md) | Shipped in `v2.7.11.6-previ.11` |
| 2026-11-30 | [Gnutella 1 traffic trace and gtk-gnutella comparison](2026-11-30-g1-trace-bench-design.md) | Merged in #59 and #60, the baseline in #61. Published releases leave the trace out: `release.yml` never builds it. Two details changed later: `msbuild.yml` builds one leg with the trace, and the baseline used one session, not three |
| 2026-12-18 | [G1 bench: paired comparison and acceptance criteria](2026-12-18-g1-bench-acceptance-design.md) | Merged in #212. The procedure is [`tools/g1-bench/README.md`](../../tools/g1-bench/README.md), section 8 |
| 2026-12-19 | [Reachability from outside: what counts as proof](2026-12-19-reachability-proof-design.md) | Shipped in `v2.8.0.0-previ.16` (#196) |
| 2026-12-19 | [Gnutella connect-back: asking for and answering a reachability test](2026-12-19-g1-connect-back-design.md) | Shipped in `v2.8.0.0-previ.16` (#216) |
| 2026-12-30 | [Out-of-band query hits on Gnutella](2026-12-30-g1-oob-design.md) | Proposed (#238). Measured with gtk-gnutella before anything is built |
| 2026-12-30 | [Scenarios on the built client](2026-12-30-client-scenarios-design.md) | Tools and workflow written (#265). How to run them and add one: [`tools/client-scenarios/README.md`](../../tools/client-scenarios/README.md) |

## Gnutella (G1) documents outside this directory

The 2.8 line's working documents are in `docs/g1/`, and the bench's measurements in
`docs/g1-bench/`.

| Document | What it is |
|---|---|
| [`docs/g1/2026-12-18-g1-coverage.md`](../g1/2026-12-18-g1-coverage.md) | Which G1 features Shareaza has, compared with gtk-gnutella |
| [`docs/g1/2026-12-06-guess-design.md`](../g1/2026-12-06-guess-design.md) | The design of client-side GUESS, shipped in `v2.8.0.0-previ.16`. It stays there because code and tools point to it |
| [`docs/g1/2026-12-06-coupling-map.md`](../g1/2026-12-06-coupling-map.md) | Where the G1 code depends on the other networks, and the order in which to separate it |
| [`docs/g1-bench/2026-12-05-baseline.md`](../g1-bench/2026-12-05-baseline.md) | The first measurement of Shareaza's G1 search beside gtk-gnutella's |
