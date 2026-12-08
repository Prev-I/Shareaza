# Packaging

Files that make the fork installable from winget, Chocolatey and Scoop. They
are generated from a published release, not written by hand.

The fork is unofficial. Its packages use their own names, so they never clash
with the original Shareaza's packages:

| Manager | Name | Where it is published |
|---|---|---|
| winget | `Prev-I.Shareaza` | `microsoft/winget-pkgs` |
| Chocolatey | `shareaza-previ` | community.chocolatey.org |
| Scoop | `shareaza-previ` | `ScoopInstaller/Extras` |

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
  `github.com/Prev-I/Shareaza/releases/download/<tag>/<name>`;
- GitHub returns a release whose tag is not the one asked for;
- the output directory exists and is not empty.

The winget manifests carry no `ProductCode`. The fork shares the original's
`AppId`, so both write the uninstall key `Shareaza_is1`; a `ProductCode` would
make winget offer an original install as an upgrade. They match by the
`AppsAndFeaturesEntries` name and publisher instead. The first release to
submit must therefore carry publisher "Prev-I" (previ.13, built with the
publisher change). previ.12 says "Shareaza Development Team", so it is only the
CI test fixture.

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

Scoop. Copy `shareaza-previ.json` to `bucket/` in a fork of
`ScoopInstaller/Extras` and open a pull request. The Extras policy asks for
software that is notable and has a stable release. Be ready to explain the fork.

The installers are not code-signed. Windows SmartScreen therefore warns when
winget runs one, and a moderator may ask about it. On the CI runner the
SmartScreen check blocks the install, so the workflow stops Windows from marking
downloads as from the internet (`SaveZoneInformation`, current user). Turning the
SmartScreen policy off alone does not help.

## Later releases

winget. One pull request per release. Render the new tag and copy the new
version folder as it is, with the same pull request paragraph about
`ProductCode`. Do not use `wingetcreate update` or `komac`; if one was used,
remove any `ProductCode` it added.

Chocolatey. Render, pack and `choco push` again for each release.

Scoop. Nothing to do. The Extras bot runs `checkver` and `autoupdate`. They find
the release through the GitHub API, read the date from the asset name, and take
the hashes from `SHA256SUMS.txt`.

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

Because the client registers itself, a Scoop user gets registrations that Scoop
knows nothing about: per user (HKCU) when not elevated, for the machine (HKLM)
when elevated. The manifest therefore has an `uninstaller.script`. COM and URL
unregistration delete keys by CLSID, LIBID and protocol name, so they would also
remove what a separately installed Shareaza registered. The script therefore acts
on a scope only when that scope's registration belongs to this copy. For each of
`HKCU\Software\Classes` and `HKLM\SOFTWARE\Classes` it reads the default value of
`CLSID\{E9B2EF9B-...}\LocalServer32` (the `Shareaza.Application` server) and of
`TypeLib\{E3481FE3-...}\<version>\0\win64` and `win32` (`LIBID_Shareaza`), and
treats the scope as this copy's only when the path is under the app directory
(`scoop\apps\shareaza-previ\`). If a key points elsewhere, the scope is left
alone. A scope of this copy is unregistered with `/UnregServerPerUser` (HKCU) or
`/UnRegServer` and `/UnregServer` (HKLM) on `Shareaza.exe` and the four EXE servers,
and `regsvr32 /s /u /n /i:user` (HKCU; plugins implement `DllInstall`, `/n` skips
`DllRegisterServer`) or `regsvr32 /s /u` (HKLM) on each plugin DLL. The machine
variants need an elevated session; otherwise the script says so and leaves them.
It prints what it does. Uninstalling removes the link handlers (magnet:, ed2k:,
.torrent ...) this copy registered. The shim is named `shareaza-previ`, so it
cannot collide with the original's `Shareaza`.

## Test

`.github/workflows/packaging-test.yml` renders a release and installs and removes it
with each manager on a Windows runner. It runs on pull requests that touch
`packaging/` and can be started by hand with a `tag`.

The Windows runner is elevated, unlike a normal Scoop user. So after the first
start the Scoop job asserts that at least 15 COM classes point into the app
directory (registered for the machine). It then registers three plugins and one
EXE server per user and runs `Shareaza.exe /RegServerPerUser`, to stand in for an
unelevated start. A guard step then overwrites this copy's type library,
Application server and `magnet:` handler, in HKCU and HKLM, with values pointing to
`C:\Program Files\Shareaza` (as if another copy registered last), runs the
manifest's uninstaller script and asserts that those values survive and that it
reported unregistering nothing; it then restores this copy's values. The uninstall
that follows asserts that no value in the HKCU and HKLM `Classes` trees points into
the app directory any more. The per-user part is an emulation: the client's own
unelevated start is not run. The Chocolatey and winget jobs assert the
`Shareaza_is1` uninstall key, its version and its publisher, and that it is
gone afterwards. Nothing in the workflow checks the unattended first run of a
non-elevated client.
