# Releasing

How a release of this fork is made, what its files look like, and how to check a download. A
future change that adds hash checking to the client's updater should read this first.

## Asset contract

Each release has these assets:

- One installer per platform, named `iShareaza_<version>_<Win32|x64>_Release_<YYYY-MM-DD>.exe`.
- One symbols archive per platform, named like the installer with `_symbols_` in place of `_Release_` and `.zip` in place of `.exe`:
  `iShareaza_<version>_<Win32|x64>_symbols_<YYYY-MM-DD>.zip`. The name must never contain `Release`,
  because the update check takes the first asset whose URL has the platform and `Release` in it. It holds the PDB files of the
  binaries that build produced and the installer ships, flat, and nothing else.
  [DIAGNOSTICS.md](DIAGNOSTICS.md) says how to open a dump against it.
- `SHA256SUMS.txt`, in `sha256sum` format: lowercase hex, two spaces, the file name. It lists
  every installer and every symbols archive.

The update check finds the installer by the word `Release` and the platform in its URL. Names must
keep that form.

## Version lines

Releases come in version lines, one per network: 2.8 Gnutella, 2.9 eD2k and Kad, 2.10 BitTorrent,
2.11 Gnutella2, 2.12 Direct Connect. A line is released in stages. Every line has a first stage,
`2.<minor>.0`, and may have later ones, `2.<minor>.1` and so on. Each stage is a GitHub milestone
that says what the stage must reach before it closes. The first stage's milestone keeps the
line's name, *2.8 Gnutella* for stage 2.8.0. A later stage's milestone carries its number,
*2.8.1 Gnutella*.

- The third number is the stage, and the fourth counts the releases within it. The first release
  of a line is `2.<minor>.0.0`, such as 2.8.0.0. Another release of the same stage raises the
  fourth number, to 2.8.0.1. The first release of the next stage is 2.8.1.0.
- Versions only go up: the update check reads only the latest release (`releases/latest`) and
  offers it only to a client with a lower version. A 2.8.1 release published after 2.9.0.0 would
  reach no 2.9 client, and would hide 2.9.0.0 from the clients below it. So every stage of a line
  is released before the first release of the next line.
- The tags keep counting `previ.N` across lines. The 2.7.11 maintenance release was
  `v2.7.11.10-previ.15`; `v2.8.0.0-previ.16` was the first Gnutella release.
- A published release is never made again under the same number; a discarded draft does not count.
- A release's scope is the pull requests merged between the previous tag and this one, not a
  milestone. Work for another stage or line ships in the first release tagged after it merges,
  whatever its milestone.
- Do not retitle a release: the update check reads the version from the first digits of its title.
- The update check compares the four numbers as integers, so 2.10 is newer than 2.9. The G1
  vendor field holds the minor number in 4 bits, so lines can go up to 2.15.
- Other clients are told the version in narrow fields. eDonkey2000 has 3 bits for the third
  number, and a higher one is sent as 7. A BitTorrent peer ID has one character for each number,
  which counts up to 35. Keep the third number at 7 or less and the fourth at 35 or less, so a
  line has at most eight stages and a stage at most 36 releases.
- The 2.8 line's first release, 2.8.0.0, needs a **pass** of the G1 bench's paired comparison:
  its release candidate against the last 2.7 release (`tools/g1-bench/README.md`, section 8). A
  regression blocks the release. After three inconclusive pairs the owner may release without a
  pass, with the reason written in the release notes. 2.8.0.0 was released after one inconclusive
  pair, as an exception the owner made; its notes give the result and the reason.

## Hashes for a future client check

Each asset has a `digest` field in the releases API, in the form `sha256:<hex>`. GitHub records it
for every asset uploaded since June 2025. A client would read it from `releases/latest`, in
`assets[]`. The client already parses that response.

Only for a release published under immutability is the digest guaranteed to describe the file
served. So previ.8 is the first release a hash-checking client could rely on.

A hash check protects against a corrupted or substituted download,
not a compromised GitHub account. A compromised account could publish a new release with
matching digests. The attestations are for people. A client would not check Sigstore bundles.

## Repository settings

Set through the REST API, and recorded here so they can be checked later.

| Setting | How | Effect |
|---|---|---|
| Immutable releases | `PUT /repos/gnutella2-community/Shareaza/immutable-releases` | On publish, the assets and the tag are locked and GitHub signs a release attestation. Title and notes stay editable. Earlier releases are unaffected. A deleted immutable release's tag can never be used again. |
| Tag ruleset `release-tags` | `POST /repos/gnutella2-community/Shareaza/rulesets`, target `tag`, include `refs/tags/v*`, rules `deletion`, `update`, `non_fast_forward`, no bypass actor | Release tags cannot be deleted or moved. Creating them stays open. |
| Issues | `PATCH /repos/gnutella2-community/Shareaza` with `has_issues` set to true | Users can report problems. |
| Private vulnerability reporting | `PUT /repos/gnutella2-community/Shareaza/private-vulnerability-reporting` | Security reports arrive privately, as [SECURITY.md](../SECURITY.md) asks. |

The ruleset has no bypass actor. To move or delete a release tag,
the owner switches the ruleset off in Settings first, then switches it on again.

## Releasing

0. Refresh the country data: run the `GeoIP refresh` workflow (`geoip-refresh.yml`) on `main`.
   If it pushed a branch `prev-i/geoip-<version>`, open the pull request from it and merge it
   before tagging; if it reports the data as current, there is nothing to do. A release that
   carries a refresh says so in its notes.
1. Raise the version in a pull request of its own, which changes the four version lines in
   `shareaza/Shareaza.rc` (`AGENTS.md` § *Branches, pull requests, releases*). The `version-check`
   test fails when the four lines differ or a number is over its limit. When the pull request is
   merged, update a checkout of `main` and check the tag against it:
   `python3 -I tests/version-check/check_version_lines.py --tag v<version>-previ.N`.
   Then push the annotated tag `v<version>-previ.N`.
2. `release.yml` builds both installers and both symbols archives, attests them and creates a draft
   release.
3. Run the Windows oracle on the draft's build: `oracle-windows.yml` by `workflow_dispatch`, with
   `build_run` set to the ID of the `release.yml` run. The Wine oracle reads published releases
   only, so it waits for step 7. This is the last gate: after publication nothing can be replaced.
4. Write the release notes. The first paragraph is plain ASCII, about 330 characters. Older clients
   show the notes raw and do not log them safely, so the reviewer checks them against the owner's
   release-notes checklist, and for any disclosure of the security audit's withheld detail. To
   replace the draft's notes through the API, send `tag_name` together with `body`: a change that
   leaves it out resets the draft's tag to `untagged-...`. Check the draft's `tag_name` again
   before step 5.
5. The owner publishes the release.
6. `verify-release.yml` must pass (see below).
7. Run both oracles against the release (`oracle-windows.yml` and `oracle-wine.yml`, with
   `release_tag`), then open the kits pull request. It points the test kits at the new release:
   the tag in `oracle-windows.yml` (the input's default and the install step's fallback), the
   pinned tag and hash in `docs/oracle-windows/Install-Shareaza.ps1`, the release named in
   `docs/ORACLE.md`, `docs/oracle-windows/README.md` and `docs/SECURITY-AUDIT.md`, and the example
   in `.github/ISSUE_TEMPLATE/bug_report.yml`.
8. Update the packages. Run `packaging-test.yml` by `workflow_dispatch` with the input `tag`
   set to the new tag. It renders the release with `packaging/render.py`, which refuses a draft
   or a prerelease, and installs and removes each package. When it passes, the owner submits the
   files from its `rendered-<tag>` artifact as [packaging/README.md](../packaging/README.md)
   describes: a winget pull request, a Chocolatey push, and a commit of the Scoop manifest to
   `gnutella2-community/scoop-bucket`.

If the build or the draft is bad before publication: switch the ruleset off, delete the draft and
the tag, fix it through a pull request, tag again, switch the ruleset on. Nothing was published,
so the tag name is not lost.

A draft that is never published leaves its attestation behind. It attests a file that was really
built, so it is harmless, but its installers must not be handed out.

## After publication

A defect found after publication means the next previ.N, never a replaced asset. Add a note to
the release that names the fixed release.

`verify-release.yml` runs when a release is published, and by `workflow_dispatch` with the input
`tag`. It downloads the installers, the symbols archives and `SHA256SUMS.txt`, and then, for every
file listed in the manifest, checks the file against the manifest and against the asset's `digest`,
checks its build attestation, and runs `gh release verify-asset`. It also runs
`gh release verify`. The attestation and verify checks are retried
for about 5 minutes, because the release attestation can appear shortly after publication.

For a release up to previ.15 it looks for the build attestation under `Prev-I`, the owner at the
time, and skips the release attestation (§ *Verifying a download*).

A failure is a signal, not a verdict. Look at which check failed:

- The files are wrong: make the next `previ.N` and add a note to the release.
- The tooling or the timing is at fault: run the workflow again by `workflow_dispatch` with the
  tag.
- The workflow itself is wrong: fix it through a pull request, then re-run by `workflow_dispatch`.

A dispatch against a draft fails at the API lookup, because the API does not return a draft by
tag. Run it against a published release only.

Once the release is out, remove the plans in `docs/design/` of the work it shipped, in a `docs:`
pull request. Their designs stay: write the release in each one's row of `docs/design/README.md` and in its
status line, if it has one. `AGENTS.md` § *Design documents and plans* says why.

## Verifying a download

Each release body from previ.8 on lists these checks. For older releases only the `Get-FileHash`
check applies, against their `SHA256SUMS.txt`, where the release has one. Replace `<file>` with the
installer or the symbols archive and `<tag>` with the release tag.

- Built by this repository's release workflow:
  `gh attestation verify <file> --repo gnutella2-community/Shareaza --signer-workflow gnutella2-community/Shareaza/.github/workflows/release.yml`
- Unchanged since publication:
  `gh release verify-asset <tag> <file> --repo gnutella2-community/Shareaza`
- Without `gh`: `Get-FileHash <file> -Algorithm SHA256`, compared with `SHA256SUMS.txt` or the
  sha256 GitHub shows beside each asset.

The repository was `Prev-I/Shareaza` when previ.8 to previ.15 were released. Moving a repository to
another owner does not move its attestations, so the `gh` commands above fail for those releases.
Their notes were corrected after the move. For those releases:

- `gh attestation verify <file> --owner Prev-I --signer-workflow Prev-I/Shareaza/.github/workflows/release.yml`
  checks the build. With `--repo` it fails, under either name.
- `gh release verify` and `gh release verify-asset` find no attestation. Use `Get-FileHash`.

The `gh` checks need GitHub CLI installed and signed in (`gh auth login`). `Get-FileHash` runs in
PowerShell and prints uppercase hex, while `SHA256SUMS.txt` is lowercase; the case does not matter.

Use `gh` 2.81.0 or later. For `gh attestation verify` never use a version below 2.67.0: older
versions could report success when no attestation exists (CVE-2025-25204).
