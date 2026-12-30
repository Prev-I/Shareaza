# Shareaza, Prev-I fork

Shareaza is a peer-to-peer client for Windows that downloads from Gnutella2, Gnutella, eDonkey2000,
BitTorrent and HTTP sources. This is an unofficial fork, maintained by
[Prev-I](https://github.com/Prev-I) as part of
[Gnutella2 Community](https://github.com/gnutella2-community). It builds Shareaza's Windows
installers on GitHub Actions and carries the fixes from a static security audit of the code added
after the original project ended ([docs/SECURITY-AUDIT.md](docs/SECURITY-AUDIT.md)). It also serves
as a reference client for testing GWebCaches ([docs/ORACLE.md](docs/ORACLE.md)).

## Download and verify

This is an unofficial fork. It is not the original Shareaza project, and the original project's
authors are not involved in it and do not endorse it.

This fork publishes its installers on its
[Releases](https://github.com/gnutella2-community/Shareaza/releases) page. Download them from there
when you can. If you get a copy anywhere else, for example from a peer-to-peer network, run it only
if its SHA-256 matches the one published on that page for the same file. Do not rely on a hash that
comes with the copy. If the page gives no hash for the file, do not run the copy. The installers
need Windows 10 or later.

Each release from previ.8 on lists these checks. For older releases only the `Get-FileHash`
check applies, against their `SHA256SUMS.txt`, where the release has one. Run any of them on a
download from the Releases page. For a copy from anywhere else, always run `Get-FileHash`:

- Built by this repository's release workflow:
  `gh attestation verify <file> --repo gnutella2-community/Shareaza --signer-workflow gnutella2-community/Shareaza/.github/workflows/release.yml`
- Unchanged since publication:
  `gh release verify-asset <tag> <file> --repo gnutella2-community/Shareaza`
- Without `gh`: `Get-FileHash <file> -Algorithm SHA256`, compared with the `SHA256SUMS.txt` on the
  Releases page or the sha256 GitHub shows there beside each file.

Releases previ.8 to previ.15 were published when the repository was `Prev-I/Shareaza`, and their
attestations stay under the former owner, `Prev-I`. The `gh` commands above fail for them, which is
expected and says nothing about the files. Use these checks instead:

- `gh attestation verify <file> --owner Prev-I --signer-workflow Prev-I/Shareaza/.github/workflows/release.yml`
- `Get-FileHash`, as above, in place of `gh release verify-asset`.

The `gh` checks need GitHub CLI installed and signed in (`gh auth login`), version 2.81.0 or later.
`Get-FileHash` runs in PowerShell and prints uppercase hex, while `SHA256SUMS.txt` is lowercase; the
case does not matter. The release process and the file contract are in
[docs/RELEASING.md](docs/RELEASING.md). To report a security problem, see
[SECURITY.md](SECURITY.md).

## Related projects

Gnutella2 Community also hosts:

- [gwc-edge](https://github.com/gnutella2-community/gwc-edge), a Gnutella2 web cache. Its public
  cache is one of this fork's default discovery services.
- The [Gnutella2 Protocol Reference](https://github.com/gnutella2-community/gnutella2-spec), a
  working draft that describes some of the Gnutella2 packets and exchanges, for people who write or
  maintain a client.

## History and credits

This fork stands on the work of others:

- **The original Shareaza project** on SourceForge, with its source in Subversion:
  [sourceforge.net/p/shareaza/code](https://sourceforge.net/p/shareaza/code/), trunk at
  `https://svn.code.sf.net/p/shareaza/code/trunk`. Its site, wiki and forum are at
  [shareaza.sourceforge.net](https://shareaza.sourceforge.net/), and the Help menu still points
  there.
- **ivan386**, who imported SVN build 9329 to Git in 2013 and kept it going:
  [github.com/ivan386/Shareaza](https://github.com/ivan386/Shareaza).
- **ansani**, who continued it as 2.7.10.x with a Visual Studio 2022 build, HTTPS downloads and
  GitHub releases: [github.com/ansani/Shareaza](https://github.com/ansani/Shareaza). This
  repository is a fork of ansani's; its `master` branch is that code as imported.
- **DB-IP**, whose free IP to Country Lite database gives hosts their country and flag
  ([db-ip.com](https://db-ip.com), CC BY 4.0), and **Debian's `geoip-database`** package, which
  converts it to the GeoIP format the client reads. Details: `setup/misc/LICENSE-GeoIP.txt`.

## Building

The reference setup is the release workflow, [.github/workflows/release.yml](.github/workflows/release.yml),
which builds both installers on a `windows-2022` runner. To build by hand you need:

- **Visual Studio 2022** with the *Desktop development with C++* workload, including the **v143**
  toolset and its **ATL** and **MFC** libraries. GitHub's newer runner images (`windows-latest`,
  `windows-2025`) ship the v143 compiler without v143 ATL and MFC, and cannot build this solution.
- **Inno Setup 6**, version 6.3 or later, installed in its default folder,
  `C:\Program Files (x86)\Inno Setup 6`: the installer project calls `ISCC.exe` by that path.
  CI uses 6.7.4; Inno Setup 7 would need a project change.
- **NuGet**, to restore the packages the solution uses.

Then, from a Developer Command Prompt for VS 2022:

```bat
nuget restore vc143\Shareaza.sln
set CL=/D_SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING /DRELEASE_BUILD=1
msbuild vc143\Shareaza.sln /t:Rebuild /p:Configuration=Release /p:Platform=x64
```

- `CL` is added to every compile. Its first define silences a Visual Studio 17.8+ deprecation that
  the project's SDL checks would turn into an error.
- `RELEASE_BUILD=1` marks the build as a release. Without it the client is an alpha build: it shows
  an alpha-test warning at every start, and from seven days after it was compiled also a message
  that the test period has ended. CI defines it the same way. `vc143\ReleaseBuild.props` is not
  used: it also imports `WindowsXP.props`, which targets Windows XP for the 32-bit build.
- Use `/p:Platform=Win32` for the 32-bit build, and `Debug` for a debug build.
- Opening `vc143\Shareaza.sln` in Visual Studio works too; set `CL` the same way first, in the
  environment Visual Studio starts from, or you get an alpha build.
- The installer lands in `setup\builds`.

Building x64 on 32-bit Windows fails while registering the 64-bit DLLs, and you could not test the
result there anyway.

### No longer needed

Older instructions asked for more, and none of it is needed now:

- **gzip.exe:** files are compressed by [7z.cmd](7z.cmd), with the compression built into Windows
  PowerShell.
- **The DirectX SDK (August 2007):** the one header still used from it, a trimmed `qedit.h`, is in
  the repository (`plugins/MediaImageServices` and `plugins/MediaLibraryBuilder`).
- **The "Unicode Inno Setup QuickStart Pack":** Inno Setup 6 is Unicode-only.

## Changing the fork

[AGENTS.md](AGENTS.md) holds the rules for anyone, human or agent, who changes the fork: branches
and pull requests, public texts, building, code and tests. [tests/README.md](tests/README.md)
lists the tests and how to run them. [docs/design/README.md](docs/design/README.md) lists the
design documents and the Gnutella working documents.

## Licence

Shareaza's own code is free software under the GNU General Public License, version 2 or, at your
option, any later version. The full text is in [COPYING](COPYING), and the installer shows the same
licence. Bundled third-party code keeps its own licence, in a file beside that code: for example
`bzlib/LICENSE`, `MiniUPnPc/miniupnpc/LICENSE` and `GeoIP/License.txt`. The country data's licence
and attribution are in `setup/misc/LICENSE-GeoIP.txt`. The GitHub icon's licence is in
`shareaza/Res/LICENSE-GitHub-icon.txt`.
