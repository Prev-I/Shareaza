# Checks shared by the jobs of .github/workflows/packaging-test.yml.
# Dot-source it: . packaging/ci-checks.ps1

$script:UninstallKeys = @(
    'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Shareaza_is1',
    'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\Shareaza_is1',
    'HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Shareaza_is1'
)

function Get-ShareazaArp {
    # The Shareaza_is1 uninstall entries that exist now (none, or one per registry view).
    @($script:UninstallKeys | Where-Object { Test-Path $_ } | ForEach-Object { Get-ItemProperty -Path $_ })
}

function Assert-ShareazaInstalled([string]$Version, [string]$Publisher = '') {
    $arp = @(Get-ShareazaArp)
    if ($arp.Count -ne 1) { throw "expected one Shareaza_is1 uninstall key, found $($arp.Count)" }
    $arp[0] | Format-List DisplayName, DisplayVersion, Publisher, InstallLocation, UninstallString | Out-String | Write-Output
    if ($arp[0].DisplayName -ne "Shareaza $Version") { throw "DisplayName is '$($arp[0].DisplayName)', expected 'Shareaza $Version'" }
    if ($Publisher -and $arp[0].Publisher -ne $Publisher) { throw "Publisher is '$($arp[0].Publisher)', expected '$Publisher'" }
    $exe = Join-Path $arp[0].InstallLocation 'Shareaza.exe'
    if (-not (Test-Path $exe)) { throw "$exe is missing" }
    Write-Output "Installed: $exe"
}

function Assert-ShareazaRemoved {
    $arp = @(Get-ShareazaArp)
    if ($arp.Count) { throw "Shareaza_is1 uninstall key is still present" }
    Write-Output 'Uninstall key is gone.'
}

function Test-ShareazaLaunch([string]$Exe, [int]$Seconds = 15) {
    # Starts the client, waits, and fails if it exited. Always stops it.
    $p = Start-Process -FilePath $Exe -PassThru
    try {
        Start-Sleep -Seconds $Seconds
        $p.Refresh()
        if ($p.HasExited) { throw "$Exe exited after less than $Seconds s with code $($p.ExitCode)" }
        Write-Output "$Exe was still running after $Seconds s (pid $($p.Id))."
    } finally {
        Get-Process -Name Shareaza -ErrorAction SilentlyContinue | Stop-Process -Force
    }
}

function Get-ClassesUnder([string]$Dir) {
    # COM keys under HKEY_CLASSES_ROOT\CLSID whose data names a file in $Dir.
    $out = & reg.exe query 'HKCR\CLSID' /s /f $Dir /d 2>$null
    @($out | Where-Object { $_ -match [regex]::Escape($Dir) } | ForEach-Object { $_.Trim() })
    $global:LASTEXITCODE = 0  # reg.exe exits 1 when nothing matches
}

function Get-ComRegistrationsUnder([string]$Dir) {
    # COM class and type library entries, in every hive and view that a registration
    # can land in, whose data names a file under $Dir.
    $roots = foreach ($leaf in 'CLSID', 'TypeLib') {
        "HKCU\Software\Classes\$leaf"
        "HKCU\Software\Classes\WOW6432Node\$leaf"
        "HKLM\SOFTWARE\Classes\$leaf"
        "HKLM\SOFTWARE\WOW6432Node\Classes\$leaf"
    }
    foreach ($root in $roots) {
        $out = & reg.exe query $root /s /f $Dir /d 2>$null
        $out | Where-Object { $_ -match [regex]::Escape($Dir) } | ForEach-Object { "$root : $($_.Trim())" }
    }
    $global:LASTEXITCODE = 0
}

function Assert-NoComRegistrationsUnder([string]$Dir) {
    $left = @(Get-ComRegistrationsUnder $Dir)
    if ($left.Count) {
        $left | Out-Host
        throw "$($left.Count) COM entries still point into $Dir"
    }
    Write-Output "No COM class or type library entry points into $Dir."
}

function Get-ClassesTreeUnder([string]$Dir) {
    # Every value in the HKCU and HKLM Classes trees (class, type library, protocol and
    # file-type handlers, anything) and in HKCU\Software\Magnet (the magnet handler list)
    # that names a file under $Dir.
    foreach ($root in 'HKCU\Software\Classes', 'HKLM\SOFTWARE\Classes', 'HKCU\Software\Magnet') {
        $out = & reg.exe query $root /s /f $Dir /d 2>$null
        $out | Where-Object { $_ -match [regex]::Escape($Dir) } | ForEach-Object { "$root : $($_.Trim())" }
    }
    $global:LASTEXITCODE = 0
}

function Assert-NoClassesTreeUnder([string]$Dir) {
    $left = @(Get-ClassesTreeUnder $Dir)
    if ($left.Count) {
        $left | Out-Host
        throw "$($left.Count) values in the Classes and Magnet trees still point into $Dir"
    }
    Write-Output "Nothing in HKCU or HKLM Classes, or HKCU Magnet, points into $Dir."
}

$script:LibId = '{E3481FE3-E062-4E1C-A23A-62A6D13CBFB8}'
$script:AppClsId = '{E9B2EF9B-4A0C-451E-801F-257861B87FAD}'
$script:ForeignExe = 'C:\Program Files\Shareaza\Shareaza.exe'
$script:ArpHkcu = 'HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Shareaza_is1'

function Get-ForeignEntries([string]$Classes, [string]$Arch) {
    # The values another Shareaza of architecture $Arch (x64 or x86) writes under $Classes.
    # Command values are full paths, as the client writes them.
    $exe = $script:ForeignExe
    $cmd = "`"$exe`" `"%L`""
    $clsid = if ($Arch -eq 'x64') { "$Classes\CLSID" } else { "$Classes\WOW6432Node\CLSID" }
    $tl = "$Classes\TypeLib\$($script:LibId)\1.0\0\" + $(if ($Arch -eq 'x64') { 'win64' } else { 'win32' })
    [pscustomobject]@{ Path = "$clsid\$($script:AppClsId)\LocalServer32"; Value = "`"$exe`"" }
    [pscustomobject]@{ Path = $tl; Value = $exe }
    if ($Arch -eq 'x64') {
        # Handler keys are shared by both architectures.
        [pscustomobject]@{ Path = "$Classes\shareaza\shell\open\command"; Value = $cmd }
        [pscustomobject]@{ Path = "$Classes\magnet\shell\open\command"; Value = $cmd }
        [pscustomobject]@{ Path = "$Classes\magnet\shell\open\ddeexec\Application"; Value = 'Shareaza' }
    }
}

function Set-PlantedValues($Entries) {
    # Overwrites (or creates) each value. Returns what was there, for Restore-PlantedValues.
    foreach ($e in $Entries) {
        $existed = Test-Path -LiteralPath $e.Path
        $old = if ($existed) { (Get-Item -LiteralPath $e.Path).GetValue('') } else { $null }
        [pscustomobject]@{ Path = $e.Path; Existed = $existed; Old = $old }
        if (-not $existed) { New-Item -Path $e.Path -Force | Out-Null }
        Set-Item -LiteralPath $e.Path -Value $e.Value
    }
}

function Restore-PlantedValues($Saved) {
    foreach ($e in $Saved) {
        if ($e.Existed) { Set-Item -LiteralPath $e.Path -Value $e.Old }
        else { Remove-Item -LiteralPath $e.Path -Recurse -Force -ErrorAction SilentlyContinue }
    }
}

function Restore-ShareazaRegistration([string]$App) {
    # What the client does at start: machine registration (elevated) and the per-user emulation.
    $exe = Join-Path $App 'Shareaza.exe'
    Start-Process -FilePath $exe -ArgumentList '/RegServer' -Wait
    Start-Process -FilePath $exe -ArgumentList '/RegServerPerUser' -Wait
}

function Get-ForeignCases {
    $hkcu = 'HKCU:\Software\Classes'
    $hklm = 'HKLM:\SOFTWARE\Classes'
    [pscustomobject]@{ Name = 'a: another Shareaza in HKCU only'; Entries = @(Get-ForeignEntries $hkcu 'x64'); Arp = $false }
    [pscustomobject]@{ Name = 'b: another Shareaza in HKLM only'; Entries = @(Get-ForeignEntries $hklm 'x64'); Arp = $false }
    [pscustomobject]@{ Name = 'c1: another architecture, HKLM WOW6432Node CLSID and typelib win32'; Entries = @(Get-ForeignEntries $hklm 'x86'); Arp = $false }
    [pscustomobject]@{ Name = 'c2: another architecture, HKCU WOW6432Node CLSID and typelib win32'; Entries = @(Get-ForeignEntries $hkcu 'x86'); Arp = $false }
    [pscustomobject]@{ Name = 'd: a Shareaza_is1 uninstall key, every value ours'; Entries = @(); Arp = $true }
}

function Invoke-ForeignCase($Case, [string]$App, [scriptblock]$Uninstaller) {
    # Plants $Case, runs the manifest's uninstaller script against $App, asserts it
    # unregistered nothing, the planted values are intact and this copy's are still there.
    Write-Output "=== $($Case.Name)"
    $saved = @(Set-PlantedValues $Case.Entries)
    $arpPlanted = $false
    try {
        if ($Case.Arp) { New-Item -Path $script:ArpHkcu -Force | Out-Null; $arpPlanted = $true }
        $before = @(Get-ClassesTreeUnder $App | Sort-Object)
        Write-Output "This copy's registry values before: $($before.Count)"
        if (-not $before.Count) { throw 'this copy has no registrations left to protect' }
        $dir = $App
        $log = (& $Uninstaller *>&1 | Out-String)
        $log | Out-Host
        if ($log -notmatch 'Another Shareaza, or a Shareaza registration') { throw "$($Case.Name): the uninstaller did not report another Shareaza" }
        if ($log -match 'Removing the|/UnregServer|regsvr32') { throw "$($Case.Name): the uninstaller unregistered something" }
        $listed = @($log -split "`r?`n" | ForEach-Object { $_.Trim() })
        foreach ($e in $Case.Entries) {
            # Each planted value that names a file must be in the foreign list, as "<key> = <file>".
            # Typelib keys print as a PSPath, so compare the key tail below Classes.
            if ($e.Value -match '^"?([A-Za-z]:\\[^"]+)"?(\s|$)') {
                $line = ($e.Path -replace '^HK(CU|LM):\\(Software|SOFTWARE)\\Classes', '') + ' = ' + $Matches[1]
                if (-not @($listed | Where-Object { $_.EndsWith($line, [StringComparison]::OrdinalIgnoreCase) }).Count) { throw "$($Case.Name): the foreign list lacks '$line'" }
                Write-Output "listed: $line"
            }
            $now = if (Test-Path -LiteralPath $e.Path) { (Get-Item -LiteralPath $e.Path).GetValue('') } else { $null }
            if ($now -ne $e.Value) { throw "$($e.Path) was changed or removed: '$now', expected '$($e.Value)'" }
        }
        if ($Case.Arp -and -not (Test-Path -LiteralPath $script:ArpHkcu)) { throw 'the planted Shareaza_is1 key is gone' }
        $after = @(Get-ClassesTreeUnder $App | Sort-Object)
        if (($before -join "`n") -ne ($after -join "`n")) { throw "$($Case.Name): this copy's values changed: $($before.Count) before, $($after.Count) after" }
        Write-Output "OK: nothing unregistered, planted values intact, this copy's $($after.Count) values still present."
    } finally {
        if ($arpPlanted) { Remove-Item -LiteralPath $script:ArpHkcu -Recurse -Force -ErrorAction SilentlyContinue }
        Restore-PlantedValues $saved
        Restore-ShareazaRegistration $App
    }
}

function Get-ProcessesUsing([string]$Dir) {
    # Processes that run from, or have loaded a module from, $Dir.
    foreach ($p in Get-Process -ErrorAction SilentlyContinue) {
        $hit = @($p.Modules 2>$null | Where-Object { $_.FileName -like "$Dir*" } | ForEach-Object { $_.ModuleName })
        if ($p.Path -like "$Dir*" -or $hit.Count) { "$($p.Id) $($p.ProcessName) $($p.Path) $($hit -join ',')" }
    }
}
