# Upgrade checks shared by the upgrade jobs of .github/workflows/packaging-test.yml.
# Dot-source it after ci-checks.ps1: . packaging/upgrade-checks.ps1
#
# Invoke-UpgradeScenario installs an older release, writes non-default
# preferences into the runner's own HKCU profile, starts and closes the client,
# upgrades in place, starts it twice more, and writes one table: each preference
# before and after every step, with its classification. It throws on an
# unexpected reset. Only a disposable profile is accepted: the GitHub runner is
# a throwaway VM, and a developer's PC is refused.
#
# What may change an upgrade is decided here, from the sources, never from the
# observed result (SmartUpgrade in shareaza/Settings.cpp and setup/scripts/main.iss):
#   Language    The installer's ResetLanguages ([Code], called at ssDone) writes
#               Settings\Language and Settings\LanguageRTL with the installer's
#               language, and switches that language skin on and the others off, at
#               every installer run, fresh installs included. Installer upgrades only.
#               The installer's language is the one in the uninstall key: /LANG=, else
#               the language of the earlier install. The old release is installed with
#               /LANG=it, and the upgrade passes none, as the Chocolatey and winget
#               silent arguments do, so a client or installer reset to English is
#               caught. The harness writes the Italian skin itself.
#   EnableUPnP  The installer's [Registry] section writes Connection\EnableUPnP at
#               every install: 1 when the upnp task is selected, else 0. Installer
#               upgrades only. The client's default is 1, so an installer upgrade
#               cannot tell this migration from a reset to the default.
#   CompletePath
#               The installer deletes Downloads\CompletePath at ssInstall when the
#               folder does not exist (main.iss), and the client resets it at start
#               when the folder cannot be created (Settings.cpp). The test keeps the
#               folder present, so neither rule applies.
#   UpdateCheck No installer rule and no SmartUpgrade block touches it. It is on by
#               default since 2.8.1 and off before, so the test turns it off: a reset
#               shows once the upgraded client is 2.8.1 or later.
# SmartUpgrade has no block for any of the four settings as of SmartVersion 64.

$script:ProfileKey = 'HKCU:\Software\Shareaza\Shareaza'

# The user's choices, all different from the client's defaults (Settings.cpp).
# Section '' is the root of the key. EnableUPnP defaults to 1, and the installer
# writes 1 on a default install, so the user turning it off is the later choice.
function Get-UserPreferences([string]$DownloadDir) {
    @(
        [pscustomobject]@{ Name = 'Language';     Section = 'Settings';     Value = 'it';         Type = 'String' }
        [pscustomobject]@{ Name = 'CompletePath'; Section = 'Downloads';    Value = $DownloadDir; Type = 'String' }
        [pscustomobject]@{ Name = 'UpdateCheck';  Section = 'VersionCheck'; Value = 0;            Type = 'DWord' }
        [pscustomobject]@{ Name = 'EnableUPnP';   Section = 'Connection';   Value = 0;            Type = 'DWord' }
    )
}

function Get-RegistryValueText([string]$Section, [string]$Name) {
    $path = if ($Section) { "$script:ProfileKey\$Section" } else { $script:ProfileKey }
    $item = Get-ItemProperty -Path $path -Name $Name -ErrorAction SilentlyContinue
    if ($null -eq $item) { return '<unset>' }
    "$($item.$Name)"
}

function Set-RegistryValue([string]$Section, [string]$Name, $Value, [string]$Type) {
    $path = if ($Section) { "$script:ProfileKey\$Section" } else { $script:ProfileKey }
    if (-not (Test-Path $path)) { New-Item -Path $path -Force | Out-Null }
    New-ItemProperty -Path $path -Name $Name -Value $Value -PropertyType $Type -Force | Out-Null
}

function Assert-DisposableProfile {
    if ($env:RUNNER_ENVIRONMENT -ne 'github-hosted' -and $env:SHAREAZA_DISPOSABLE_PROFILE -ne '1') {
        throw 'refusing to write Shareaza settings: this is not a GitHub-hosted runner. Set SHAREAZA_DISPOSABLE_PROFILE=1 only in a throwaway VM.'
    }
    if (Test-Path 'HKCU:\Software\Shareaza') { throw 'HKCU\Software\Shareaza already exists: the profile is not clean' }
    if (@(Get-ShareazaArp).Count) { throw 'Shareaza is installed already' }
}

function Set-HarnessSettings {
    # Keeps the client from opening dialogs and from contacting anyone, so that a run
    # can be closed with WM_CLOSE. These are not preferences under test.
    Set-RegistryValue 'Settings' 'FirstRun' 0 DWord
    Set-RegistryValue 'Settings' 'CloseMode' 1 DWord           # exit when the window is closed
    Set-RegistryValue 'Windows' 'RunWizard' 1 DWord
    Set-RegistryValue 'Windows' 'RunWarnings' 1 DWord
    Set-RegistryValue 'Windows' 'RunPromote' 1 DWord
    Set-RegistryValue 'VersionCheck' 'NextCheck' ([int]-1) DWord   # 0xFFFFFFFF: never check, even if UpdateCheck is reset
    Set-RegistryValue 'VersionCheck' 'UpdateCheckAnswered' 1 DWord # else 2.8.1 and later ask about UpdateCheck=0
    foreach ($n in 'BitTorrent', 'Gnutella1', 'Gnutella2', 'eDonkey', 'DC') { Set-RegistryValue $n 'EnableAlways' 0 DWord }
    Set-RegistryValue 'BitTorrent' 'EnableDHT' 0 DWord
    Set-RegistryValue 'Connection' 'AutoConnect' 0 DWord
}

$script:SurrogateNotes = New-Object System.Collections.Generic.List[string]

function Invoke-ClientCycle([string]$Exe, [int]$Seconds = 20, [int]$SurrogateWaitSeconds = 120) {
    # Starts the client, checks that it stays up, and closes it with WM_CLOSE (taskkill
    # without /F) so that it saves its settings, as oracle-windows.yml does. The first
    # message can land on the hidden 'Shareaza Remote' window, so it is repeated.
    $p = Start-Process -FilePath $Exe -WorkingDirectory (Split-Path -Parent $Exe) -PassThru
    Start-Sleep -Seconds $Seconds
    $p.Refresh()
    if ($p.HasExited) { throw "$Exe exited after less than $Seconds s with code $($p.ExitCode)" }
    $exited = $false
    foreach ($attempt in 1..6) {
        & taskkill.exe /IM Shareaza.exe 2>&1 | ForEach-Object { "taskkill $attempt`: $_" }
        foreach ($i in 1..6) { Start-Sleep 5; if (-not (Get-Process -Name Shareaza -ErrorAction SilentlyContinue)) { $exited = $true; break } }
        if ($exited) { Write-Output "client closed by taskkill, attempt $attempt"; break }
    }
    $global:LASTEXITCODE = 0
    # The client leaves COM Surrogate (dllhost.exe) processes holding its DLLs for a few
    # seconds after it closes. A setup started then cannot close them, and a silent one
    # aborts with exit code 5 ("Setup was unable to automatically
    # close all applications"). Wait for them, and record how long each one lived after
    # the client closed; stop what is left after the wait.
    $dir = (Split-Path -Parent $Exe) + '\'
    $seen = @{}
    $watch = [Diagnostics.Stopwatch]::StartNew()
    do {
        foreach ($proc in Get-Process -Name dllhost -ErrorAction SilentlyContinue) {
            if ($seen.ContainsKey($proc.Id)) { continue }
            if (@($proc.Modules 2>$null | Where-Object { $_.FileName -like "$dir*" }).Count) { $seen[$proc.Id] = $true }
        }
        $left = @($seen.Keys | Where-Object { Get-Process -Id $_ -ErrorAction SilentlyContinue })
        if ($left.Count -eq 0 -and $seen.Count -gt 0) { break }
        if ($seen.Count -eq 0 -and $watch.Elapsed.TotalSeconds -ge 10) { break }
        Start-Sleep -Seconds 2
    } while ($watch.Elapsed.TotalSeconds -lt $SurrogateWaitSeconds)
    $left = @($seen.Keys | Where-Object { Get-Process -Id $_ -ErrorAction SilentlyContinue })
    $note = if ($seen.Count -eq 0) { "no COM Surrogate held files of $dir 10 s after the client closed" }
            elseif ($left.Count -eq 0) { "$($seen.Count) COM Surrogate(s) holding files of $dir exited by themselves $([int]$watch.Elapsed.TotalSeconds) s after the client closed" }
            else { "$($left.Count) of $($seen.Count) COM Surrogate(s) still held files of $dir after $SurrogateWaitSeconds s and were stopped" }
    Write-Output $note
    $script:SurrogateNotes.Add($note)
    foreach ($id in $left) { Stop-Process -Id $id -Force -ErrorAction SilentlyContinue }
    if (-not $exited) {
        Get-Process -Name Shareaza -ErrorAction SilentlyContinue | Stop-Process -Force
        throw 'the client did not exit after six WM_CLOSE attempts'
    }
}

function Get-InnoValue([string]$Name) {
    $arp = @(Get-ShareazaArp)
    if ($arp.Count -eq 1) { $arp[0].$Name } else { $null }
}

function Get-Snapshot($Prefs) {
    $s = [ordered]@{}
    foreach ($p in $Prefs) { $s[$p.Name] = Get-RegistryValueText $p.Section $p.Name }
    # Recorded, not judged.
    $s['SmartVersion'] = Get-RegistryValueText 'Settings' 'SmartVersion'
    $s['LanguageRTL'] = Get-RegistryValueText 'Settings' 'LanguageRTL'
    $skins = Get-ItemProperty -Path "$script:ProfileKey\Skins" -ErrorAction SilentlyContinue
    $on = @(if ($skins) { $skins.PSObject.Properties | Where-Object { $_.Name -like 'Languages\*' -and $_.Value -eq 1 } | ForEach-Object { $_.Name -replace '^Languages\\default-|\.xml$', '' } })
    $s['Language skins on'] = if ($on.Count) { ($on | Sort-Object) -join ',' } else { '<none>' }
    $s
}

function Get-ExpectedMigrations($Prefs, [bool]$InstallerRuns, [string]$OldLanguage) {
    # Name -> @{ Value; Source } for each preference a documented rule may rewrite.
    $m = @{}
    if (-not $InstallerRuns) { return $m }
    # A silent upgrade passes no /LANG=, so the installer keeps the language of the install it replaces.
    $m['Language'] = @{ Value = "$OldLanguage"; Source = "installer ResetLanguages writes the installer language, the earlier install's ($OldLanguage), at every run (main.iss [Code])" }
    $tasks = @("$(Get-InnoValue 'Inno Setup: Selected Tasks')" -split ',')
    $m['EnableUPnP'] = @{ Value = $(if ($tasks -contains 'upnp') { '1' } else { '0' }); Source = 'installer [Registry] writes EnableUPnP from its upnp task at every install (main.iss)' }
    $m
}

function Get-Classification([string]$Name, $Stages, $Migrations) {
    # $Stages: ordered Name -> value of that preference at each step. Returns text and ok.
    $user = $Stages['written']
    if ($Stages['first launch'] -ne $user) {
        return @{ Ok = $false; Text = "UNEXPECTED RESET by the first launch of the old client: '$user' became '$($Stages['first launch'])'" }
    }
    $after = @('upgraded', 'first launch after upgrade', 'after restart' | ForEach-Object { $Stages[$_] })
    if (@($after | Select-Object -Unique).Count -ne 1) {
        return @{ Ok = $false; Text = "UNEXPECTED RESET: the value changes after the upgrade: $($after -join ' -> ')" }
    }
    $final = $after[0]
    if ($final -eq $user) { return @{ Ok = $true; Text = 'kept' } }
    if ($Migrations.ContainsKey($Name) -and $Migrations[$Name].Value -eq $final) {
        return @{ Ok = $true; Text = "documented migration: $($Migrations[$Name].Source)" }
    }
    @{ Ok = $false; Text = "UNEXPECTED RESET: '$user' became '$final' and no documented rule writes it" }
}

function Write-UpgradeReport([string]$Channel, [string]$From, [string]$To, $Prefs, $Snapshots, $Migrations) {
    $stageNames = @($Snapshots.Keys)
    $lines = New-Object System.Collections.Generic.List[string]
    $lines.Add("#### Upgrade preferences: $Channel, $From to $To")
    $lines.Add('')
    $lines.Add('| Setting | ' + ($stageNames -join ' | ') + ' | Classification |')
    $lines.Add('|---|' + (($stageNames | ForEach-Object { '---|' }) -join '') + '---|')
    $bad = @()
    foreach ($p in $Prefs) {
        $stages = [ordered]@{}
        foreach ($s in $stageNames) { $stages[$s] = $Snapshots[$s][$p.Name] }
        $c = Get-Classification $p.Name $stages $Migrations
        if (-not $c.Ok) { $bad += "$($p.Section)\$($p.Name): $($c.Text)" }
        $cells = ($stageNames | ForEach-Object { '`' + $stages[$_] + '`' }) -join ' | '
        $lines.Add("| $($p.Section)\$($p.Name) | $cells | $($c.Text) |")
    }
    foreach ($k in 'SmartVersion', 'LanguageRTL', 'Language skins on') {
        $cells = ($stageNames | ForEach-Object { '`' + $Snapshots[$_][$k] + '`' }) -join ' | '
        $lines.Add("| $k | $cells | not judged |")
    }
    if ($script:SurrogateNotes.Count) {
        $lines.Add('')
        $lines.Add('COM Surrogates after each client close: ' + (($script:SurrogateNotes | ForEach-Object { "$_" }) -join '; ') + '.')
    }
    $text = $lines -join "`n"
    Write-Output $text
    if ($env:GITHUB_STEP_SUMMARY) { Add-Content -Path $env:GITHUB_STEP_SUMMARY -Value "$text`n" }
    if ($bad.Count) { throw "unexpected preference reset:`n$($bad -join "`n")" }
}

function Get-TagVersion([string]$Tag) { $Tag -replace '^v(\d+(\.\d+){3})-previ\.\d+$', '$1' }

function Get-RenderedPublisher([string]$Out) {
    (Select-String -Path (Get-ChildItem "$Out\winget" -Recurse -Filter *.installer.yaml).FullName -Pattern 'Publisher: "(.+)"').Matches[0].Groups[1].Value
}

function Invoke-UpgradeScenario {
    # InstallOld installs $From and checks it; Upgrade upgrades to $To in place and checks
    # it; FindExe returns the path of the installed Shareaza.exe. InstallerRuns says
    # whether the upgrade runs the Inno Setup installer (everything but Scoop).
    param(
        [string]$Channel, [string]$From, [string]$To,
        [scriptblock]$InstallOld, [scriptblock]$Upgrade, [scriptblock]$FindExe,
        [bool]$InstallerRuns = $true
    )
    Assert-DisposableProfile
    Write-Output "=== $Channel upgrade: $From to $To"
    if ($env:GITHUB_STEP_SUMMARY) { Add-Content -Path $env:GITHUB_STEP_SUMMARY -Value "### $Channel, $From to $To`n" }
    & $InstallOld
    $exe = & $FindExe
    Write-Output "installed $From at $exe"
    # The language the installer recorded for the old install: /LANG=it was passed.
    $oldLanguage = Get-InnoValue 'Inno Setup: Language'
    if ($InstallerRuns -and $oldLanguage -ne 'it') { throw "the old install recorded language '$oldLanguage', not 'it': /LANG=it had no effect" }
    $downloads = Join-Path $env:RUNNER_TEMP 'ShareazaDownloads'
    New-Item -ItemType Directory -Force $downloads | Out-Null
    $prefs = @(Get-UserPreferences $downloads)
    Set-HarnessSettings
    foreach ($p in $prefs) { Set-RegistryValue $p.Section $p.Name $p.Value $p.Type }
    # The client takes Settings\Language from the language skin that is switched on
    # (Skin.cpp), so choosing Italian also switches that skin on and English off.
    Set-RegistryValue 'Skins' 'Languages\default-it.xml' 1 DWord
    Set-RegistryValue 'Skins' 'Languages\default-en.xml' 0 DWord
    $snaps = [ordered]@{}
    $snaps['written'] = Get-Snapshot $prefs
    Invoke-ClientCycle $exe
    $snaps['first launch'] = Get-Snapshot $prefs
    & $Upgrade
    $exe = & $FindExe
    Write-Output "upgraded to $To at $exe"
    $snaps['upgraded'] = Get-Snapshot $prefs
    Invoke-ClientCycle $exe
    $snaps['first launch after upgrade'] = Get-Snapshot $prefs
    Invoke-ClientCycle $exe
    $snaps['after restart'] = Get-Snapshot $prefs
    $migrations = Get-ExpectedMigrations $prefs $InstallerRuns $oldLanguage
    Write-UpgradeReport $Channel $From $To $prefs $snaps $migrations
}

function Get-InstalledExe { Join-Path @(Get-ShareazaArp)[0].InstallLocation 'Shareaza.exe' }

function Invoke-InnoProcess([string]$Exe, [string[]]$Arguments, [string]$What, [string]$Log = '') {
    # A hung installer must not hold the job for 45 minutes without a trace.
    $p = Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru
    if (-not $p.WaitForExit(240000)) {
        Write-Output "::error::$What did not finish in 4 minutes"
        if ($Log -and (Test-Path $Log)) { Get-Content $Log -Tail 60 }
        Get-Process | Where-Object { $_.Name -match 'iShareaza|unins' } | Stop-Process -Force
        throw "$What hung"
    }
    if ($p.ExitCode -ne 0) {
        if ($Log -and (Test-Path $Log)) { Get-Content $Log -Tail 60 }
        throw "$What exited with $($p.ExitCode)$(if ($Log) { "; see $Log" })"
    }
}

function Invoke-Installer([string]$Exe, [string]$Log, [string[]]$Extra = @()) {
    # The silent switches the Chocolatey and winget packages use, then $Extra. No /TASKS:
    # Inno Setup then reuses the tasks of the earlier install, as it does for a person upgrading.
    Invoke-InnoProcess $Exe (@('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/SP-', "/LOG=`"$Log`"") + $Extra) "the installer $Exe" $Log
}

function Invoke-Uninstaller([string]$Exe) {
    Invoke-InnoProcess $Exe @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART') 'the uninstaller'
}

function Get-VerifiedInstaller([string]$Dir) {
    # The one x64 installer in $Dir, checked against the SHA256SUMS.txt beside it.
    $exe = @(Get-ChildItem $Dir -Filter 'iShareaza_*_x64_Release_*.exe')
    if ($exe.Count -ne 1) { throw "expected one x64 installer in $Dir, found $($exe.Count)" }
    $line = @(Get-Content "$Dir\SHA256SUMS.txt" | Where-Object { $_ -match [regex]::Escape($exe[0].Name) })
    if ($line.Count -ne 1) { throw "SHA256SUMS.txt in $Dir does not list $($exe[0].Name) once" }
    $want = ($line[0] -split ' ')[0]
    $got = (Get-FileHash $exe[0].FullName -Algorithm SHA256).Hash
    if ($got -ne $want) { throw "$($exe[0].Name) has SHA-256 $got, expected $want" }
    $exe[0].FullName
}

function Get-InstallerVersion([string]$Path) { ([IO.Path]::GetFileName($Path) -replace '^iShareaza_(\d+(\.\d+){3})_x64_.*$', '$1') }

function Install-WingetManifest([string]$Manifest, [string]$Log, [string[]]$Custom = @()) {
    # A hung installer must not hold the job for 30 minutes without a trace. The upgrade
    # is 'install --manifest' of the newer version: winget 1.30 answers 'upgrade --manifest'
    # with "No installed package found", since a package installed from a local manifest
    # has no source to match, and refuses --log with upgrade.
    $wingetArgs = @('install', '--manifest', "`"$Manifest`"", '--silent', '--accept-package-agreements', '--disable-interactivity', '--verbose-logs', '--log', "`"$Log`"")
    if ($Custom.Count) { $wingetArgs += @('--custom', "`"$($Custom -join ' ')`"") }
    $install = Start-Process -FilePath winget -PassThru -NoNewWindow -ArgumentList $wingetArgs
    if (-not $install.WaitForExit(240000)) {
        Write-Output '::error::winget install did not finish in 4 minutes'
        if (Test-Path $Log) { Get-Content $Log -Tail 80 }
        Get-Process | Where-Object { $_.Name -match 'winget|iShareaza' } | Stop-Process -Force
        throw 'winget install hung'
    }
    if ($install.ExitCode -ne 0) { if (Test-Path $Log) { Get-Content $Log -Tail 80 }; throw "winget install exited with $($install.ExitCode)" }
}

function Get-WingetManifestDir([string]$Out) {
    (Get-ChildItem "$Out\winget\manifests" -Recurse -Directory | Where-Object { Get-ChildItem $_.FullName -Filter *.installer.yaml }).FullName
}
