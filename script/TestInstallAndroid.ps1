<#
Installs the Android release APK on a device or emulator, checks the game runs and can install a
DMOD, updates it, uninstalls it and checks what is left. Called by TestInstallAndroid.bat.

  1. the APK: signature, 16 KB page alignment (Google Play wants it from February 1, 2027)
  2. install
  3. start it with -autotest -keepdmod (the whole smoke test, one downloaded DMOD stays installed)
  4. start it again with -playdmod: the DMOD is still there, plays, and saves
  5. install it once more on top, like a Play update: the game continues from that save
  6. uninstall: the app and its files are gone

An APK can't be installed under another name, so on a real device that already has Dink HD the test
refuses to start: it would replace it and then delete it with its saves. On an emulator it goes ahead.
The APK is the release configuration (gradlew assembleRelease), the same code, content and settings
as the .aab BuildFinalBundles.bat makes for Google Play, which itself can't be installed directly.

script\testruns\install-android\install_results.txt has the results. Works in Windows PowerShell 5.1.
#>
[CmdletBinding()]
param(
    [string]$Serial = '',
    [string]$Apk = '',
    [int]$TimeoutSec = 600
)

#started from PowerShell 7 (through a .bat) this gets that version's module path, and Get-FileHash isn't found
$env:PSModulePath = "$PSHOME\Modules;$env:PSModulePath"

$ErrorActionPreference = 'Stop'

$package = 'com.rtsoft.rtdink'
$activity = 'com.rtsoft.RTAndroidApp.Main' # every Proton app shares this entry class
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
if (-not $Apk) { $Apk = Join-Path $scriptDir '..\AndroidGradle\app\build\outputs\apk\release\app-release.apk' }
$outDir = Join-Path $scriptDir 'testruns\install-android'
$results = Join-Path $outDir 'install_results.txt'
$remoteFiles = "/sdcard/Android/data/$package/files"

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

$sdk = @($env:ANDROID_HOME, $env:ANDROID_SDK_ROOT) | Where-Object { $_ -and (Test-Path -LiteralPath (Join-Path $_ 'platform-tools\adb.exe')) } | Select-Object -First 1
if (-not $sdk) { Write-Host 'ERROR: Android SDK not found, set ANDROID_HOME.'; exit 1 }
$adb = Join-Path $sdk 'platform-tools\adb.exe'
$buildTools = Get-ChildItem -LiteralPath (Join-Path $sdk 'build-tools') -Directory | Sort-Object { [version]($_.Name -replace '[^0-9.]', '') } | Select-Object -Last 1

# adb's output as text, its exit code in $script:adbExit. stderr is part of the text: Windows
# PowerShell would otherwise turn a harmless line there into an error
function Invoke-Adb([string[]]$arguments) {
    $old = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try { $text = & $adb -s $Serial @arguments 2>&1 | ForEach-Object { "$_" } }
    finally { $ErrorActionPreference = $old }
    $script:adbExit = $LASTEXITCODE
    return ($text -join "`n").Trim()
}
function Test-Installed { return (Invoke-Adb 'shell', 'pm', 'list', 'packages', $package) -match "package:$([regex]::Escape($package))(\s|$)" }
function Remove-App { Invoke-Adb 'uninstall', $package | Out-Null }

# Starts the game and waits for its results. Returns the lines of the results file, nothing if none
function Invoke-Game([string]$parms, [string]$saveAs) {
    $keep = Join-Path $outDir $saveAs
    if (-not (Test-Path -LiteralPath $keep)) { New-Item -ItemType Directory -Path $keep | Out-Null }
    Invoke-Adb 'shell', 'am', 'force-stop', $package | Out-Null
    Invoke-Adb 'shell', 'rm', '-f', "$remoteFiles/autotest/autotest_results.txt" | Out-Null
    Invoke-Adb 'shell', 'input', 'keyevent', 'KEYCODE_WAKEUP' | Out-Null   # the game pauses while the screen is off
    Invoke-Adb 'shell', 'am', 'start', '-n', "$package/$activity", '--es', 'parms', "'$parms'" | Out-Null

    $deadline = (Get-Date).AddSeconds($TimeoutSec)
    $text = ''
    $gone = 0
    while ((Get-Date) -lt $deadline) {
        Start-Sleep -Seconds 3
        $text = Invoke-Adb 'shell', 'cat', "$remoteFiles/autotest/autotest_results.txt"
        if ($text -match '(?m)^SUMMARY:') { break }
        # the game quits by itself after the summary; gone twice without one means it crashed
        if (Invoke-Adb 'shell', 'pidof', $package) { $gone = 0 } else { $gone++ }
        if ($gone -ge 2) { break }
    }
    Start-Sleep -Seconds 2
    Invoke-Adb 'shell', 'am', 'force-stop', $package | Out-Null
    foreach ($file in 'autotest/autotest_mainmenu.png', 'autotest/autotest_newgame.png', 'autotest/autotest_dmod.png', 'log.txt') {
        Invoke-Adb 'pull', "$remoteFiles/$file", (Join-Path $keep (Split-Path -Leaf $file)) | Out-Null
    }
    if ($text -notmatch '(?m)^SUMMARY:') {
        Set-Content -LiteralPath (Join-Path $keep 'logcat.txt') -Value (Invoke-Adb 'logcat', '-d', '-t', '400') -Encoding UTF8
    }
    if ($text -notmatch '(?m)^AUTOTEST_VERSION') { return }
    Set-Content -LiteralPath (Join-Path $keep 'autotest_results.txt') -Value $text -Encoding ASCII
    $text -split "\r?\n"
}
function Get-Line([string[]]$lines, [string]$prefix) {
    $line = $lines | Where-Object { $_.StartsWith($prefix) } | Select-Object -First 1
    if ($line) { return $line.Substring($prefix.Length).Trim() }
    return ''
}
function Test-GameRun([string]$name, [string[]]$lines) {
    $summary = Get-Line $lines 'SUMMARY:'
    $lines | Where-Object { $_ -match '^RESULT: .* FAIL' } | ForEach-Object { Write-Result "  game: $_" }
    Check $name ($summary.StartsWith('PASS')) $(if ($summary) { $summary } else { 'the game wrote no finished results' })
}

if (-not (Test-Path -LiteralPath $outDir)) { New-Item -ItemType Directory -Path $outDir | Out-Null }
if (-not (Test-Path -LiteralPath $Apk -PathType Leaf)) { Write-Host "ERROR: $Apk not found. Build it with gradlew assembleRelease."; exit 1 }
$Apk = (Resolve-Path -LiteralPath $Apk).Path

if (-not $Serial) {
    $devices = @(& $adb devices | Where-Object { $_ -match '^(\S+)\tdevice$' } | ForEach-Object { ($_ -split "`t")[0] })
    if ($devices.Count -ne 1) { Write-Host "ERROR: $($devices.Count) devices attached ($($devices -join ', ')), pass -Serial."; exit 1 }
    $Serial = $devices[0]
}
$model = Invoke-Adb 'shell', 'getprop', 'ro.product.model'
if ($script:adbExit -ne 0) { Write-Host "ERROR: no answer from ${Serial}: $model"; exit 1 }
$emulator = (Invoke-Adb 'shell', 'getprop', 'ro.kernel.qemu') -eq '1' -or (Invoke-Adb 'shell', 'getprop', 'ro.boot.qemu') -eq '1'

if (Test-Installed) {
    if (-not $emulator) {
        Write-Host "ERROR: Dink HD is already installed on $model ($Serial), the test would replace it and delete it with its saves."
        Write-Host 'Uninstall it there first if its saves may go, or use another device or an emulator.'
        exit 1
    }
    Write-Host 'Removing the Dink HD that is on the emulator...'
    Remove-App
}

if (Test-Path -LiteralPath $results) { Remove-Item -LiteralPath $results }
$start = Get-Date
Write-Result "INSTALL_TEST: android $(Get-Date -Format s) $model, Android $(Invoke-Adb 'shell', 'getprop', 'ro.build.version.release'), $(Invoke-Adb 'shell', 'getprop', 'ro.product.cpu.abi')$(if ($emulator) { ', emulator' })"
Write-Result "PACKAGE: $Apk"
Write-Result "PACKAGE_SHA256: $((Get-FileHash -LiteralPath $Apk -Algorithm SHA256).Hash.ToLowerInvariant())"

try {
    # ---- 1 the APK ----
    $old = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    $java = if ($env:JAVA_HOME) { Join-Path $env:JAVA_HOME 'bin\java.exe' } else { 'java' }
    $signer = @(& $java -jar (Join-Path $buildTools.FullName 'lib\apksigner.jar') verify --print-certs $Apk 2>&1 | ForEach-Object { "$_" })
    $signerExit = $LASTEXITCODE
    & (Join-Path $buildTools.FullName 'zipalign.exe') -c -P 16 4 $Apk 2>&1 | Out-Null
    $alignExit = $LASTEXITCODE
    $ErrorActionPreference = $old
    $subject = $signer | Where-Object { $_ -match 'certificate DN: ' } | Select-Object -First 1
    Check 'APK_SIGNED' ($signerExit -eq 0 -and $subject -and $subject -notmatch 'Android Debug') "$subject"
    Check 'APK_16K_ZIP_ALIGNED' ($alignExit -eq 0) "build-tools $($buildTools.Name)"

    # ---- 2 install ----
    $reply = Invoke-Adb 'install', $Apk
    Check 'INSTALL' ($reply -match 'Success' -and (Test-Installed)) $(if ($reply -match 'Success') { '' } else { $reply })
    if (-not (Test-Installed)) { throw 'Nothing was installed.' }

    # ---- 3 the smoke test ----
    Write-Host 'Running the game on the device (about 2 minutes)...'
    $lines = @(Invoke-Game '-autotest -keepdmod' 'run1')
    Test-GameRun 'GAME_RUNS' $lines
    $source = Get-Content -LiteralPath (Join-Path $scriptDir '..\source\App.cpp') -Raw
    $wantVersion = if ($source -match 'm_versionString = "([^"]+)"') { $Matches[1] } else { '?' }
    $version = Get-Line $lines 'APP_VERSION:'
    $apkVersion = if ((Invoke-Adb 'shell', 'dumpsys', 'package', $package) -match 'versionName=(\S+)') { $Matches[1] } else { '?' }
    Check 'VERSION' ($version -eq $wantVersion -and "V$apkVersion" -eq $wantVersion) "game $version, APK $apkVersion, source $wantVersion"

    $dmod = Get-Line $lines 'KEPT_DMOD:'
    Check 'DMOD_INSTALLED' ($dmod -match '^[A-Za-z0-9_-]+$') $dmod
    if ($dmod -notmatch '^[A-Za-z0-9_-]+$') { throw 'No DMOD to go on with.' }

    # ---- 4 a restart: the DMOD is still there, plays and saves ----
    $lines = @(Invoke-Game "-autotest -playdmod $dmod" 'run2')
    Test-GameRun 'DMOD_PLAYS' $lines
    Check 'DMOD_SAVED' ([bool]($lines -match 'DMOD_SAVE PASS \(saved to ')) ''

    # ---- 5 an update keeps the player's files ----
    $reply = Invoke-Adb 'install', '-r', $Apk
    Check 'UPDATE' ($reply -match 'Success') $(if ($reply -match 'Success') { '' } else { $reply })
    $lines = @(Invoke-Game "-autotest -playdmod $dmod" 'run3')
    Test-GameRun 'UPDATED_GAME_RUNS' $lines
    Check 'SAVE_SURVIVED' ([bool]($lines -match 'DMOD_SAVE PASS \(continued from the earlier save\)')) (Get-Line $lines 'RESULT: DMOD_SAVE')

    # ---- 6 uninstall ----
    $reply = Invoke-Adb 'uninstall', $package
    Check 'UNINSTALL' ($reply -match 'Success' -and -not (Test-Installed)) $(if ($reply -match 'Success') { '' } else { $reply })
    $left = Invoke-Adb 'shell', 'ls', '-d', "/sdcard/Android/data/$package", "/sdcard/Android/obb/$package", '2>/dev/null'
    Check 'UNINSTALL_ALL' (-not $left) $left
}
catch {
    Check 'TEST_COMPLETED' $false $_.Exception.Message
    if (Test-Installed) { Write-Host 'Removing the test install...'; Remove-App }
}

$total = $script:passed + $script:failed
$verdict = if ($script:failed -eq 0) { 'PASS' } else { 'FAIL' }
Write-Result "SECONDS: $([int]((Get-Date) - $start).TotalSeconds)"
Write-Result "SUMMARY: $verdict ($($script:passed)/$total, $($script:skipped) skipped)"
exit $(if ($script:failed -eq 0) { 0 } else { 1 })
