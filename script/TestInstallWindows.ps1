<#
Installs the Windows installer the way a player gets it, checks the game runs and can install a
DMOD, uninstalls it and checks what is left. Called by TestInstallWindows.bat.

  1. signature
  2. silent install into the default folder: files, registry, shortcuts, nobody's saves in it
  3. start it through its Start menu shortcut with -autotest -keepdmod (the whole smoke test, which
     downloads two DMODs; the second one stays installed)
  4. start it again with -playdmod: the DMOD is still there, plays, and saves
  5. uninstall, keeping saves and DMODs: the program is gone, the player's files are untouched
  6. install again: the game continues from that save
  7. uninstall with /DELETEUSERDATA: nothing is left at all

Refuses to start when Dink Smallwood HD is already installed for this user: the installer has one
fixed identity, so the test would replace and then delete a real install with its saves. After a run
that was killed, -RemoveLeftovers cleans up (only what a run of this script put there).

script\testruns\install-windows\install_results.txt has the results, and the SHA-256 of the
installer, which UploadRelease.ps1 looks for. Works in Windows PowerShell 5.1.
#>
[CmdletBinding()]
param(
    [string]$Installer = '',
    [switch]$AllowUnsigned,     # for "BuildAndPackageWindows.bat nosign" builds; such a run never counts for an upload
    [switch]$RemoveLeftovers
)

#started from PowerShell 7 (through a .bat) this gets that version's module path, and Get-FileHash isn't found
$env:PSModulePath = "$PSHOME\Modules;$env:PSModulePath"

$ErrorActionPreference = 'Stop'

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
if (-not $Installer) { $Installer = Join-Path $scriptDir 'DinkSmallwoodHDInstaller.exe' }
$outDir = Join-Path $scriptDir 'testruns\install-windows'
$results = Join-Path $outDir 'install_results.txt'
$runMarker = Join-Path $outDir 'in_progress.txt'
$safeRemove = Join-Path $scriptDir '..\..\shared\win\utils\SafeRemove.ps1'

if ([string]::IsNullOrWhiteSpace($env:LOCALAPPDATA)) { throw 'LOCALAPPDATA is not set.' }
$title = 'Dink Smallwood HD'
$installDir = Join-Path $env:LOCALAPPDATA 'DinkSmallwoodHD'
$startMenu = Join-Path ([Environment]::GetFolderPath('Programs')) $title
$desktopLink = Join-Path ([Environment]::GetFolderPath('Desktop')) "$title.lnk"
$pathKey = 'HKCU:\Software\RTSOFT\DINK'
$uninstallKey = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\$title"

$script:failed = 0
$script:passed = 0
$script:skipped = 0
function Write-Result([string]$line) {
    Write-Host $line
    Add-Content -LiteralPath $results -Value $line -Encoding ASCII
}
function Check([string]$name, [bool]$ok, [string]$detail = '') {
    if ($ok) { $script:passed++ } else { $script:failed++ }
    $line = "RESULT: $name " + $(if ($ok) { 'PASS' } else { 'FAIL' })
    if ($detail) { $line += " ($detail)" }
    Write-Result $line
}
function Get-Installed {
    $found = @()
    # an empty folder is no install: uninstallers before 2.09 always left one behind
    if ((Test-Path -LiteralPath $installDir) -and @(Get-ChildItem -LiteralPath $installDir -Force).Count) { $found += $installDir }
    if (Test-Path -LiteralPath $startMenu) { $found += $startMenu }
    if (Test-Path -LiteralPath $desktopLink) { $found += $desktopLink }
    if (Test-Path -LiteralPath $uninstallKey) { $found += $uninstallKey }
    if ((Test-Path -LiteralPath $pathKey) -and (Get-Item -LiteralPath $pathKey).GetValue('path')) { $found += $pathKey }
    return $found
}
function Get-RelativeFiles([string]$dir) {
    if (-not (Test-Path -LiteralPath $dir)) { return }
    Get-ChildItem -LiteralPath $dir -Recurse -Force -File | ForEach-Object { $_.FullName.Substring($dir.Length + 1) }
}
function Invoke-Installer {
    $process = Start-Process -FilePath $Installer -ArgumentList '/S' -PassThru
    if (-not $process.WaitForExit(180000)) { $process.Kill(); throw 'The installer did not finish in 3 minutes.' }
    return $process.ExitCode
}
# Runs the command Windows' own "Installed apps" page would, plus /S. The uninstaller restarts itself
# from the temp folder, so its process ending means nothing: wait until its own file is gone.
function Invoke-Uninstaller([string]$extra) {
    $command = (Get-Item -LiteralPath $uninstallKey).GetValue('UninstallString')
    if ($command -notmatch '^"([^"]+)"$') { throw "Unexpected UninstallString: $command" }
    $exe = $Matches[1]
    if ($exe -ne (Join-Path $installDir 'Uninstall.exe')) { throw "The UninstallString points somewhere else: $exe" }
    Start-Process -FilePath $exe -ArgumentList "/S $extra".Trim() -WorkingDirectory $installDir | Out-Null
    $deadline = (Get-Date).AddSeconds(90)
    while ((Get-Date) -lt $deadline) {
        $busy = @(Get-CimInstance Win32_Process -Filter "CommandLine LIKE '%_?=%DinkSmallwoodHD%'")
        if (-not (Test-Path -LiteralPath $exe) -and -not $busy) { return }
        Start-Sleep -Milliseconds 500
    }
    throw 'The uninstaller did not finish in 90 seconds (is it waiting for an answer?).'
}
# Functions here return plain items, callers put @() around the call: PowerShell unwraps arrays anyway.
# Starts the game the way the Start menu shortcut does. Returns the lines of its results file.
function Invoke-Game([string]$arguments, [string]$saveAs) {
    $shell = New-Object -ComObject WScript.Shell
    $link = $shell.CreateShortcut((Join-Path $startMenu "$title.lnk"))
    $gameResults = Join-Path $installDir 'autotest\autotest_results.txt'
    if (Test-Path -LiteralPath $gameResults) { Remove-Item -LiteralPath $gameResults }

    # a clean PATH: a DLL the installer forgot must not be found in some developer folder
    $oldPath = $env:PATH
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    try { $process = Start-Process -FilePath $link.TargetPath -WorkingDirectory $link.WorkingDirectory -ArgumentList $arguments -PassThru }
    finally { $env:PATH = $oldPath }

    $foreign = @()
    if (-not $process.WaitForExit(8000)) {
        $own = 'fmod.dll', 'zlibwapi.dll', 'libcurl-x64.dll'
        $modules = @(Get-Process -Id $process.Id -ErrorAction SilentlyContinue | ForEach-Object { $_.Modules })
        $foreign = @($modules | Where-Object { $own -contains $_.ModuleName -and -not $_.FileName.StartsWith($installDir, [StringComparison]::OrdinalIgnoreCase) } | ForEach-Object { $_.FileName })
        $script:ownDllCount = @($modules | Where-Object { $own -contains $_.ModuleName }).Count
    }
    if (-not $process.WaitForExit(720000)) { $process.Kill(); throw "The game did not finish in 12 minutes ($arguments)." }

    $script:foreignDlls = $foreign
    if (-not (Test-Path -LiteralPath $gameResults)) { return }
    $keep = Join-Path $outDir $saveAs
    if (-not (Test-Path -LiteralPath $keep)) { New-Item -ItemType Directory -Path $keep | Out-Null }
    Copy-Item -Path (Join-Path $installDir 'autotest\*') -Destination $keep -Force -Recurse
    Copy-Item -LiteralPath (Join-Path $installDir 'log.txt') -Destination $keep -Force -ErrorAction SilentlyContinue
    Get-Content -LiteralPath $gameResults

    # the test's own results and screenshots aren't something a player has, no uninstaller knows them
    $global:LASTEXITCODE = 0
    & $safeRemove -Root $installDir -RelativePath 'autotest' -Recurse
    if ($LASTEXITCODE) { throw "Couldn't remove $installDir\autotest" }
}
function Get-Line([string[]]$lines, [string]$prefix) {
    $line = $lines | Where-Object { $_.StartsWith($prefix) } | Select-Object -First 1
    if ($line) { return $line.Substring($prefix.Length).Trim() }
    return ''
}
function Test-GameRun([string]$name, [string[]]$lines) {
    $summary = Get-Line $lines 'SUMMARY:'
    $lines | Where-Object { $_ -match '^RESULT: .* FAIL' } | ForEach-Object { Write-Result "  game: $_" }
    Check $name ($summary.StartsWith('PASS')) $(if ($summary) { $summary } else { 'the game wrote no results' })
}

if (-not (Test-Path -LiteralPath $outDir)) { New-Item -ItemType Directory -Path $outDir | Out-Null }

# ---- leftovers and real installs ----
$existing = @(Get-Installed)
if ($existing) {
    if ($RemoveLeftovers -and (Test-Path -LiteralPath $runMarker) -and (Test-Path -LiteralPath $uninstallKey)) {
        Write-Host 'Removing what an interrupted run of this test left installed...'
        Invoke-Uninstaller '/DELETEUSERDATA'
        $existing = @(Get-Installed)
    }
    if ($existing) {
        Write-Host 'ERROR: Dink Smallwood HD is already installed for this user, the test would replace and delete it:'
        $existing | ForEach-Object { Write-Host "  $_" }
        if (Test-Path -LiteralPath $runMarker) { Write-Host 'An earlier run of this test did not finish. If that is what this is, add the parameter cleanup.' }
        else { Write-Host 'Uninstall it first, or run the test on another PC or Windows account.' }
        exit 1
    }
}
if (Get-Process -Name dink -ErrorAction SilentlyContinue) { Write-Host 'ERROR: dink.exe is running, close it first.'; exit 1 }
if (-not (Test-Path -LiteralPath $Installer -PathType Leaf)) { Write-Host "ERROR: $Installer not found. Run BuildAndPackageWindows.bat first."; exit 1 }
$Installer = (Resolve-Path -LiteralPath $Installer).Path

if (Test-Path -LiteralPath $results) { Remove-Item -LiteralPath $results }
Set-Content -LiteralPath $runMarker -Value "$(Get-Date -Format s) $installDir" -Encoding ASCII
$start = Get-Date
Write-Result "INSTALL_TEST: windows $(Get-Date -Format s)"
Write-Result "PACKAGE: $Installer"
Write-Result "PACKAGE_SHA256: $((Get-FileHash -LiteralPath $Installer -Algorithm SHA256).Hash.ToLowerInvariant())"

try {
    # ---- 1 signature ----
    function Test-Signature([string]$name, [string]$file) {
        $signature = Get-AuthenticodeSignature -LiteralPath $file
        $good = $signature.Status -eq 'Valid' -and $signature.TimeStamperCertificate
        if (-not $good -and $AllowUnsigned) { $script:skipped++; Write-Result "RESULT: $name SKIP (unsigned test build, status $($signature.Status))"; return }
        Check $name ([bool]$good) "$($signature.Status), $($signature.SignerCertificate.Subject)"
    }
    Test-Signature 'INSTALLER_SIGNED' $Installer

    # ---- 2 install ----
    $code = Invoke-Installer
    Check 'INSTALL' ($code -eq 0 -and (Test-Path -LiteralPath (Join-Path $installDir 'dink.exe'))) "exit code $code, $installDir"
    if (-not (Test-Path -LiteralPath (Join-Path $installDir 'dink.exe'))) { throw 'Nothing was installed.' }
    Test-Signature 'GAME_SIGNED' (Join-Path $installDir 'dink.exe')

    $installed = @(Get-RelativeFiles $installDir)
    $wanted = 'Uninstall.exe', 'readme.txt', 'version_history.txt', 'fmod.dll', 'zlibwapi.dll', 'libcurl-x64.dll', 'LICENSE.libcurl.txt',
        'curl-ca-bundle.crt', 'dmods\info.txt', 'dink\dink.dat', 'dink\map.dat', 'dink\hard.dat', 'dink\dink.ini', 'dink\dmod.diz'
    $missing = @($wanted | Where-Object { $installed -notcontains $_ })
    Check 'INSTALLED_FILES' ($missing.Count -eq 0) $(if ($missing) { "missing: $($missing -join ', ')" } else { "$($installed.Count) files" })

    $saves = @($installed | Where-Object { $_ -match '(^|\\)(save\d*|autosave.*|quicksave|continue_state|state)\.dat' -or $_ -match '(^|\\)(log\.txt|\.DS_Store)$' })
    Check 'NO_STRAY_SAVES' ($saves.Count -eq 0) ($saves -join ', ')

    $regPath = if (Test-Path -LiteralPath $pathKey) { (Get-Item -LiteralPath $pathKey).GetValue('path') } else { '' }
    $uninstallName = if (Test-Path -LiteralPath $uninstallKey) { (Get-Item -LiteralPath $uninstallKey).GetValue('DisplayName') } else { '' }
    Check 'REGISTRY' ($regPath -eq $installDir -and $uninstallName) "path=$regPath, listed as '$uninstallName'"

    $shell = New-Object -ComObject WScript.Shell
    $badLinks = @()
    foreach ($linkFile in (Join-Path $startMenu "$title.lnk"), $desktopLink) {
        if (-not (Test-Path -LiteralPath $linkFile)) { $badLinks += "$linkFile is missing"; continue }
        $link = $shell.CreateShortcut($linkFile)
        if ($link.TargetPath -ne (Join-Path $installDir 'dink.exe') -or $link.WorkingDirectory -ne $installDir) { $badLinks += "$linkFile -> $($link.TargetPath) in $($link.WorkingDirectory)" }
    }
    Check 'SHORTCUTS' ($badLinks.Count -eq 0) ($badLinks -join ', ')

    # ---- 3 the smoke test from the installed copy ----
    Write-Host 'Running the installed game (about 1-2 minutes, the window stays in the background)...'
    $lines = @(Invoke-Game '-autotest -nofocus -keepdmod' 'run1')
    Test-GameRun 'GAME_RUNS' $lines
    Check 'OWN_DLLS' ($script:foreignDlls.Count -eq 0 -and $script:ownDllCount -gt 0) $(if ($script:foreignDlls) { $script:foreignDlls -join ', ' } else { "$($script:ownDllCount) loaded from the install folder" })

    $source = Get-Content -LiteralPath (Join-Path $scriptDir '..\source\App.cpp') -Raw
    $wantVersion = if ($source -match 'm_versionString = "([^"]+)"') { $Matches[1] } else { '?' }
    $version = Get-Line $lines 'APP_VERSION:'
    Check 'VERSION' ($version -eq $wantVersion) "installed $version, source $wantVersion"

    $dmod = Get-Line $lines 'KEPT_DMOD:'
    $dmodOk = $dmod -match '^[A-Za-z0-9_-]+$' -and (Test-Path -LiteralPath (Join-Path $installDir "dmods\$dmod\dmod.diz"))
    Check 'DMOD_INSTALLED' $dmodOk "dmods\$dmod"
    if (-not $dmodOk) { throw 'No DMOD to go on with.' }

    # ---- 4 a restart: the DMOD is still there, plays and saves ----
    $lines = @(Invoke-Game "-autotest -nofocus -playdmod $dmod" 'run2')
    Test-GameRun 'DMOD_PLAYS' $lines
    $saveFile = Join-Path $installDir "dmods\$dmod\save1.dat"
    Check 'DMOD_SAVED' (Test-Path -LiteralPath $saveFile) "dmods\$dmod\save1.dat"

    # ---- 5 uninstall, keep the player's files ----
    # a save game of the main game too, so its folder isn't empty
    Copy-Item -LiteralPath $saveFile -Destination (Join-Path $installDir 'dink\save1.dat')
    $userFiles = @(Get-RelativeFiles $installDir | Where-Object { $_ -like "dmods\$dmod\*" -or $_ -eq 'dink\save1.dat' -or $_ -eq 'save.dat' })
    $before = @{}
    foreach ($file in $userFiles) { $before[$file] = (Get-FileHash -LiteralPath (Join-Path $installDir $file)).Hash }

    Invoke-Uninstaller ''
    $left = @(Get-RelativeFiles $installDir)
    $extra = @($left | Where-Object { $userFiles -notcontains $_ })
    Check 'UNINSTALL_REMOVES_PROGRAM' ($extra.Count -eq 0) $(if ($extra) { "still there: $($extra -join ', ')" } else { '' })
    $lost = @($userFiles | Where-Object { $left -notcontains $_ -or (Get-FileHash -LiteralPath (Join-Path $installDir $_)).Hash -ne $before[$_] })
    Check 'UNINSTALL_KEEPS_SAVES' ($userFiles.Count -gt 3 -and $lost.Count -eq 0) $(if ($lost) { "lost or changed: $($lost -join ', ')" } else { "$($userFiles.Count) files" })
    $traces = @(Get-Installed | Where-Object { $_ -ne $installDir })
    Check 'UNINSTALL_REMOVES_ENTRIES' ($traces.Count -eq 0) ($traces -join ', ')

    # ---- 6 install again, the save is still good ----
    $code = Invoke-Installer
    Check 'REINSTALL' ($code -eq 0) "exit code $code"
    $lines = @(Invoke-Game "-autotest -nofocus -playdmod $dmod" 'run3')
    Test-GameRun 'REINSTALLED_GAME_RUNS' $lines
    Check 'SAVE_SURVIVED' ([bool]($lines -match 'DMOD_SAVE PASS \(continued from the earlier save\)')) (Get-Line $lines 'RESULT: DMOD_SAVE')

    # ---- 7 uninstall everything ----
    Invoke-Uninstaller '/DELETEUSERDATA'
    $traces = @(Get-Installed)
    $detail = $traces -join ', '
    if (Test-Path -LiteralPath $installDir) { $detail += ", files: $((Get-RelativeFiles $installDir | Select-Object -First 10) -join ', ')" }
    Check 'UNINSTALL_ALL' ($traces.Count -eq 0 -and -not (Test-Path -LiteralPath $installDir)) $detail
}
catch {
    Check 'TEST_COMPLETED' $false $_.Exception.Message
    if ((Get-Installed) -and (Test-Path -LiteralPath $uninstallKey)) {
        Write-Host 'Removing the test install...'
        try { Invoke-Uninstaller '/DELETEUSERDATA' } catch { Write-Host "  $($_.Exception.Message)" }
    }
}

$remaining = @(Get-Installed)
if ($remaining) { Write-Result "LEFTOVERS: $($remaining -join ', ')" }
elseif (Test-Path -LiteralPath $runMarker) { Remove-Item -LiteralPath $runMarker }

$total = $script:passed + $script:failed
$verdict = if ($script:failed -eq 0) { 'PASS' } else { 'FAIL' }
Write-Result "SECONDS: $([int]((Get-Date) - $start).TotalSeconds)"
Write-Result "SUMMARY: $verdict ($($script:passed)/$total, $($script:skipped) skipped)"
exit $(if ($script:failed -eq 0) { 0 } else { 1 })
