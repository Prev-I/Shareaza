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

REPO = "gnutella2-community/Shareaza"
HOMEPAGE = "https://github.com/" + REPO
LICENSE_ID = "GPL-2.0-or-later"
WINGET_ID = "Prev-I.Shareaza"
CHOCO_ID = "shareaza-previ"
SCOOP_NAME = "shareaza-previ"
TITLE = "Shareaza (Prev-I fork)"
PUBLISHER = "Prev-I"
ARP_KEY = "Shareaza_is1"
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
    page_url: str
    date: str  # from the installer file names, YYYY-MM-DD
    arp_publisher: str  # what the installer at this tag writes to its uninstall key
    x64: Installer
    x86: Installer


def download_url(tag: str, name: str) -> str:
    return f"{HOMEPAGE}/releases/download/{tag}/{name}"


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
    version = m.group(1)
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
        if url != download_url(tag, asset["name"]):
            raise Refused(f"asset {asset['name']} download URL {url!r} is not {download_url(tag, asset['name'])}")
        found[arch] = (url, sha, am.group(3))
    for arch in ("x64", "x86"):
        if arch not in found:
            raise Refused(f"{tag} has no {arch} installer (iShareaza_{version}_"
                          f"{'x64' if arch == 'x64' else 'Win32'}_Release_<date>.exe)")
    if found["x64"][2] != found["x86"][2]:
        raise Refused(f"installers carry different dates: {found['x64'][2]} and {found['x86'][2]}")

    return Release(
        version=version, page_url=page_url,
        date=found["x64"][2], arp_publisher=parse_publisher(iss_text),
        x64=Installer("x64", found["x64"][0], found["x64"][1]),
        x86=Installer("x86", found["x86"][0], found["x86"][1]),
    )


# ---- fetching (the only part that touches the network) ----

def _get(url: str, accept: str) -> bytes:
    req = urllib.request.Request(url, headers={"Accept": accept, "User-Agent": "shareaza-previ-packaging"})
    token = os.environ.get("GITHUB_TOKEN")
    if token and url.startswith("https://api.github.com/"):
        # Unredirected: a redirect to another host must not receive the token.
        req.add_unredirected_header("Authorization", "Bearer " + token)
    try:
        with urllib.request.urlopen(req, timeout=60) as r:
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
    if release.get("tag_name") != tag:
        raise Refused(f"asked for {tag}, GitHub returned {release.get('tag_name')!r}")
    sums_urls = [a.get("browser_download_url") for a in release.get("assets", [])
                 if a.get("name") == SUMS_NAME]
    if len(sums_urls) != 1:
        raise Refused(f"{tag} must have exactly one {SUMS_NAME}, found {len(sums_urls)}")
    if sums_urls[0] != download_url(tag, SUMS_NAME):
        raise Refused(f"{SUMS_NAME} download URL {sums_urls[0]!r} is not {download_url(tag, SUMS_NAME)}")
    sums = get_text(sums_urls[0])
    iss = get_text(f"{api}/contents/{ISS_PATH}?ref={tag}")
    return parse_release(release, sums, iss)


# ---- winget ----

def _q(s: str) -> str:
    """A YAML double-quoted scalar (JSON strings are valid YAML)."""
    return json.dumps(s)


def winget_files(r: Release) -> Dict[str, str]:
    # No ProductCode, on purpose: the fork shares the original's AppId, so its
    # uninstall key is the original's too. A ProductCode would make winget offer
    # an original install as an upgrade. Name and publisher tell them apart.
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
  AppsAndFeaturesEntries:
  - DisplayName: {_q("Shareaza " + r.version)}
    Publisher: {_q(r.arp_publisher)}
    DisplayVersion: {_q(r.version)}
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
  Uninstalling removes Shareaza's settings and library data.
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
This is the Prev-I fork of Shareaza, an unofficial continuation, not made by the original Shareaza team.

The fork keeps the original installer identity, so this package shares the install of an original Shareaza: it installs over an existing original Shareaza (settings and downloads are kept), and installing or upgrading an original Shareaza replaces it. Uninstalling this package removes whichever Shareaza is installed, together with Shareaza's settings and library data (the installer's uninstall step deletes them).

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

# The installer's identity is the original Shareaza's: key {ARP_KEY}. Chocolatey
# installs the 64-bit installer on a 64-bit OS (unless it is forced to x86), and that
# one writes to the 64-bit registry view; the 32-bit installer writes to WOW6432Node
# on a 64-bit OS and to the plain key on a 32-bit OS.
$x64 = (Get-OSArchitectureWidth -Compare 64) -and ($env:chocolateyForceX86 -ne 'true')
$view = if ($x64 -or -not (Get-OSArchitectureWidth -Compare 64)) {{ 'SOFTWARE' }} else {{ 'SOFTWARE\\WOW6432Node' }}
$key = "HKLM:\\$view\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{ARP_KEY}"
if (-not (Test-Path $key)) {{
  $other = if ($view -eq 'SOFTWARE') {{ 'SOFTWARE\\WOW6432Node' }} else {{ 'SOFTWARE' }}
  $otherKey = "HKLM:\\$other\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{ARP_KEY}"
  if (Test-Path $otherKey) {{
    $hint = if ($env:chocolateyForceX86 -eq 'true') {{ 'without --x86' }} else {{ 'with --x86' }}
    throw "Shareaza is installed under $otherKey, not $key, so this package did not install it: repeat the uninstall $hint."
  }}
  Write-Warning "Shareaza is not installed (no $key); nothing to remove."
  return
}}

$entry = Get-ItemProperty -Path $key
$exe = ($entry.UninstallString -replace '^"([^"]+)".*$', '$1')
if (-not (Test-Path $exe)) {{ throw "Uninstaller not found: $exe" }}
$p = Start-Process -FilePath $exe -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART' -Wait -PassThru
if ($p.ExitCode -ne 0) {{ throw "Shareaza uninstaller exited with $($p.ExitCode)" }}
"""
    base = f"{CHOCO_ID}/"
    return {
        base + f"{CHOCO_ID}.nuspec": nuspec,
        base + "tools/chocolateyinstall.ps1": install,
        base + "tools/chocolateyuninstall.ps1": uninstall,
    }


# ---- Scoop ----

# Scoop extracts the installer, so the client registers its plugins and COM servers
# itself when it starts: for the machine (HKLM) when elevated, per user (HKCU) when
# not. Scoop knows nothing of either. COM and URL unregistration delete by CLSID, LIBID
# and protocol name, through HKCR (so also HKCU), and the x86 and x64 builds share the
# type library key and every handler key. A separately installed Shareaza would be
# damaged, so the uninstaller is all-or-nothing: it collects every Shareaza registration
# value that names a file, in both hives and both registry views, and unregisters only
# when all of them point under this app's directory and no Shareaza_is1 uninstall key
# exists. Otherwise it unregisters nothing. Per-user calls: /UnregServerPerUser (MFC sets
# m_bRegisterPerUser, which CShareazaApp::ParseCommandLine passes to
# AfxSetPerUserRegistration), and for the plugin DLLs regsvr32 /n /i:user (they implement
# DllInstall; /n skips DllRegisterServer). Machine calls: /UnregServer, regsvr32 /u.
# regsvr32 is a GUI program, so it is started with -Wait: PowerShell would not wait
# for it, and Scoop would then try to delete a DLL that regsvr32 still has loaded.
PLUGIN_DLLS = ("7ZipBuilder", "DocumentReader", "GFLImageServices", "GFLLibraryBuilder",
               "ImageViewer", "Preview", "RARBuilder", "RatDVDReader", "RazaWebHook32",
               "RazaWebHook64", "ShortURL", "SkinScanSKS", "SWFPlugin", "VirusTotal",
               "ZIPBuilder")
EXE_SERVERS = ("MediaImageServices", "MediaLibraryBuilder", "MediaPlayer", "WindowsThumbnail")
LIBID_SHAREAZA = "{E3481FE3-E062-4E1C-A23A-62A6D13CBFB8}"  # shareaza/Shareaza.idl
CLSID_APPLICATION = "{E9B2EF9B-4A0C-451E-801F-257861B87FAD}"  # ShareazaApplication
_SCOOP_UNINSTALL_TEXT = r"""$ErrorActionPreference = 'Continue'
$appRoot = Split-Path -Parent $dir
function Test-UnderApp([string]$path) { $path.StartsWith("$appRoot\", [StringComparison]::OrdinalIgnoreCase) }
# Leave nothing running from the app directory: the client, its EXE servers, and the
# dllhost.exe surrogate that COM starts for a plugin DLL and keeps for a while.
# (A process may have loaded its files through the "current" link, so match the app folder.)
foreach ($p in Get-Process) {
    $held = $false
    try { $held = [bool]($p.Modules | Where-Object { Test-UnderApp $_.FileName }) } catch { }
    if (-not $held -or $p.Id -eq $PID) { continue }
    if ($p.Name -eq 'explorer') { Write-Host "Not stopping explorer (pid $($p.Id)): it holds a file of $appRoot."; continue }
    Write-Host "Stopping $($p.Name) (pid $($p.Id)): it holds a file of $appRoot."
    Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
}
Start-Sleep -Seconds 1
$regsvr32 = "$env:SystemRoot\System32\regsvr32.exe"
$libid = '@LIBID@'
$appclsid = '@CLSID@'
$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
function Get-PathOf([string]$key) {
    $v = [string](Get-Item -LiteralPath $key).GetValue('')
    if ($v -match '^\s*"([^"]+)"') { $v = $Matches[1] }
    $v
}
# Every Shareaza registration value that names a file, in both hives and both registry views.
$found = @()
foreach ($scope in @(@{ Hive = 'HKCU'; Classes = 'HKCU:\Software\Classes' }, @{ Hive = 'HKLM'; Classes = 'HKLM:\SOFTWARE\Classes' })) {
    $c = $scope.Classes
    $keys = @("$c\CLSID\$appclsid\LocalServer32", "$c\WOW6432Node\CLSID\$appclsid\LocalServer32")
    foreach ($ver in @(Get-ChildItem -LiteralPath "$c\TypeLib\$libid" -ErrorAction SilentlyContinue)) {
        $keys += "$($ver.PSPath)\0\win64", "$($ver.PSPath)\0\win32"
    }
    foreach ($h in @('shareaza', 'magnet', 'ed2k')) {
        $dde = "$c\$h\shell\open\ddeexec\Application"
        if ($h -eq 'shareaza' -or ((Test-Path -LiteralPath $dde) -and (Get-PathOf $dde) -like '*Shareaza*')) { $keys += "$c\$h\shell\open\command" }
    }
    foreach ($k in $keys) {
        if (-not (Test-Path -LiteralPath $k)) { continue }
        $v = Get-PathOf $k
        if ($v) { $found += [pscustomobject]@{ Hive = $scope.Hive; Key = $k; Path = $v } }
    }
}
$arp = @(@('HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Shareaza_is1',
           'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\Shareaza_is1',
           'HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Shareaza_is1') | Where-Object { Test-Path -LiteralPath $_ })
$foreign = @($found | Where-Object { -not (Test-UnderApp $_.Path) })
if ($arp.Count -or $foreign.Count) {
    Write-Host 'Another Shareaza, or a Shareaza registration that is not this copy''s, is present, so no Shareaza registration is removed (that could break it):'
    foreach ($k in $arp) { Write-Host "  uninstall key $k" }
    foreach ($f in $foreign) { Write-Host "  $($f.Key) = $($f.Path)" }
    Write-Host 'Registrations of this copy that are left behind (stale). They stay until the other copy re-registers them (an unelevated start rewrites HKCU, an elevated one HKLM); entries in the other architecture''s registry view stay until removed by hand:'
    foreach ($f in @($found | Where-Object { Test-UnderApp $_.Path })) { Write-Host "  $($f.Key) = $($f.Path)" }
} else {
    $machine = @($found | Where-Object { $_.Hive -eq 'HKLM' }).Count -gt 0
    $user = @($found | Where-Object { $_.Hive -eq 'HKCU' }).Count -gt 0
    if ($machine -and -not $isAdmin) { throw 'Shareaza is registered for the machine (HKLM): run ''scoop uninstall'' or ''scoop update'' from an elevated shell.' }
    function Invoke-Unregister($perUser) {
        $s = if ($perUser) { 'PerUser' } else { '' }
        foreach ($n in @(@EXE@)) {
            $exe = "$dir\$n.exe"
            if (Test-Path -LiteralPath $exe) { Write-Host "  $n.exe /UnregServer$s"; Start-Process -FilePath $exe -ArgumentList "/UnregServer$s" -Wait }
        }
        if (Test-Path -LiteralPath "$dir\Shareaza.exe") { Write-Host "  Shareaza.exe /UnregServer$s"; Start-Process -FilePath "$dir\Shareaza.exe" -ArgumentList "/UnregServer$s" -Wait }
        $opt = if ($perUser) { '/s /u /n /i:user' } else { '/s /u' }
        foreach ($n in @(@DLL@)) {
            $dll = "$dir\$n.dll"
            if (Test-Path -LiteralPath $dll) { Write-Host "  regsvr32 $opt $n.dll"; Start-Process -FilePath $regsvr32 -ArgumentList "$opt `"$dll`"" -Wait }
        }
    }
    if ($user) { Write-Host 'Removing the per-user (HKCU) Shareaza registrations of this copy.'; Invoke-Unregister $true }
    if ($machine) { Write-Host 'Removing the machine (HKLM) Shareaza registrations of this copy.'; Invoke-Unregister $false }
    if (-not $user -and -not $machine) { Write-Host 'No Shareaza registration of this copy found.' }
    $mh = 'HKCU:\Software\Magnet\Handlers\Shareaza'
    if (Test-Path -LiteralPath $mh) {
        $se = [string](Get-ItemProperty -LiteralPath $mh).ShellExecute
        if ($se -match '^\s*"([^"]+)"') { $se = $Matches[1] }
        if ($se -and (Test-UnderApp $se)) { Write-Host "Removing $mh"; Remove-Item -LiteralPath $mh -Recurse -Force }
    }
}"""
SCOOP_UNINSTALL = (_SCOOP_UNINSTALL_TEXT
                   .replace("@LIBID@", LIBID_SHAREAZA).replace("@CLSID@", CLSID_APPLICATION)
                   .replace("@EXE@", ", ".join(repr(n) for n in EXE_SERVERS))
                   .replace("@DLL@", ", ".join(repr(n) for n in PLUGIN_DLLS))
                   .splitlines())


def scoop_files(r: Release) -> Dict[str, str]:
    dl = f"{HOMEPAGE}/releases/download/v$version-previ.$matchPrevi"
    sums = {"url": f"{dl}/{SUMS_NAME}", "regex": "$sha256\\s+$basename"}
    manifest = {
        "version": r.version,
        "description": "Unofficial, maintained fork of Shareaza, a multi-network "
                       "peer-to-peer client (Gnutella2, Gnutella, eD2k, BitTorrent).",
        "homepage": HOMEPAGE,
        "license": LICENSE_ID,
        "notes": [
            "Unofficial fork of Shareaza by Prev-I. Not the original Shareaza.",
            "Shareaza keeps its settings and data per user, outside this package: this fork "
            "shares them with any Shareaza already installed. Do not install it beside "
            "another Shareaza. Uninstalling (and 'scoop update') removes the link handlers "
            "(magnet:, ed2k:, .torrent ...) and COM registrations this copy made, but only "
            "when no other Shareaza is present: if another copy or a Shareaza_is1 uninstall "
            "key exists, nothing is unregistered, and this copy's entries stay until the other "
            "copy re-registers them (an unelevated start rewrites HKCU, an elevated one HKLM); "
            "entries in the other architecture's registry view stay until removed by hand, and "
            "the script lists them. If the client was ever run elevated, uninstall and update "
            "from an elevated shell.",
            "Start it with the Start menu shortcut or the 'shareaza-previ' command.",
        ],
        "suggest": {"vcredist": "extras/vcredist2022"},
        "architecture": {
            "64bit": {"url": r.x64.url, "hash": r.x64.sha256},
            "32bit": {"url": r.x86.url, "hash": r.x86.sha256},
        },
        "innosetup": True,
        "bin": [["Shareaza.exe", "shareaza-previ"]],
        "shortcuts": [["Shareaza.exe", TITLE]],
        "uninstaller": {"script": SCOOP_UNINSTALL},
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

def check_outdir(outdir: Path) -> None:
    if outdir.exists() and (not outdir.is_dir() or any(outdir.iterdir())):
        raise Refused(f"{outdir} exists and is not an empty directory")


def render(r: Release, outdir: Path) -> list:
    check_outdir(outdir)
    written = []
    for sub, files in (("winget", winget_files(r)), ("chocolatey", chocolatey_files(r)),
                       ("scoop", scoop_files(r))):
        for rel, text in files.items():
            path = outdir / sub / rel
            path.parent.mkdir(parents=True, exist_ok=True)
            # ASCII only: PowerShell 5.1 reads BOM-less files as ANSI.
            path.write_bytes(text.encode("ascii"))
            written.append(path)
    return written


def main(argv: list) -> int:
    if len(argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    try:
        check_outdir(Path(argv[2]))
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
