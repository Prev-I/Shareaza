<#
.SYNOPSIS
Runs the client scenarios on an installed Shareaza, on a machine that is thrown away afterwards.

.DESCRIPTION
Replaces the Shareaza settings of the current user, empties the installed client's default lists of web
caches and servers, turns Windows Firewall on and blocks the client's traffic with other machines.
Nothing is put back. It refuses to run anywhere but on
a GitHub-hosted runner, unless SHAREAZA_DISPOSABLE_PROFILE is 1. Set that only in a throwaway VM.
Needs an elevated PowerShell and python on the PATH. The design is
docs/design/2026-12-30-client-scenarios-design.md.
#>
param(
    [string] $App = (Join-Path $env:ProgramFiles 'Shareaza'),
    [Parameter(Mandatory)] [string] $Work
)
Set-StrictMode -Version 3
$ErrorActionPreference = 'Stop'
if ($env:RUNNER_ENVIRONMENT -ne 'github-hosted' -and $env:SHAREAZA_DISPOSABLE_PROFILE -ne '1') {
    throw 'refusing to replace the Shareaza settings: this is not a GitHub-hosted runner'
}

$exe = Join-Path $App 'Shareaza.exe'
$key = 'HKCU:\Software\Shareaza'
$clientPort = 6346
$peerPort = 6399
$env:PYTHONUTF8 = '1'       # Python's output goes to a file, which PowerShell reads as UTF-8
if (-not (Test-Path $exe)) { throw "$exe is not there" }
if (Test-Path $Work) { throw "$Work exists: every start needs a new profile" }
if (Get-Process -Name Shareaza -ErrorAction SilentlyContinue) { throw 'Shareaza is running' }

# Runs a scenario's command. Returns its exit code; the output goes to the log.
function Invoke-Tool([string[]] $Arguments) {
    & python @Arguments 2>&1 | Out-Host
    $LASTEXITCODE
}

# Every address but those of this machine, 127.0.0.0/8 and ::1.
function Block-OtherMachines([string] $Program) {
    $other = '0.0.0.0-126.255.255.255', '128.0.0.0-255.255.255.255', '::2-ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff'
    foreach ($direction in 'Outbound', 'Inbound') {
        New-NetFirewallRule -DisplayName "Client scenarios $direction" -Direction $direction -Action Block -Profile Any `
            -Program $Program -RemoteAddress $other | Out-Null
    }
}

# The settings of a scenario, by section. The design says why the scenarios need them.
function Get-Settings([string] $Folder, [int] $Gnutella) {
    [ordered]@{
        ''           = @{ Path = $App; UserPath = "$Folder\profile" }
        Settings     = @{ FirstRun = 0; Upgrade = 0; CloseMode = 1; AlwaysOpenURLs = 1 }
        Windows      = @{ RunWizard = 1; RunWarnings = 1; RunPromote = 1 }
        VersionCheck = @{ UpdateCheck = 0; UpdateCheckAnswered = 1 }
        Connection   = @{ AutoConnect = 0; IgnoreOwnIP = 0; InPort = $clientPort; RandomPort = 0; EnableUPnP = 0
                          DeleteUPnPPorts = 0; EnableFirewallException = 0; EnableMulticast = 0 }
        Gnutella     = @{ SpecifyProtocol = 0 }
        Gnutella1    = @{ EnableAlways = $Gnutella; QueryHitUTF8 = 0 }
        Gnutella2    = @{ EnableAlways = 0 }
        eDonkey      = @{ EnableAlways = 0; AutoDiscovery = 0 }
        DC           = @{ EnableAlways = 0; AutoDiscovery = 0 }
        BitTorrent   = @{ EnableAlways = 0; EnableDHT = 0 }
        Downloads    = @{ CompletePath = "$Folder\files"; IncompletePath = "$Folder\incomplete"
                          TorrentPath = "$Folder\torrents"; CollectionPath = "$Folder\collections" }
    }
}

function Set-Settings($Settings) {
    if (Test-Path $key) { Remove-Item -Path $key -Recurse -Force }
    foreach ($section in $Settings.Keys) {
        $path = "$key\Shareaza\$section".TrimEnd('\')
        if (-not (Test-Path $path)) { New-Item -Path $path -Force | Out-Null }
        foreach ($name in $Settings[$section].Keys) {
            $value = $Settings[$section][$name]
            $type = if ($value -is [string]) { 'String' } else { 'DWord' }
            New-ItemProperty -Path $path -Name $name -Value $value -PropertyType $type -Force | Out-Null
        }
    }
}

# The client writes its settings when it closes. One that differs was not in force, or not all the time.
# A name the client does not know keeps the value written here, so this does not find it.
function Get-ChangedSettings($Settings) {
    $running = (Get-Item -Path "$key\Shareaza\Settings").GetValue('Running')
    if ("$running" -ne '0') { "the client did not save its settings when it closed: Settings.Running is '$running'" }
    foreach ($section in $Settings.Keys) {
        $item = Get-Item -Path "$key\Shareaza\$section".TrimEnd('\')
        foreach ($name in $Settings[$section].Keys) {
            $now = $item.GetValue($name)
            if ("$now" -ne "$($Settings[$section][$name])") { "$section.$name is '$now', not '$($Settings[$section][$name])'" }
        }
    }
}

function New-Folder([string] $Scenario) {
    $folder = Join-Path $Work $Scenario
    foreach ($sub in 'profile\Data', 'files', 'incomplete', 'torrents', 'collections') {
        New-Item -ItemType Directory -Path "$folder\$sub" -Force | Out-Null
    }
    $folder
}

function Start-Client([string] $Link) {
    $arguments = @('-nosplash') + @($Link | Where-Object { $_ })
    Start-Process -FilePath $exe -WorkingDirectory $App -ArgumentList $arguments -PassThru
}

# The client's TCP connections to other machines, as "address:port". The client may have closed already.
function Get-OtherMachines([int] $Id) {
    Get-NetTCPConnection -OwningProcess $Id -ErrorAction SilentlyContinue |
        Where-Object { $_.State -ne 'Listen' -and $_.RemoteAddress -notmatch '^(127\.|::1$|::$|0\.0\.0\.0$)' } |
        ForEach-Object { "$($_.RemoteAddress):$($_.RemotePort)" }
}

# Closes the client as a user does, so that it saves its data: taskkill without /F. The first message can
# land on its hidden window, so it is repeated. Returns what went wrong.
function Stop-Client($Process) {
    foreach ($attempt in 1..6) {
        & taskkill.exe /PID $Process.Id 2>&1 | Out-Null
        if ($Process.WaitForExit(20000)) {
            if ($Process.ExitCode -ne 0) { "the client ended with code $($Process.ExitCode) when it closed" }
            return
        }
    }
    $Process | Stop-Process -Force
    $Process.WaitForExit()
    'the client did not close after six requests'
}

# Starts the client, waits until $Until is true and closes it. Returns what is wrong with the run itself.
function Invoke-Client($Settings, [string] $Link, [scriptblock] $Until, [int] $Limit) {
    Set-Settings $Settings
    $client = Start-Client $Link
    $others = @{}
    $watch = [Diagnostics.Stopwatch]::StartNew()
    do {
        Start-Sleep -Milliseconds 250
        if ($client.HasExited) { "the client ended by itself with code $($client.ExitCode)"; return }
        Get-OtherMachines $client.Id | ForEach-Object { $others[$_] = $true }
    } until ((& $Until $watch.Elapsed.TotalSeconds) -or $watch.Elapsed.TotalSeconds -ge $Limit)
    Stop-Client $client
    if ($others.Count) { "the client connected to other machines: $($others.Keys -join ', ')" }
    Get-ChangedSettings $Settings
}

# A scenario passes when its own check exits with 0 and nothing is wrong with the run.
function Complete-Scenario([string] $Name, [int] $Code, [string[]] $Problems) {
    foreach ($problem in $Problems) { Write-Host "$Name`: $problem" }
    $ok = $Code -eq 0 -and -not $Problems
    $line = "$(if ($ok) { 'PASS' } else { 'FAIL' }) $Name"
    Write-Host $line
    if ($env:GITHUB_STEP_SUMMARY) { Add-Content -Path $env:GITHUB_STEP_SUMMARY -Value "- $line" }
    if (-not $ok) { $script:failed++ }
}

# --- Before the first start

foreach ($list in 'DefaultServices.dat', 'DefaultServers.dat') {
    $file = Join-Path $App "Data\$list"
    if (-not (Test-Path $file)) { throw "$file is not there: the client has another list to empty" }
    Set-Content -Path $file -Value $null -NoNewline
}

# The rule is shown to work on a copy of curl, which reaches the network without it.
New-Item -ItemType Directory -Path $Work | Out-Null
Set-NetFirewallProfile -All -Enabled True
$probe = Join-Path $Work 'probe.exe'
Copy-Item (Join-Path $env:SystemRoot 'System32\curl.exe') $probe
$ask = '--silent', '--output', 'NUL', '--connect-timeout', '5', '--max-time', '20', 'https://github.com/'
& $probe --retry 3 --retry-all-errors @ask
if ($LASTEXITCODE -ne 0) { throw "no network without the rule (curl $LASTEXITCODE), so the rule cannot be checked" }
Block-OtherMachines $probe
foreach ($i in 1..10) {
    & $probe @ask
    $code = $LASTEXITCODE
    if ($code -ne 0) { break }
    Start-Sleep 1       # the rule may take a moment
}
# 7: no connection, 28: no answer. Any other error is not the rule's work.
if ($code -notin 7, 28) { throw "the firewall rule does not block connections to other machines (curl $code)" }
& "$env:SystemRoot\System32\curl.exe" --retry 3 --retry-all-errors @ask
if ($LASTEXITCODE -ne 0) { throw "the network went away during the check of the rule (curl $LASTEXITCODE)" }
Block-OtherMachines $exe
Write-Host "The firewall rule blocks connections to other machines (curl $code)."

$failed = 0
$tools = $PSScriptRoot

# --- Scenario 1: the saved host cache. The client only has to load it and save it again.

$folder = New-Folder 'host-cache'
$file = "$folder\profile\Data\HostCache.dat"
if ((Invoke-Tool "$tools\hostcache_scenario.py", 'prepare', $file) -ne 0) { throw 'the host cache could not be written' }
$problems = @(Invoke-Client (Get-Settings $folder 0) '' { param($Seconds) $Seconds -ge 15 } 15)
Complete-Scenario 'saved host cache' (Invoke-Tool "$tools\hostcache_scenario.py", 'check', $file) $problems

# --- Scenario 2: the text of an incoming query. The local peer listens before the client starts.

$folder = New-Folder 'query-text'
if ((Invoke-Tool "$tools\query_scenario.py", 'prepare', "$folder\files") -ne 0) { throw 'the shared file could not be written' }
$output = "$folder\check.txt"
$check = Start-Process -FilePath python -ArgumentList "`"$tools\query_scenario.py`"", 'check', $peerPort `
    -RedirectStandardOutput $output -RedirectStandardError "$folder\check-errors.txt" -NoNewWindow -PassThru
$null = $check.Handle       # without it, ExitCode stays empty
$listening = $false
foreach ($i in 1..40) {
    if (Get-NetTCPConnection -LocalPort $peerPort -State Listen -ErrorAction SilentlyContinue) { $listening = $true; break }
    Start-Sleep -Milliseconds 250
}
if (-not $listening) { Get-Content $output, "$folder\check-errors.txt" | Out-Host; throw 'the local peer does not listen' }
# The check has its own limits, which add up to less than this.
$problems = @(Invoke-Client (Get-Settings $folder 1) "shareaza:host:127.0.0.1:$peerPort" { $check.HasExited } 240)
if (-not $check.WaitForExit(5000)) { $check | Stop-Process -Force; $check.WaitForExit(); $problems += 'the check did not end' }
Get-Content $output, "$folder\check-errors.txt" | Out-Host
Complete-Scenario 'text of an incoming query' $check.ExitCode $problems

if ($failed) { throw "$failed scenario(s) failed" }
# The result is that of the checks above, not of the last program.
exit 0
