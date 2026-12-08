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

winget. Copy the `manifests` folder into a fork of `microsoft/winget-pkgs` and
open a pull request. `wingetcreate submit` or `komac` can do the same from the
generated files. Their checks install the package and may take days to pass.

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
version folder. `wingetcreate update Prev-I.Shareaza --version <v> --urls <x64> <x86> --submit`
also works.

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

Because the client registers itself, an unelevated Scoop user gets per-user
(HKCU) registrations that Scoop knows nothing about. The manifest therefore has
an `uninstaller.script` that runs `/UnRegServer` on `Shareaza.exe`,
`/UnregServerPerUser` and `/UnregServer` on the four EXE servers, and
`regsvr32 /s /u /n /i:user` on each plugin DLL (they implement `DllInstall`;
`/n` skips `DllRegisterServer`), then a plain `regsvr32 /s /u`. The shim is
named `shareaza-previ`, so it cannot collide with the original's `Shareaza`.

## Test

`.github/workflows/packaging-test.yml` renders a release and installs and removes it
with each manager on a Windows runner. It runs on pull requests that touch
`packaging/` and can be started by hand with a `tag`.

The Windows runner is elevated, unlike a normal Scoop user. So after the first
start the Scoop job asserts that at least 15 COM classes point into the app
directory (registered for the machine). It then registers three plugins and one
EXE server per user, to stand in for an unelevated start, uninstalls, and asserts
that no COM class or type library entry in HKCU or HKLM points into the app
directory any more. The per-user part is an emulation: the client's own
unelevated start is not run. The Chocolatey and winget jobs assert the
`Shareaza_is1` uninstall key, its version and its publisher, and that it is
gone afterwards. Nothing in the workflow checks the unattended first run of a
non-elevated client.
