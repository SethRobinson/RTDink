@echo off
setlocal
REM ============================================================
REM  Dink Smallwood HD - install test for a flatpak bundle (remote)
REM
REM  Copies the bundle that would be uploaded to glados and lets
REM  TestInstallLinux.sh install it there for a fresh user, run it
REM  (smoke test, a DMOD install, a restart that plays and saves
REM  that DMOD), uninstall it and check what is left. See the top
REM  of TestInstallLinux.sh. The flatpak BuildFlatpak.bat installs
REM  on glados, and its saves, aren't touched.
REM
REM  Usage: TestInstallLinux.bat [x86_64|aarch64]
REM    aarch64 runs through qemu-user-static on glados, slowly.
REM  Env: LINUX_HOST overrides the ssh target (default glados@glados).
REM  Results: script\testruns\install-linux-<arch>\install_results.txt
REM  Honors NO_PAUSE=1.  Exits 0 on pass, 1 on fail.
REM ============================================================

if not defined LINUX_HOST set LINUX_HOST=glados@glados
set SCRIPT_DIR=%~dp0
set ARCH=
if "%~1"=="" set ARCH=x86_64
if /i "%~1"=="x86_64" set ARCH=x86_64
if /i "%~1"=="aarch64" set ARCH=aarch64
if /i "%~1"=="arm64" set ARCH=aarch64
if not defined ARCH echo ERROR: Unknown architecture "%~1". Use x86_64 or aarch64. & goto :fail
set OUT_DIR=%SCRIPT_DIR%testruns\install-linux-%ARCH%
set PACKAGE_NAME=DinkSmallwoodHD-%ARCH%.flatpak
set PACKAGE=%SCRIPT_DIR%%PACKAGE_NAME%
if not exist "%PACKAGE%" echo ERROR: "%PACKAGE%" not found. Run BuildFlatpak.bat %ARCH% first. & goto :fail

set APP_VERSION=
for /f tokens^=2^ delims^=^" %%V in ('findstr /C:"m_versionString = " "%SCRIPT_DIR%..\source\App.cpp"') do set APP_VERSION=%%V
if not defined APP_VERSION echo ERROR: No version found in source\App.cpp & goto :fail

if not exist "%OUT_DIR%" mkdir "%OUT_DIR%"
if exist "%OUT_DIR%\install_results.txt" del "%OUT_DIR%\install_results.txt"

echo Copying "%PACKAGE%" to %LINUX_HOST%...
ssh %LINUX_HOST% "mkdir -p rtdink_installtest/package-%ARCH%"
if errorlevel 1 echo ERROR: Can't reach %LINUX_HOST%. & goto :fail
scp -q "%PACKAGE%" "%SCRIPT_DIR%TestInstallLinux.sh" %LINUX_HOST%:rtdink_installtest/package-%ARCH%/
if errorlevel 1 echo ERROR: Copy failed. & goto :fail

ssh %LINUX_HOST% "bash rtdink_installtest/package-%ARCH%/TestInstallLinux.sh rtdink_installtest/package-%ARCH%/%PACKAGE_NAME% %APP_VERSION% %ARCH%"
set RESULT=%errorlevel%

scp -q -r "%LINUX_HOST%:rtdink_installtest/out-%ARCH%/*" "%OUT_DIR%"
if errorlevel 1 echo ERROR: No results came back. & goto :fail
echo Results copied to %OUT_DIR%
if not "%RESULT%"=="0" goto :fail

echo LINUX INSTALL TEST: PASS (%ARCH%)
if not defined NO_PAUSE pause
exit /b 0

:fail
echo LINUX INSTALL TEST: FAIL
if not defined NO_PAUSE pause
exit /b 1
