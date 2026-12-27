# Dink Smallwood HD - Android automated smoke test (adb)
#
# Runs -autotest on the first device/emulator adb sees (or -Serial), using the
# build that is ALREADY INSTALLED there (AndroidGradle\BuildAndInstallDebug.bat
# or `gradlew installDebug`); this script never builds. The parms go in as the
# "parms" intent extra (Proton's SharedActivity reads it). RTDink keeps its
# save dir in the app's external files dir (SetPreferSDCardForStorage), so the
# results come back with adb from /sdcard/Android/data/<package>/files/autotest/,
# with run-as (debuggable builds) as the fallback.
#
# Exit 0 = SUMMARY: PASS, 1 = anything else. Artifacts: script\testruns\android\

param(
    [string]$Serial = '',
    [int]$TimeoutSec = 600,
    [string]$Package = 'com.rtsoft.rtdink'
)

$ErrorActionPreference = 'Stop'
$activity = 'com.rtsoft.RTAndroidApp.Main' # every Proton app shares this entry class
$outDir = Join-Path $PSScriptRoot 'testruns\android'
$artifacts = @('autotest_results.txt', 'autotest_mainmenu.png', 'autotest_newgame.png')

function Find-Adb
{
    $cmd = Get-Command adb -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    foreach ($root in @($env:ANDROID_HOME, $env:ANDROID_SDK_ROOT))
    {
        if ($root -and (Test-Path (Join-Path $root 'platform-tools\adb.exe'))) { return (Join-Path $root 'platform-tools\adb.exe') }
    }
    throw 'adb not found: put platform-tools on PATH or set ANDROID_HOME'
}

$adb = Find-Adb
$adbArgs = @()
if ($Serial) { $adbArgs = @('-s', $Serial) }
function Invoke-Adb { & $adb @adbArgs @args }

try
{
    $devices = (& $adb devices) -match "`tdevice$"
    if (-not $devices) { throw 'no device/emulator visible to adb (plug one in or start an emulator)' }
    if (-not $Serial -and @($devices).Count -gt 1) { Write-Host "Several devices attached, using the first (pass -Serial to pick): $($devices[0])" }

    $installed = Invoke-Adb shell pm list packages $Package
    if (-not ($installed -match "package:$([regex]::Escape($Package))$")) { throw "$Package is not installed; run AndroidGradle\BuildAndInstallDebug.bat first" }

    $extDir = "/sdcard/Android/data/$Package/files/autotest"
    $runAsDir = "files/autotest" # relative to the app's private data dir, for run-as

    function Read-Remote([string]$name)
    {
        # adb's shell user can read the app's external dir on current Android; older or locked-down
        # devices need run-as, which only works for debuggable builds
        $tmp = [IO.Path]::GetTempFileName()
        try
        {
            cmd /c "`"$adb`" $($adbArgs -join ' ') exec-out cat $extDir/$name > `"$tmp`" 2>nul"
            if ((Get-Item $tmp).Length -eq 0)
            {
                cmd /c "`"$adb`" $($adbArgs -join ' ') exec-out run-as $Package cat $runAsDir/$name > `"$tmp`" 2>nul"
            }
            $bytes = [IO.File]::ReadAllBytes($tmp)
            if ($bytes.Length -eq 0) { return $null }
            # a missing file comes back as an error message, not an empty stream
            $head = [Text.Encoding]::ASCII.GetString($bytes, 0, [Math]::Min(80, $bytes.Length))
            if ($head -match 'No such file|Permission denied|not debuggable|run-as:') { return $null }
            return ,$bytes
        }
        finally { Remove-Item -LiteralPath $tmp -ErrorAction SilentlyContinue }
    }

    Invoke-Adb shell am force-stop $Package | Out-Null
    # only the three files this script reads, by literal name
    foreach ($a in $artifacts) { Invoke-Adb shell rm -f "$extDir/$a" 2>$null | Out-Null }

    Write-Host "Running the autotest on the device (~2-3 minutes)..."
    Invoke-Adb shell input keyevent KEYCODE_WAKEUP | Out-Null   # the game pauses while the screen is off
    Invoke-Adb shell am start -n "$Package/$activity" --es parms "'-autotest'" | Out-Null

    $deadline = (Get-Date).AddSeconds($TimeoutSec)
    $results = $null
    $state = 'timeout'
    while ((Get-Date) -lt $deadline)
    {
        Start-Sleep -Seconds 5
        $bytes = Read-Remote 'autotest_results.txt'
        if ($bytes)
        {
            $text = [Text.Encoding]::UTF8.GetString($bytes)
            if ($text -match '(?m)^SUMMARY:') { $results = $text; $state = 'done'; break }
        }
        $procId = Invoke-Adb shell pidof $Package
        if (-not $procId)
        {
            # the autotest quits the app when it finishes; read once more in case that just happened,
            # otherwise the process went away early (a crash)
            Start-Sleep -Seconds 2
            $bytes = Read-Remote 'autotest_results.txt'
            if ($bytes) { $text = [Text.Encoding]::UTF8.GetString($bytes) } else { $text = '' }
            if ($text -match '(?m)^SUMMARY:') { $results = $text; $state = 'done' } else { $state = 'exited' }
            break
        }
    }
    Invoke-Adb shell am force-stop $Package | Out-Null

    if (-not (Test-Path $outDir)) { New-Item -ItemType Directory -Path $outDir | Out-Null }
    foreach ($a in $artifacts)
    {
        $dst = Join-Path $outDir $a
        if (Test-Path -LiteralPath $dst) { Remove-Item -LiteralPath $dst }
        $bytes = Read-Remote $a
        if ($bytes) { [IO.File]::WriteAllBytes($dst, $bytes) }
    }

    if ($state -ne 'done')
    {
        Write-Host "ERROR: no summary ($state). Recent log:"
        Invoke-Adb logcat -d -t 40 | Select-Object -Last 40 | ForEach-Object { "  $_" }
        throw "autotest did not finish ($state)"
    }

    Write-Host ''
    Write-Host '---- autotest_results.txt ----'
    Write-Host $results.TrimEnd()
    Write-Host '------------------------------'
    Write-Host "Artifacts copied to $outDir"
    Write-Host ''
    if ($results -match '(?m)^SUMMARY: PASS') { Write-Host 'ANDROID AUTOTEST: PASS'; exit 0 }
    Write-Host 'ANDROID AUTOTEST: FAIL'
    exit 1
}
catch
{
    Write-Host "ERROR: $($_.Exception.Message)"
    Write-Host 'ANDROID AUTOTEST: FAIL'
    exit 1
}
