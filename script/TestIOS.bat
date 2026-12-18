@echo off
CHCP 437 >NUL
setlocal enabledelayedexpansion
REM ============================================================
REM  Dink Smallwood HD - iOS simulator automated smoke test (remote)
REM
REM  Pushes the source to the mac (committed HEAD, or the working tree
REM  with "local"), builds RTDink.xcodeproj for the iOS simulator there,
REM  runs -autotest on a fresh install (script/TestIOSSim.sh does the mac
REM  side) and copies the artifacts back to script\testruns\ios\.
REM
REM  Usage: TestIOS.bat [local]
REM  Env:   MAC_HOST (default seth@studiomac.local), IOS_SIM_NAME
REM
REM  The mac's proton checkout is updated from GitHub (git pull --ff-only),
REM  like BuildMac.bat: proton changes must be pushed to be tested here.
REM  The iOS icons and curl-ca-bundle.crt are not in git; they are copied
REM  over from this checkout when the mac lacks them.
REM
REM  Honors NO_PAUSE=1.  Exits 0 on pass, 1 on fail.
REM ============================================================

if not defined MAC_HOST set MAC_HOST=seth@studiomac.local
set MAC_REPO=projects/proton/RTDink
set MAC_PROTON=projects/proton
set BUILD_BRANCH=ios-test-build
set SCRIPT_DIR=%~dp0
set OUT_DIR=%SCRIPT_DIR%testruns\ios
set LOCAL_MODE=
for %%A in (%*) do (
    if /i "%%~A"=="local" (set LOCAL_MODE=1) else (
        echo ERROR: Unknown option "%%~A". Usage: %~nx0 [local]
        goto :fail
    )
)
pushd "%SCRIPT_DIR%.." || goto :fail

ssh %MAC_HOST% "test -d %MAC_REPO%/.git"
if errorlevel 1 echo ERROR: No RTDink checkout on the mac. Run BuildMac.bat once to set it up. & goto :fail_pop
ssh %MAC_HOST% "cd %MAC_PROTON% && git pull --ff-only" >NUL 2>&1

REM Push straight to MAC_HOST rather than a saved git remote, so a MAC_HOST override reaches git too
set MAC_GIT_URL=%MAC_HOST%:%MAC_REPO%
REM a non-bare repo refuses a push to its checked-out branch
ssh %MAC_HOST% "cd %MAC_REPO% && git checkout -q --detach --force HEAD" >NUL 2>&1

if not defined LOCAL_MODE goto :push_head
echo [setup] LOCAL mode: snapshotting the working tree...
set SNAP_TREE=
set SNAP_COMMIT=
set GIT_INDEX_FILE=%TEMP%\rtdink_ios_snapshot_index
del "%GIT_INDEX_FILE%" >NUL 2>&1
git read-tree HEAD
git add -A
git rm --cached -q --ignore-unmatch agents_secret.md "bin/dink/save*.dat" "bin/dink/quicksave.dat" "bin/dink/continue_state.dat" "bin/dink/autosave*.dat" "bin/save.dat" >NUL 2>&1
for /f %%T in ('git write-tree') do set SNAP_TREE=%%T
for /f %%C in ('git commit-tree !SNAP_TREE! -p HEAD -m "ios test snapshot (throwaway, not a real commit)"') do set SNAP_COMMIT=%%C
set GIT_INDEX_FILE=
del "%TEMP%\rtdink_ios_snapshot_index" >NUL 2>&1
if not defined SNAP_COMMIT echo ERROR: Failed to snapshot the working tree. & goto :fail_pop
git push %MAC_GIT_URL% !SNAP_COMMIT!:refs/heads/%BUILD_BRANCH% --force
if errorlevel 1 echo ERROR: Failed to push to the mac. & goto :fail_pop
goto :push_done
:push_head
git push %MAC_GIT_URL% HEAD:refs/heads/%BUILD_BRANCH% --force
if errorlevel 1 echo ERROR: Failed to push to the mac. & goto :fail_pop
:push_done

ssh %MAC_HOST% "cd %MAC_REPO% && git checkout --force %BUILD_BRANCH% && git clean -fdq"
if errorlevel 1 echo ERROR: Failed to prepare the repo on the mac. & goto :fail_pop

REM untracked build inputs the Xcode project lists
ssh %MAC_HOST% "test -f %MAC_REPO%/iOSIcons/Icon.png"
if not errorlevel 1 goto :icons_ok
if not exist "iOSIcons\Icon.png" echo ERROR: iOSIcons\ is missing here and on the mac. & goto :fail_pop
ssh %MAC_HOST% "mkdir -p %MAC_REPO%/iOSIcons"
scp -q iOSIcons\*.png %MAC_HOST%:%MAC_REPO%/iOSIcons/
if errorlevel 1 echo ERROR: Failed to copy iOSIcons to the mac. & goto :fail_pop
:icons_ok
ssh %MAC_HOST% "mkdir -p %MAC_REPO%/bin/dmods && test -f %MAC_REPO%/bin/curl-ca-bundle.crt"
if not errorlevel 1 goto :crt_ok
scp -q bin\curl-ca-bundle.crt %MAC_HOST%:%MAC_REPO%/bin/curl-ca-bundle.crt
if errorlevel 1 echo ERROR: Failed to copy curl-ca-bundle.crt to the mac. & goto :fail_pop
:crt_ok
popd

echo Building and running on the iOS simulator (a few minutes)...
set RUN_OK=1
ssh %MAC_HOST% "IOS_SIM_NAME='%IOS_SIM_NAME%' bash %MAC_REPO%/script/TestIOSSim.sh"
if errorlevel 1 set RUN_OK=

if not exist "%OUT_DIR%" mkdir "%OUT_DIR%"
for %%F in (autotest_results.txt autotest_mainmenu.png autotest_newgame.png log.txt) do (
    if exist "%OUT_DIR%\%%F" del "%OUT_DIR%\%%F"
    ssh %MAC_HOST% "test -f rtdink_iostest_out/%%F" && scp -q %MAC_HOST%:rtdink_iostest_out/%%F "%OUT_DIR%\%%F"
)
if not exist "%OUT_DIR%\autotest_results.txt" echo ERROR: No results file came back. & goto :fail

echo.
echo ---- autotest_results.txt ----
type "%OUT_DIR%\autotest_results.txt"
echo ------------------------------
echo Artifacts copied to %OUT_DIR%
echo.

if not defined RUN_OK goto :fail
findstr /C:"SUMMARY: PASS" "%OUT_DIR%\autotest_results.txt" >NUL
if errorlevel 1 goto :fail

echo IOS AUTOTEST: PASS
if not defined NO_PAUSE pause
exit /b 0

:fail_pop
popd
:fail
echo IOS AUTOTEST: FAIL
if not defined NO_PAUSE pause
exit /b 1
