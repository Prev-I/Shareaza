#Requires -Version 5.1
<#
.SYNOPSIS
    Save your own Shareaza setup, then download, verify and silently install a
    Shareaza client for oracle testing.

.DESCRIPTION
    Official: Shareaza 2.7.10.2 x64 from SourceForge, checked against the SHA-256
    SourceForge publishes. Fork: this fork's x64 build from a published GitHub
    release, checked against the release's SHA256SUMS.txt. With -InstallerDir, the
    fork's build comes from a local folder instead, such as an unpublished build's
    artifact, checked against the SHA256SUMS.txt in that folder.

    Before installing, it saves your existing Shareaza settings, data folder,
    DefaultServices.dat and installed version (once per test session), because
    the installer itself changes some of them. Restore-Oracle.ps1 puts them back.

    The silent install keeps the installer's Windows Firewall exception and turns
    off its UPnP, desktop and quick-launch tasks. It never launches Shareaza.

    Run it from PowerShell opened as administrator from your own account.

.EXAMPLE
    .\Install-Shareaza.ps1 -Client Official
.EXAMPLE
    .\Install-Shareaza.ps1 -Client Fork -ReleaseTag v2.8.1.0-previ.17
.EXAMPLE
    .\Install-Shareaza.ps1 -Client Fork -InstallerDir .\build
#>
[CmdletBinding()]
param(
    [ValidateSet('Official', 'Fork')]
    [string] $Client = 'Official',
    [string] $ReleaseTag = 'v2.8.1.0-previ.17',
    [string] $Repository = 'gnutella2-community/Shareaza',
    # A folder holding one *_x64_Release_*.exe and a SHA256SUMS.txt naming it.
    [string] $InstallerDir = '',
    [string] $WorkDir = (Join-Path $env:USERPROFILE 'ShareazaOracle')
)
. (Join-Path $PSScriptRoot 'OracleCommon.ps1')
$WorkDir = Resolve-WorkDir $WorkDir
Assert-Admin
Assert-NotRunning
Assert-SameVolume $WorkDir
Assert-NotRestoring $WorkDir

if ($InstallerDir -and $Client -ne 'Fork') { throw '-InstallerDir applies to -Client Fork only.' }
if ($InstallerDir -and $PSBoundParameters.ContainsKey('ReleaseTag')) { throw 'Give -InstallerDir or -ReleaseTag, not both.' }

# The one x64 Release installer a SHA256SUMS.txt names: its file name and upper-case hash.
function Get-X64Installer([string] $Sums, [string] $Source) {
    # Lines are "<hash> <name>" or "<hash> *<name>".
    $lines = @(Get-Content $Sums | Where-Object { $_ -match '^[0-9a-fA-F]{64} [ *][^\\/:*?"<>|\s]+_x64_Release_[^\\/:*?"<>|\s]+\.exe$' })
    if ($lines.Count -ne 1) { throw "Expected one x64 installer in $Source's SHA256SUMS.txt, found $($lines.Count)." }
    $name = ($lines[0] -replace '^[0-9a-fA-F]{64} [ *]', '')
    if ([IO.Path]::GetFileName($name) -ne $name) { throw "Unexpected installer name in SHA256SUMS.txt: $name" }
    return @{ Name = $name; Hash = ($lines[0] -split ' ')[0].ToUpperInvariant() }
}

$downloads = Join-Path $WorkDir 'installers'
New-Item -ItemType Directory -Force -Path $downloads | Out-Null
# SourceForge serves an HTML page, not the file, to Windows PowerShell's browser-like
# default user agent; the hash check below would catch it, but this avoids it.
$agent = 'Wget/1.21.4'

if ($Client -eq 'Official') {
    $name = 'Shareaza_2.7.10.2_x64.exe'
    $url = 'https://downloads.sourceforge.net/project/shareaza/Shareaza/Shareaza-2.7.10.2/Shareaza_2.7.10.2_x64.exe'
    $expected = 'D6FF141D69A3AF53F8F7547B40E308A4E2AA4818EEB28DA827D7545165EF3051'   # published by SourceForge
    $exe = Join-Path $downloads $name
    Write-Host "Downloading $name from SourceForge"
    Invoke-WebRequest -UseBasicParsing -UserAgent $agent -Uri $url -OutFile $exe
} elseif ($InstallerDir) {
    # An unpublished build: its own SHA256SUMS.txt, written by the build job, names the installer.
    $dir = (Resolve-Path -LiteralPath $InstallerDir).Path
    $found = Get-X64Installer (Join-Path $dir 'SHA256SUMS.txt') $dir
    $name = $found.Name; $expected = $found.Hash
    $exe = Join-Path $dir $name
    if (-not (Test-Path -LiteralPath $exe)) { throw "$name is listed in SHA256SUMS.txt but not in $dir." }
    Write-Host "Using $name from $dir"
} else {
    # The release's own SHA256SUMS.txt names its installers, so no GitHub API call
    # is needed: the API's anonymous limit is easily reached on a shared address.
    $base = "https://github.com/$Repository/releases/download/$ReleaseTag"
    $sums = Join-Path $downloads 'SHA256SUMS.txt'
    Write-Host "Downloading SHA256SUMS.txt from $ReleaseTag"
    Invoke-WebRequest -UseBasicParsing -UserAgent $agent -Uri "$base/SHA256SUMS.txt" -OutFile $sums
    $found = Get-X64Installer $sums $ReleaseTag
    $name = $found.Name; $expected = $found.Hash
    # The default release's hash is pinned here as well, so a replaced release is caught.
    $pinned = @{
        'v2.7.10.6-previ.1' = '731FCA2A95BEF41F2A3EFC83837B8FA164C7482D82896ED6CA32F8F36EF8DEDF'
        'v2.7.10.6-previ.2' = '8A818CAAAA98B43ABDA6FF2E75789E80795641DE9F60A476580DB16E08A9F256'
        'v2.7.10.6-previ.3' = 'F55DCB85E43688599D078B47CF7B6A4723DE54D0CB4E2EC58D5B859CBB5AFCF3'
        'v2.7.10.6-previ.4' = '92EC881A9A85E3819A4F238845BA30BEB2F3FF8B67675B60A7E88DED0134CB02'
        'v2.7.11.0-previ.5' = 'D53E5878248A8F4660AB19521C127CC555BCDE9072F3CAF0C56A81E2871F98E8'
        'v2.7.11.1-previ.6' = 'C1879EB653597D5D9D8183B2B85E35E22B534CD5D9532881A5A8029B46863C33'
        'v2.7.11.2-previ.7' = 'ABB4354B5A74470201156FA9CCA52E6EEBFA0F816D7AD2B1BB9A513A4266C511'
        'v2.7.11.3-previ.8' = '9D53173C505FFBBABA921CECB61E90FB3EE20B735F7603516A17662E59703181'
        'v2.7.11.4-previ.9' = '8FFBC51776B498AF7356445C52E9F5784C11774808DF70E494512E8AF8A174EA'
        'v2.7.11.5-previ.10' = '79CC8D4446689EEF05EC4A18CF859B5A1DE303A6A3EC3B8BE1650FC74C757212'
        'v2.7.11.6-previ.11' = '82873B98C63EB6BB398A6FC5B0F856E39DB157B7AE4561F4A8C1E43719F0D4DA'
        'v2.7.11.7-previ.12' = 'BECE73C0F6F28C4A9980A08B56D66E9CAB47EB27EC7F122AF1A7EE87B8B01C79'
        'v2.7.11.8-previ.13' = '74DF6D59B8EBC68170F505FD65D68370BFF151008DA5860A36FA958F74285177'
        'v2.7.11.9-previ.14' = 'C7A9085518911A8756D1A2E51C1B520CDEC2CBC3E7F51BBABDC781DE82ED051C'
        'v2.7.11.10-previ.15' = 'E0048840F8C4CAB019E4C5821AA4F3B82F4633CA3BABA966E9DE7CAE2A0D67A5'
        'v2.8.0.0-previ.16' = '12DFBE158F4CD7F45ABE727EE703210A05B06E56C04EA529F53CB697F365730A'
        'v2.8.1.0-previ.17' = '7092DB57265DAA819936D412B0016F201BE096CD4937EB85F2B510BD255AD844'
    }
    if ($pinned.ContainsKey($ReleaseTag) -and $pinned[$ReleaseTag] -ne $expected) {
        throw "SHA256SUMS.txt of $ReleaseTag lists $expected, not the pinned $($pinned[$ReleaseTag]). Not installing."
    }
    $exe = Join-Path $downloads $name
    Write-Host "Downloading $name from $ReleaseTag"
    Invoke-WebRequest -UseBasicParsing -UserAgent $agent -Uri "$base/$name" -OutFile $exe
}

$actual = (Get-FileHash -Algorithm SHA256 -Path $exe).Hash
if ($actual -ne $expected) { throw "$name has SHA-256 $actual, expected $expected. Not installing." }
Write-Host "SHA-256 OK: $actual"

Backup-UserSetup $WorkDir

$log = Join-Path $WorkDir "install-$Client.log"
$arguments = @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/SP-',
               '/MERGETASKS="firewall,!upnp,!desktopicon,!quicklaunch"', "/LOG=`"$log`"")
Write-Host "Installing $name silently"
$code = Invoke-Native $exe $arguments
if ($code -ne 0) { throw "The installer exited with $code; see $log" }
if (-not (Select-String -Path $log -SimpleMatch 'Installation process succeeded.' -Quiet)) {
    throw "The installer did not report success; see $log"
}

$app = Get-ShareazaApp
if (-not (Test-Path (Join-Path $app 'Shareaza.exe'))) { throw "Shareaza.exe not found in $app" }
# With no Shareaza before the test, keep the stock discovery list for Restore-Oracle.ps1.
$stock = Join-Path $WorkDir 'session\DefaultServices.dat'
if (-not (Test-Path $stock)) { Copy-Item (Join-Path $app 'Data\DefaultServices.dat') $stock }
Write-Host "Installed $Client $(Get-InstalledVersion) in $app"
Write-Host 'Next: .\Prepare-Oracle.ps1. Do not start Shareaza before it: the install has just reset part of its settings.'
