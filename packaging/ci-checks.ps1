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

function Assert-ShareazaInstalled([string]$Version, [string]$Publisher) {
    $arp = @(Get-ShareazaArp)
    if ($arp.Count -ne 1) { throw "expected one Shareaza_is1 uninstall key, found $($arp.Count)" }
    $arp[0] | Format-List DisplayName, DisplayVersion, Publisher, InstallLocation, UninstallString | Out-String | Write-Output
    if ($arp[0].DisplayName -ne "Shareaza $Version") { throw "DisplayName is '$($arp[0].DisplayName)', expected 'Shareaza $Version'" }
    if ($arp[0].Publisher -ne $Publisher) { throw "Publisher is '$($arp[0].Publisher)', expected '$Publisher'" }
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

function Assert-NoClassesTreeUnder([string]$Dir) {
    # The whole HKCU and HKLM Classes trees (class, type library, protocol and file-type
    # handlers, anything), not just the COM branches: no value may name a file under $Dir.
    $left = foreach ($root in 'HKCU\Software\Classes', 'HKLM\SOFTWARE\Classes') {
        $out = & reg.exe query $root /s /f $Dir /d 2>$null
        $out | Where-Object { $_ -match [regex]::Escape($Dir) } | ForEach-Object { "$root : $($_.Trim())" }
    }
    $global:LASTEXITCODE = 0
    $left = @($left)
    if ($left.Count) {
        $left | Out-Host
        throw "$($left.Count) values in the Classes trees still point into $Dir"
    }
    Write-Output "Nothing in HKCU or HKLM Classes points into $Dir."
}

$script:LibId = '{E3481FE3-E062-4E1C-A23A-62A6D13CBFB8}'
$script:AppClsId = '{E9B2EF9B-4A0C-451E-801F-257861B87FAD}'
$script:ForeignExe = 'C:\Program Files\Shareaza\Shareaza.exe'

function Get-ForeignPlan {
    # The keys (default value) another Shareaza registers, in both scopes.
    foreach ($classes in 'HKCU:\Software\Classes', 'HKLM:\SOFTWARE\Classes') {
        [pscustomobject]@{ Path = "$classes\TypeLib\$($script:LibId)\1.0\0\win64"; Value = $script:ForeignExe }
        [pscustomobject]@{ Path = "$classes\CLSID\$($script:AppClsId)\LocalServer32"; Value = "`"$($script:ForeignExe)`"" }
        [pscustomobject]@{ Path = "$classes\magnet\shell\open\ddeexec\Application"; Value = 'Shareaza' }
    }
}

function Set-ForeignShareaza {
    # Overwrites this copy's registration with another copy's, as if that copy had
    # registered last. Returns what was there, for Restore-ShareazaRegistration.
    foreach ($e in Get-ForeignPlan) {
        if (-not (Test-Path -LiteralPath $e.Path)) { throw "$($e.Path) is missing: this copy has not registered it" }
        $old = (Get-Item -LiteralPath $e.Path).GetValue('')
        [pscustomobject]@{ Path = $e.Path; Old = $old }
        Set-Item -LiteralPath $e.Path -Value $e.Value
    }
}

function Restore-ShareazaRegistration($Saved) {
    foreach ($e in $Saved) { Set-Item -LiteralPath $e.Path -Value $e.Old }
}

function Assert-ForeignShareazaIntact {
    foreach ($e in Get-ForeignPlan) {
        $now = if (Test-Path -LiteralPath $e.Path) { (Get-Item -LiteralPath $e.Path).GetValue('') } else { $null }
        if ($now -ne $e.Value) { throw "$($e.Path) was changed or removed: '$now', expected '$($e.Value)'" }
    }
    Write-Output 'The other Shareaza registrations (HKCU and HKLM) are intact.'
}

function Get-ProcessesUsing([string]$Dir) {
    # Processes that run from, or have loaded a module from, $Dir.
    foreach ($p in Get-Process -ErrorAction SilentlyContinue) {
        $hit = @($p.Modules 2>$null | Where-Object { $_.FileName -like "$Dir*" } | ForEach-Object { $_.ModuleName })
        if ($p.Path -like "$Dir*" -or $hit.Count) { "$($p.Id) $($p.ProcessName) $($p.Path) $($hit -join ',')" }
    }
}
