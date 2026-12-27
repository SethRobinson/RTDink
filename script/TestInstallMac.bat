@echo off
setlocal
REM ============================================================
REM  Dink Smallwood HD - install test for the Mac DMG (remote)
REM
REM  Copies the DMG that would be uploaded to the mac and lets
REM  TestInstallMac.sh install it there, run it (smoke test, a DMOD
REM  install, a restart that plays and saves that DMOD), delete it
REM  and check what is left. See the top of TestInstallMac.sh.
REM  An installed Dink HD and its saves on the mac aren't touched.
REM
REM  Usage: TestInstallMac.bat [nonotarize]
REM    nonotarize  tests the DMG that "BuildMac.bat nonotarize" makes
REM
REM  Prerequisite: user "seth" logged into the mac's GUI session.
REM  Env: MAC_HOST overrides the ssh target (studiomac is the alias
REM    to use when studiomac.local doesn't resolve).
REM  Results: script\testruns\install-mac\install_results.txt
REM  Honors NO_PAUSE=1.  Exits 0 on pass, 1 on fail.
REM ============================================================

if not defined MAC_HOST set MAC_HOST=seth@studiomac.local
set SCRIPT_DIR=%~dp0
set OUT_DIR=%SCRIPT_DIR%testruns\install-mac
set PACKAGE=%SCRIPT_DIR%DinkSmallwoodHD.dmg
set MODE=
if /i "%~1"=="nonotarize" set MODE=nonotarize
if /i "%~1"=="nonotarize" set PACKAGE=%SCRIPT_DIR%builds\installtest\DinkSmallwoodHD-test.dmg
if not "%~1"=="" if not defined MODE echo ERROR: Unknown option "%~1". Usage: %~nx0 [nonotarize] & goto :fail
if not exist "%PACKAGE%" echo ERROR: "%PACKAGE%" not found. Run BuildMac.bat %MODE% first. & goto :fail

set APP_VERSION=
for /f tokens^=2^ delims^=^" %%V in ('findstr /C:"m_versionString = " "%SCRIPT_DIR%..\source\App.cpp"') do set APP_VERSION=%%V
if not defined APP_VERSION echo ERROR: No version found in source\App.cpp & goto :fail

if not exist "%OUT_DIR%" mkdir "%OUT_DIR%"
if exist "%OUT_DIR%\install_results.txt" del "%OUT_DIR%\install_results.txt"

echo Copying "%PACKAGE%" to %MAC_HOST%...
ssh %MAC_HOST% "mkdir -p rtdink_installtest/package"
if errorlevel 1 echo ERROR: Can't reach %MAC_HOST%. & goto :fail
scp -q "%PACKAGE%" "%SCRIPT_DIR%TestInstallMac.sh" %MAC_HOST%:rtdink_installtest/package/
if errorlevel 1 echo ERROR: Copy failed. & goto :fail

for %%F in ("%PACKAGE%") do set PACKAGE_NAME=%%~nxF
ssh %MAC_HOST% "bash rtdink_installtest/package/TestInstallMac.sh rtdink_installtest/package/%PACKAGE_NAME% %APP_VERSION% %MODE%"
set RESULT=%errorlevel%

scp -q -r "%MAC_HOST%:rtdink_installtest/out/*" "%OUT_DIR%"
if errorlevel 1 echo ERROR: No results came back. & goto :fail
echo Results copied to %OUT_DIR%
if not "%RESULT%"=="0" goto :fail

echo MAC INSTALL TEST: PASS
if not defined NO_PAUSE pause
exit /b 0

:fail
echo MAC INSTALL TEST: FAIL
if not defined NO_PAUSE pause
exit /b 1
