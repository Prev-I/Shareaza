"""Render package-manager manifests for one Shareaza (Prev-I fork) release.

    python3 -I packaging/render.py <tag> <outdir>

Reads the published GitHub release and the installer script at that tag,
checks them, and writes winget, Chocolatey and Scoop files under <outdir>.
Python 3 standard library only. Set GITHUB_TOKEN to avoid API rate limits.
Exit status: 0 on success, 2 when the release is refused or cannot be read.
"""

import json
import os
import re
import sys
import urllib.error
import urllib.request
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, Dict, Tuple

REPO = "Prev-I/Shareaza"
HOMEPAGE = "https://github.com/" + REPO
LICENSE_ID = "GPL-2.0-or-later"
WINGET_ID = "Prev-I.Shareaza"
CHOCO_ID = "shareaza-previ"
SCOOP_NAME = "shareaza-previ"
TITLE = "Shareaza (Prev-I fork)"
PUBLISHER = "Prev-I"
PRODUCT_CODE = "Shareaza_is1"
WINGET_SCHEMA = "1.12.0"
ISS_PATH = "setup/scripts/main.iss"
SUMS_NAME = "SHA256SUMS.txt"

TAG_RE = re.compile(r"^v(\d+\.\d+\.\d+\.\d+)-previ\.(\d+)$")
ASSET_RE = re.compile(
    r"^iShareaza_(\d+\.\d+\.\d+\.\d+)_(x64|Win32)_Release_(\d{4}-\d{2}-\d{2})\.exe$")
SUMS_LINE_RE = re.compile(r"^([0-9a-f]{64})  (\S+)$")
PUBLISHER_RE = re.compile(r'^#define\s+Publisher\s+"([^"]+)"\s*$', re.MULTILINE)
SHA256_RE = re.compile(r"^[0-9a-f]{64}$")


class Refused(Exception):
    """The release or its inputs are not what the renderer accepts."""


@dataclass(frozen=True)
class Installer:
    arch: str  # "x64" or "x86"
    url: str
    sha256: str


@dataclass(frozen=True)
class Release:
    version: str
    previ: int
    tag: str
    page_url: str
    date: str  # from the installer file names, YYYY-MM-DD
    arp_publisher: str  # what the installer at this tag writes to its uninstall key
    x64: Installer
    x86: Installer


def parse_sums(text: str) -> Dict[str, str]:
    sums: Dict[str, str] = {}
    for n, line in enumerate(text.splitlines(), 1):
        if not line.strip():
            continue
        m = SUMS_LINE_RE.match(line)
        if not m:
            raise Refused(f"{SUMS_NAME} line {n} is not '<sha256>  <name>': {line!r}")
        name = m.group(2)
        if sums.get(name, m.group(1)) != m.group(1):
            raise Refused(f"{SUMS_NAME} lists {name} twice with different hashes")
        sums[name] = m.group(1)
    return sums


def parse_publisher(iss_text: str) -> str:
    found = PUBLISHER_RE.findall(iss_text)
    if len(found) != 1:
        raise Refused(f"{ISS_PATH} must have exactly one '#define Publisher \"...\"', found {len(found)}")
    return found[0]


def parse_release(release: dict, sums_text: str, iss_text: str) -> Release:
    """Turn the three raw inputs into a Release, or raise Refused."""
    tag = release.get("tag_name")
    m = TAG_RE.match(tag) if isinstance(tag, str) else None
    if not m:
        raise Refused(f"tag {tag!r} is not v<a.b.c.d>-previ.<n>")
    version, previ = m.group(1), int(m.group(2))
    if release.get("draft"):
        raise Refused(f"{tag} is a draft")
    if release.get("prerelease"):
        raise Refused(f"{tag} is a prerelease")
    page_url = release.get("html_url")
    if not isinstance(page_url, str) or not page_url.startswith("https://"):
        raise Refused(f"{tag} has no release page URL")

    sums = parse_sums(sums_text)
    found: Dict[str, Tuple[str, str, str]] = {}
    for asset in release.get("assets", []):
        am = ASSET_RE.match(asset.get("name", ""))
        if not am:
            continue
        if am.group(1) != version:
            raise Refused(f"asset {asset['name']} is for {am.group(1)}, tag is {version}")
        arch = "x64" if am.group(2) == "x64" else "x86"
        if arch in found:
            raise Refused(f"two {arch} installers in {tag}")
        digest = asset.get("digest")
        if not isinstance(digest, str) or not digest.startswith("sha256:"):
            raise Refused(f"asset {asset['name']} has no sha256 digest")
        sha = digest[len("sha256:"):]
        if not SHA256_RE.match(sha):
            raise Refused(f"asset {asset['name']} has a malformed digest {digest!r}")
        listed = sums.get(asset["name"])
        if listed is None:
            raise Refused(f"{SUMS_NAME} does not list {asset['name']}")
        if listed != sha:
            raise Refused(f"{asset['name']}: asset digest {sha} disagrees with {SUMS_NAME} {listed}")
        url = asset.get("browser_download_url")
        if not isinstance(url, str) or not url.startswith("https://"):
            raise Refused(f"asset {asset['name']} has no download URL")
        found[arch] = (url, sha, am.group(3))
    for arch in ("x64", "x86"):
        if arch not in found:
            raise Refused(f"{tag} has no {arch} installer (iShareaza_{version}_"
                          f"{'x64' if arch == 'x64' else 'Win32'}_Release_<date>.exe)")
    if found["x64"][2] != found["x86"][2]:
        raise Refused(f"installers carry different dates: {found['x64'][2]} and {found['x86'][2]}")

    return Release(
        version=version, previ=previ, tag=tag, page_url=page_url,
        date=found["x64"][2], arp_publisher=parse_publisher(iss_text),
        x64=Installer("x64", found["x64"][0], found["x64"][1]),
        x86=Installer("x86", found["x86"][0], found["x86"][1]),
    )


# ---- fetching (the only part that touches the network) ----

def _get(url: str, accept: str) -> bytes:
    headers = {"Accept": accept, "User-Agent": "shareaza-previ-packaging"}
    token = os.environ.get("GITHUB_TOKEN")
    if token and url.startswith("https://api.github.com/"):
        headers["Authorization"] = "Bearer " + token
    try:
        with urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=60) as r:
            return r.read()
    except (urllib.error.URLError, TimeoutError) as e:
        raise Refused(f"cannot fetch {url}: {e}")


def fetch_json(url: str) -> dict:
    try:
        return json.loads(_get(url, "application/vnd.github+json"))
    except ValueError as e:
        raise Refused(f"{url} did not return JSON: {e}")


def fetch_text(url: str) -> str:
    # The contents API wraps a file in JSON unless asked for the raw bytes.
    accept = "application/vnd.github.raw" if url.startswith("https://api.github.com/") else "*/*"
    return _get(url, accept).decode("cp1252")


def load_release(tag: str, get_json: Callable[[str], dict] = fetch_json,
                 get_text: Callable[[str], str] = fetch_text) -> Release:
    if not TAG_RE.match(tag):
        raise Refused(f"tag {tag!r} is not v<a.b.c.d>-previ.<n>")
    api = f"https://api.github.com/repos/{REPO}"
    release = get_json(f"{api}/releases/tags/{tag}")
    sums_urls = [a.get("browser_download_url") for a in release.get("assets", [])
                 if a.get("name") == SUMS_NAME]
    if len(sums_urls) != 1:
        raise Refused(f"{tag} must have exactly one {SUMS_NAME}, found {len(sums_urls)}")
    sums = get_text(sums_urls[0])
    iss = get_text(f"{api}/contents/{ISS_PATH}?ref={tag}")
    return parse_release(release, sums, iss)


# ---- winget ----

def _q(s: str) -> str:
    """A YAML double-quoted scalar (JSON strings are valid YAML)."""
    return json.dumps(s)


def winget_files(r: Release) -> Dict[str, str]:
    def head(kind: str) -> str:
        schema = f"https://aka.ms/winget-manifest.{kind}.{WINGET_SCHEMA}.schema.json"
        return (f"# yaml-language-server: $schema={schema}\n\n"
                f"PackageIdentifier: {WINGET_ID}\nPackageVersion: {r.version}\n")
    tail = f"ManifestType: %s\nManifestVersion: {WINGET_SCHEMA}\n"
    version = head("version") + "DefaultLocale: en-US\n" + tail % "version"

    def installer(i: Installer) -> str:
        return f"""\
- Architecture: {i.arch}
  InstallerUrl: {i.url}
  InstallerSha256: {i.sha256.upper()}
  ProductCode: {PRODUCT_CODE}
  AppsAndFeaturesEntries:
  - DisplayName: {_q("Shareaza " + r.version)}
    Publisher: {_q(r.arp_publisher)}
    DisplayVersion: {_q(r.version)}
    ProductCode: {PRODUCT_CODE}
    InstallerType: inno
"""
    installer_file = head("installer") + f"""\
InstallerType: inno
Scope: machine
InstallModes:
- interactive
- silent
- silentWithProgress
UpgradeBehavior: install
ElevationRequirement: elevatesSelf
ReleaseDate: {r.date}
Installers:
""" + "".join(installer(i) for i in (r.x64, r.x86)) + tail % "installer"

    locale = head("defaultLocale") + f"""\
PackageLocale: en-US
Publisher: {PUBLISHER}
PublisherUrl: {HOMEPAGE}
PublisherSupportUrl: {HOMEPAGE}/issues
PackageName: {_q(TITLE)}
PackageUrl: {HOMEPAGE}
License: {LICENSE_ID}
LicenseUrl: {HOMEPAGE}/blob/main/COPYING
Copyright: "Copyright (c) Shareaza Development Team, ivan386, Salvatore Ansani, Prev-I"
ShortDescription: Unofficial, maintained fork of Shareaza, a multi-network peer-to-peer file-sharing client.
Description: >-
  An unofficial, maintained fork of Shareaza for Windows. It shares the
  installation of the original Shareaza (same installer identity), so it
  upgrades an original install in place and an original release replaces it.
  It connects to Gnutella2, Gnutella, eD2k, BitTorrent and other networks.
Moniker: {CHOCO_ID}
Tags:
- bittorrent
- ed2k
- file-sharing
- gnutella
- p2p
ReleaseNotesUrl: {r.page_url}
""" + tail % "defaultLocale"
    base = f"manifests/p/Prev-I/Shareaza/{r.version}/"
    return {
        base + f"{WINGET_ID}.yaml": version,
        base + f"{WINGET_ID}.installer.yaml": installer_file,
        base + f"{WINGET_ID}.locale.en-US.yaml": locale,
    }


# ---- Chocolatey ----

def _xml(s: str) -> str:
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def chocolatey_files(r: Release) -> Dict[str, str]:
    nuspec = f"""\
<?xml version="1.0" encoding="utf-8"?>
<package xmlns="http://schemas.microsoft.com/packaging/2015/06/nuspec.xsd">
  <metadata>
    <id>{CHOCO_ID}</id>
    <version>{r.version}</version>
    <title>{_xml(TITLE)}</title>
    <authors>Shareaza Development Team, ivan386, Salvatore Ansani, Prev-I</authors>
    <owners>{PUBLISHER}</owners>
    <projectUrl>{HOMEPAGE}</projectUrl>
    <packageSourceUrl>{HOMEPAGE}/tree/main/packaging</packageSourceUrl>
    <projectSourceUrl>{HOMEPAGE}</projectSourceUrl>
    <bugTrackerUrl>{HOMEPAGE}/issues</bugTrackerUrl>
    <releaseNotes>{r.page_url}</releaseNotes>
    <licenseUrl>{HOMEPAGE}/blob/main/COPYING</licenseUrl>
    <requireLicenseAcceptance>false</requireLicenseAcceptance>
    <tags>shareaza p2p gnutella gnutella2 ed2k bittorrent file-sharing</tags>
    <summary>Unofficial, maintained fork of Shareaza, a multi-network peer-to-peer client.</summary>
    <description>
This is an UNOFFICIAL package of the Prev-I fork of Shareaza. It is not the original Shareaza and it is not made by the original Shareaza team.

The fork keeps the original installer identity, so this package shares the install of an original Shareaza: it installs over an existing original Shareaza (settings and downloads are kept), and installing or upgrading an original Shareaza replaces it. Uninstalling this package removes whichever Shareaza is installed.

Shareaza is a client for Gnutella2, Gnutella, eD2k, BitTorrent and other networks. The installer checks for the Microsoft Visual C++ runtime and installs it when it is missing.

Packaging and release files: {HOMEPAGE}/tree/main/packaging
    </description>
  </metadata>
  <files>
    <file src="tools\\**" target="tools" />
  </files>
</package>
"""
    install = f"""\
$ErrorActionPreference = 'Stop'

$packageArgs = @{{
  packageName    = $env:ChocolateyPackageName
  fileType       = 'exe'
  url            = '{r.x86.url}'
  checksum       = '{r.x86.sha256}'
  checksumType   = 'sha256'
  url64bit       = '{r.x64.url}'
  checksum64     = '{r.x64.sha256}'
  checksumType64 = 'sha256'
  silentArgs     = '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP-'
  validExitCodes = @(0)
}}

Install-ChocolateyPackage @packageArgs
"""
    uninstall = f"""\
$ErrorActionPreference = 'Stop'

# The installer's identity is the original Shareaza's: key {PRODUCT_CODE}.
$keys = @(
  'HKLM:\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{PRODUCT_CODE}',
  'HKLM:\\SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{PRODUCT_CODE}',
  'HKCU:\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{PRODUCT_CODE}'
)
$found = @($keys | Where-Object {{ Test-Path $_ }} | ForEach-Object {{ Get-ItemProperty -Path $_ }})
if ($found.Count -eq 0) {{
  Write-Warning 'Shareaza is not installed (no {PRODUCT_CODE} uninstall key); nothing to remove.'
  return
}}

foreach ($entry in $found) {{
  $exe = ($entry.UninstallString -replace '^"([^"]+)".*$', '$1')
  if (-not (Test-Path $exe)) {{ throw "Uninstaller not found: $exe" }}
  $p = Start-Process -FilePath $exe -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART' -Wait -PassThru
  if ($p.ExitCode -ne 0) {{ throw "Shareaza uninstaller exited with $($p.ExitCode)" }}
}}
"""
    base = f"{CHOCO_ID}/"
    return {
        base + f"{CHOCO_ID}.nuspec": nuspec,
        base + "tools/chocolateyinstall.ps1": install,
        base + "tools/chocolateyuninstall.ps1": uninstall,
    }


# ---- Scoop ----

def scoop_files(r: Release) -> Dict[str, str]:
    dl = f"{HOMEPAGE}/releases/download/v$version-previ.$matchPrevi"
    sums = {"url": f"{dl}/{SUMS_NAME}", "regex": "$sha256\\s+$basename"}
    manifest = {
        "version": r.version,
        "description": "Unofficial, maintained fork of Shareaza, a multi-network "
                       "peer-to-peer client (Gnutella2, Gnutella, eD2k, BitTorrent).",
        "homepage": HOMEPAGE,
        "license": LICENSE_ID,
        "notes": "Unofficial fork of Shareaza by Prev-I. Not the original Shareaza.",
        "architecture": {
            "64bit": {"url": r.x64.url, "hash": r.x64.sha256},
            "32bit": {"url": r.x86.url, "hash": r.x86.sha256},
        },
        "innosetup": True,
        "bin": "Shareaza.exe",
        "shortcuts": [["Shareaza.exe", "Shareaza"]],
        "checkver": {
            "url": f"https://api.github.com/repos/{REPO}/releases/latest",
            "regex": '(?s)"tag_name"\\s*:\\s*"v[\\d.]+-previ\\.(?<previ>\\d+)".*?'
                     'iShareaza_(?<version>[\\d.]+)_x64_Release_(?<date>\\d{4}-\\d{2}-\\d{2})\\.exe',
        },
        "autoupdate": {
            "architecture": {
                "64bit": {"url": f"{dl}/iShareaza_$version_x64_Release_$matchDate.exe"},
                "32bit": {"url": f"{dl}/iShareaza_$version_Win32_Release_$matchDate.exe"},
            },
            "hash": sums,
        },
    }
    return {f"{SCOOP_NAME}.json": json.dumps(manifest, indent=4) + "\n"}


# ---- output ----

def render(r: Release, outdir: Path) -> list:
    written = []
    for sub, files in (("winget", winget_files(r)), ("chocolatey", chocolatey_files(r)),
                       ("scoop", scoop_files(r))):
        for rel, text in files.items():
            text.encode("ascii")  # PowerShell 5.1 reads BOM-less files as ANSI
            path = outdir / sub / rel
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(text.encode("ascii"))
            written.append(path)
    return written


def main(argv: list) -> int:
    if len(argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    try:
        release = load_release(argv[1])
        paths = render(release, Path(argv[2]))
    except Refused as e:
        print(f"refused: {e}", file=sys.stderr)
        return 2
    for p in paths:
        print(p)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
