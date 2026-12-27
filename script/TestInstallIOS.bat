@echo off
setlocal
REM ============================================================
REM  Dink Smallwood HD - install test on a real iPhone or iPad
REM
REM  Lets TestInstallIOS.sh, on the mac, install the app on the
REM  device, run it (smoke test, a DMOD install, a restart that
REM  plays and saves that DMOD), update it, uninstall it and check
REM  what is left. See the top of TestInstallIOS.sh. It installs as
REM  a separate app, "Dink Test": a Dink HD already on the device,
REM  and its saves, aren't touched.
REM
REM  Usage: TestInstallIOS.bat [UDID] [build]
REM    no UDID  lists the devices the mac knows
REM    build    builds the source that is on the mac now (TestIOS.bat
REM             and BuildMac.bat put it there); without it the app
REM             BuildIOSRelease.sh archived is tested
REM
REM  The device must be unlocked and reachable (same network, or USB).
REM  Env: MAC_HOST overrides the ssh target (studiomac is the alias
REM    to use when studiomac.local doesn't resolve).
REM  Results: script\testruns\install-ios-<UDID>\install_results.txt
REM  Honors NO_PAUSE=1.  Exits 0 on pass, 1 on fail.
REM ============================================================

if not defined MAC_HOST set MAC_HOST=seth@studiomac.local
set SCRIPT_DIR=%~dp0
set UDID=%~1
if not "%UDID%"=="" goto :have_device
echo Usage: %~nx0 UDID [build]. Real devices the mac knows:
ssh %MAC_HOST% "xcrun devicectl list devices | grep physical"
goto :fail
:have_device
set MODE=
if /i "%~2"=="build" set MODE=build
if not "%~2"=="" if not defined MODE echo ERROR: Unknown option "%~2". Usage: %~nx0 UDID [build] & goto :fail
set OUT_DIR=%SCRIPT_DIR%testruns\install-ios-%UDID%

set APP_VERSION=
for /f tokens^=2^ delims^=^" %%V in ('findstr /C:"m_versionString = " "%SCRIPT_DIR%..\source\App.cpp"') do set APP_VERSION=%%V
if not defined APP_VERSION echo ERROR: No version found in source\App.cpp & goto :fail

if not exist "%OUT_DIR%" mkdir "%OUT_DIR%"
if exist "%OUT_DIR%\install_results.txt" del "%OUT_DIR%\install_results.txt"

ssh %MAC_HOST% "mkdir -p rtdink_installtest/package"
if errorlevel 1 echo ERROR: Can't reach %MAC_HOST%. & goto :fail
scp -q "%SCRIPT_DIR%TestInstallIOS.sh" %MAC_HOST%:rtdink_installtest/package/
if errorlevel 1 echo ERROR: Can't copy the test to %MAC_HOST%. & goto :fail
ssh %MAC_HOST% "bash rtdink_installtest/package/TestInstallIOS.sh %UDID% %APP_VERSION% %MODE%"
set RESULT=%errorlevel%

scp -q -r "%MAC_HOST%:rtdink_installtest/out-ios-%UDID%/*" "%OUT_DIR%"
if errorlevel 1 echo ERROR: No results came back. & goto :fail
echo Results copied to %OUT_DIR%
if not "%RESULT%"=="0" goto :fail

echo IOS INSTALL TEST: PASS
if not defined NO_PAUSE pause
exit /b 0

:fail
echo IOS INSTALL TEST: FAIL
if not defined NO_PAUSE pause
exit /b 1
