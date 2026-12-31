# Packaging

Files that make the fork installable from winget, Chocolatey and Scoop. They
are generated from a published release, not written by hand.

The fork is unofficial. Its packages use their own names, so they never clash
with the original Shareaza's packages:

| Manager | Name | Where it is published |
|---|---|---|
| winget | `Prev-I.Shareaza` | `microsoft/winget-pkgs` |
| Chocolatey | `shareaza-previ` | community.chocolatey.org |
| Scoop | `shareaza-previ` | [`gnutella2-community/scoop-bucket`](https://github.com/gnutella2-community/scoop-bucket) |

The display title is "Shareaza (Prev-I fork)". The installer keeps the
original's identity (`AppId=Shareaza`, uninstall key `Shareaza_is1`). So it
upgrades an original install in place, and a package of the original replaces
it. Chocolatey and winget say so in their descriptions.

Nothing here is submitted automatically. The owner submits.

## Generate

```
python3 -I packaging/render.py v2.7.11.7-previ.12 out
```

Python 3, standard library only. Set `GITHUB_TOKEN` to avoid API rate limits.
The script refuses, with a non-zero exit and a message, when:

- the tag is not `v<a.b.c.d>-previ.<n>`;
- the release is a draft or a prerelease;
- an installer is missing (`iShareaza_<version>_x64_Release_<date>.exe` or
  `..._Win32_Release_...`);
- an asset's digest differs from `SHA256SUMS.txt`, or is not a SHA-256;
- the two installers carry different dates, or one architecture appears twice;
- an installer or `SHA256SUMS.txt` is not at
  `github.com/gnutella2-community/Shareaza/releases/download/<tag>/<name>`;
- GitHub returns a release whose tag is not the one asked for;
- the output directory exists and is not empty.

The winget manifests carry no `ProductCode`. The fork shares the original's
`AppId`, so both write the uninstall key `Shareaza_is1`; a `ProductCode` would
make winget offer an original install as an upgrade. They match by the
`AppsAndFeaturesEntries` name and publisher instead. The first release to
submit must therefore carry publisher "Prev-I" (previ.13, built with the
publisher change). previ.12 says "Shareaza Development Team", so it is only the
unit-test fixture.

It also reads `#define Publisher` from `setup/scripts/main.iss` at the tag.
That is the publisher the installer writes to Apps & Features, and winget's
`AppsAndFeaturesEntries` must match it. Releases before the publisher change
say "Shareaza Development Team". Later ones say "Prev-I".

Output:

- `out/winget/manifests/p/Prev-I/Shareaza/<version>/`: three files, schema 1.12.0.
- `out/chocolatey/shareaza-previ/`: the nuspec and `tools/` scripts.
- `out/scoop/shareaza-previ.json`.

Run the tests with `python3 -I -m unittest discover -s packaging`.

## Submit the first time

winget. Copy the rendered `manifests` folder into a fork of `microsoft/winget-pkgs`
as it is, and open a pull request. Do not regenerate the manifests with
`wingetcreate` or `komac`: they may add a `ProductCode`. If any tool touched them,
check the installer manifest for `ProductCode` and remove it. The checks install
the package and may take days to pass. Put this in the pull request body:

> The installer of this package (an unofficial fork of Shareaza) deliberately
> declares no `ProductCode`. It shares its Inno Setup `AppId` with the original
> Shareaza, so both write the uninstall key `Shareaza_is1`. A `ProductCode` of
> `Shareaza_is1` would make winget offer this package as an upgrade of an
> installed original Shareaza. The manifest matches an installed copy by the
> `AppsAndFeaturesEntries` DisplayName and Publisher ("Prev-I") instead.

After the first version is published, check by hand on a machine that has the
fork installed: `winget list --id Prev-I.Shareaza` must list it, and must not
list an installed original Shareaza. CI cannot test the name and publisher
matching.

Chocolatey. Run `choco pack` in `out/chocolatey/shareaza-previ`, then
`choco push shareaza-previ.<version>.nupkg --source https://push.chocolatey.org/ --api-key <key>`.
A moderator reviews the package before it is listed. The nuspec says plainly
that the package is unofficial.

Scoop. The package lives in the fork's own bucket,
[`gnutella2-community/scoop-bucket`](https://github.com/gnutella2-community/scoop-bucket), not in
`ScoopInstaller/Extras`: Extras asks for at least 100 GitHub stars or 50 forks
before it accepts a package request. The rendered `shareaza-previ.json` is
committed to `bucket/` there. Users add the bucket once with
`scoop bucket add prev-i https://github.com/gnutella2-community/scoop-bucket`.

The installers are not code-signed. Windows SmartScreen therefore warns when
winget runs one, and a moderator may ask about it. On the CI runner the
SmartScreen check blocks the install, so the workflow stops Windows from marking
downloads as from the internet (`SaveZoneInformation`, current user). Turning the
SmartScreen policy off alone does not help.

## Later releases

First run the packaging test against the new tag (`workflow_dispatch` of
`packaging-test.yml` with `tag`), and submit the files from its
`rendered-<tag>` artifact only after it passes.

winget. One pull request per release. Render the new tag and copy the new
version folder as it is, with the same pull request paragraph about
`ProductCode`. Do not use `wingetcreate update` or `komac`; if one was used,
remove any `ProductCode` it added.

Chocolatey. Render, pack and `choco push` again for each release.

Scoop. Commit the rendered `shareaza-previ.json` to `bucket/` in
`gnutella2-community/scoop-bucket`, replacing the old one. The bucket has no update bot:
Scoop's `autoupdate` changes only the version, URLs and hashes, so a manifest it
wrote would keep the previous release's notes and uninstaller script, which no
CI run tested with the new release. The manifest still carries `checkver` and
`autoupdate`, which the packaging test checks against the release it renders.

## Scoop installs by extraction

The manifest uses `"innosetup": true`, like the original's. Scoop unpacks the
installer with `innounp` and does not run it. On the CI runner this works with
the fork's Inno Setup 6.7 installer: the full file set lands in the app
directory and `Shareaza.exe` stays running. The installer's `regserver` steps
do not run, but the client registers its own plugins and COM servers on first
start.

What extraction skips: the VC++ runtime check, firewall and UPnP tasks, file
associations, Start menu entries other than Scoop's, and the `Shareaza_is1`
uninstall key. A machine without the Microsoft Visual C++ runtime needs it
installed first (`scoop install vcredist2022` from the `extras` bucket; the
manifest suggests it).

**A Scoop install shares its state with any installed Shareaza.** The client
reads its folder from the saved per-user setting, or from `Program Files\Shareaza`
when that exists, and keeps settings and data under the user's profile and
`HKCU\Software\Shareaza`. Do not install the Scoop package beside another
Shareaza. The manifest says so in `notes`.

From 2.8.1 on, a client that finds Scoop's `scoop-install.json` beside its program, or the
`manifest.json` and `install.json` of older Scoop versions, makes no automatic update check and does not ask about it. After *Help > Check for
new version* it names `scoop update` instead of offering the installer.

Because the client registers itself, a Scoop user gets registrations that Scoop
knows nothing about: per user (HKCU) when not elevated, for the machine (HKLM)
when elevated. The manifest therefore has an `uninstaller.script`. COM and URL
unregistration delete by CLSID, LIBID and protocol name, through `HKCR` (so also
HKCU), and the x86 and x64 builds share the type library key and every handler key;
a separately installed Shareaza would be damaged. The script is therefore
all-or-nothing. It collects every Shareaza registration value that names a file, in
`HKCU\Software\Classes` and `HKLM\SOFTWARE\Classes`, for both architectures:
`CLSID\{E9B2EF9B-...}\LocalServer32` and its `WOW6432Node` twin,
`TypeLib\{E3481FE3-...}\<version>\0\win64` and `win32`, and the
`shell\open\command` of the `shareaza:`, `magnet:` and `ed2k:` handlers (the last two
only when their `ddeexec` Application names Shareaza). It also looks for a
`Shareaza_is1` uninstall key. If that key exists, or any collected value points
outside `scoop\apps\shareaza-previ\`, it unregisters nothing, says that another
Shareaza is present and lists this copy's values, which are now stale: they stay until
the other copy re-registers them (an unelevated start rewrites HKCU, an elevated one
HKLM), and entries in the other architecture's registry view stay until removed by hand.
Otherwise it unregisters: `Shareaza.exe` and the
four EXE servers get `/UnregServerPerUser` (HKCU values found) or `/UnregServer`
(HKLM values found), and each plugin DLL gets `regsvr32 /s /u /n /i:user` (plugins
implement `DllInstall`, `/n` skips `DllRegisterServer`) or `regsvr32 /s /u`. If HKLM
values exist and the session is not elevated, the script throws, so the uninstall
aborts while the binaries still exist: run `scoop uninstall` or `scoop update` from an
elevated shell if the client was ever run elevated. It then removes `HKCU\Software\Magnet\Handlers\Shareaza`
if its `ShellExecute` value points into the app directory. Plugin CLSIDs are not
checked; the client re-registers them only on its first run or when the `.png`
ImageService cannot be created (`Shareaza.cpp`, "Test and re-register plugins"), not at
every start. Mixed installs (another Shareaza present, either architecture) therefore
leave this copy's registrations behind, as described above. A portable Shareaza copy
(no uninstall key) of the same architecture and hives, whose registrations this copy's
last start overwrote, can lose its shared registrations at this uninstall until its
next start.

`scoop update` runs the same script: Scoop uninstalls the old version with the old
manifest's `uninstaller.script` before it installs the new one (`scoop-update.ps1`,
`Invoke-Installer ... -Uninstall`), unless it first finds a running process from the app
directory and skips the update. The client's registrations come back the next time it
starts. The shim is named `shareaza-previ`, so it cannot collide with the original's
`Shareaza`.

## Test

`.github/workflows/packaging-test.yml` renders a release and installs and removes it
with each manager on a Windows runner. It runs on pull requests that touch
`packaging/` and can be started by hand with a `tag`. Without a `tag` it tests the
latest published release. The Scoop job's checkver step runs only for that release,
because checkver always finds the latest one. After a new release, re-run all jobs of
an earlier run, not only the failed ones: a re-run keeps the tag it resolved first.

The Windows runner is elevated, unlike a normal Scoop user. So after the first
start the Scoop job asserts that at least 15 COM classes point into the app
directory (registered for the machine). It then registers three plugins and one
EXE server per user and runs `Shareaza.exe /RegServerPerUser`, to stand in for an
unelevated start. A guard step then runs the manifest's uninstaller script against five planted
cases and asserts, for each, that it unregisters nothing, the planted values survive
and every value of this copy is still there. The cases: another Shareaza's values (full
paths under `C:\Program Files\Shareaza`) in HKCU only; in HKLM only; only in the
other architecture's keys (`WOW6432Node` CLSID, typelib `win32`), in HKLM and in HKCU;
and a `Shareaza_is1` key with every value ours. Between cases, and before the real
uninstall, `Shareaza.exe /RegServer` and `/RegServerPerUser` restore this copy's
registrations. The real uninstall that follows asserts that no value in the HKCU and
HKLM `Classes` trees or in `HKCU\Software\Magnet` points into the app directory any
more. The per-user part is an emulation: the client's own
unelevated start is not run. The Chocolatey and winget jobs assert the
`Shareaza_is1` uninstall key, its version and its publisher, and that it is
gone afterwards. Nothing in the workflow checks the unattended first run of a
non-elevated client.

## Upgrade test

Four more jobs of `packaging-test.yml` (`upgrade-chocolatey`, `upgrade-scoop`,
`upgrade-winget`, `upgrade-installer`) install the release before the tested one,
upgrade it in place through the same channel, and uninstall. The `from` input
names the older release; empty means the highest published release below `tag`
by version. With no older release, or one `render.py` refuses (exit 2), a package
job reports `untested` in a `::notice::` and the job summary, and does not fail.
When `from` is empty, `tag` must be a published release; `from` must be older than `tag`. The `upgrade-installer`
job needs no package: with `build_run`, the ID of a `release.yml` run, it upgrades
the previous release (by default the latest) to that unpublished build, and the
three package jobs are skipped, since an unpublished build has no package.

Every pull request that touches `packaging/**` starts these Windows jobs, so a
behaviour change in the published pair (the latest release and the one before it)
can block an unrelated packaging pull request until the pair or the rules in
`packaging/upgrade-checks.ps1` are updated.

Each job also checks the user's settings across the upgrade
(`packaging/upgrade-checks.ps1`). On the runner's own throwaway profile it writes
a non-default `Settings\Language` (Italian), `Downloads\CompletePath`,
`VersionCheck\UpdateCheck` and `Connection\EnableUPnP`, starts and closes the
client, upgrades, starts it twice more, and writes a table to the job summary with
each value at each step and a classification: kept, documented migration, or
unexpected reset (the job fails). `LanguageRTL`, the language skins that are on and
`SmartVersion` are recorded, not judged. The documented migrations are listed at the
top of the script, from `setup/scripts/main.iss` and `SmartUpgrade`; the observed
result never defines them. The script refuses to run outside a GitHub-hosted runner,
unless `SHAREAZA_DISPOSABLE_PROFILE=1` is set in a throwaway VM.

The installer channels install the old release with `/LANG=it` (Chocolatey's
`--install-arguments`, winget's `--custom`) and upgrade without it, as the packages'
silent arguments do. Inno Setup keeps the earlier language, so a reset to English
fails the job. `EnableUPnP` is different: the installer writes the value of its
`upnp` task at every install, and the client's default is the same value, so a
reset to the default cannot be told from that migration.

The client's COM Surrogates (`dllhost.exe`) hold its DLLs for a few seconds after
it closes. The test waits up to 120 s for them to exit and writes how long they
lived to the job summary, then stops what is left. A silent setup started inside
that window can abort with exit code 5; this was seen once in CI, where the
upgrade started straight after the close.
