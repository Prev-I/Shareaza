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
}

function Assert-NoComRegistrationsUnder([string]$Dir) {
    $left = @(Get-ComRegistrationsUnder $Dir)
    if ($left.Count) {
        $left | Out-Host
        throw "$($left.Count) COM entries still point into $Dir"
    }
    Write-Output "No COM class or type library entry points into $Dir."
}

function Get-ProcessesUsing([string]$Dir) {
    # Processes that run from, or have loaded a module from, $Dir.
    foreach ($p in Get-Process -ErrorAction SilentlyContinue) {
        $hit = @($p.Modules 2>$null | Where-Object { $_.FileName -like "$Dir*" } | ForEach-Object { $_.ModuleName })
        if ($p.Path -like "$Dir*" -or $hit.Count) { "$($p.Id) $($p.ProcessName) $($p.Path) $($hit -join ',')" }
    }
}
