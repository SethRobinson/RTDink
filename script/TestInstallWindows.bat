@echo off
setlocal
REM ============================================================
REM  Dink Smallwood HD - install test for the Windows installer
REM
REM  Installs DinkSmallwoodHDInstaller.exe for real, runs the
REM  installed game (smoke test, a DMOD install, a restart that
REM  plays and saves that DMOD), uninstalls it keeping the saves,
REM  installs it again to see the save is still good, uninstalls
REM  everything and checks nothing is left. About 3 minutes. See the
REM  top of TestInstallWindows.ps1.
REM
REM  Refuses to run if Dink HD is already installed for this user.
REM
REM  Usage: TestInstallWindows.bat [nosign] [cleanup]
REM    nosign   tests the unsigned installer that
REM             "BuildAndPackageWindows.bat nosign" makes
REM    cleanup  first removes what a killed run left installed
REM
REM  Results: script\testruns\install-windows\install_results.txt
REM  Honors NO_PAUSE=1.  Exits 0 on pass, 1 on fail.
REM ============================================================

REM shift moves %0 too, so this has to be read before the arguments are
set SCRIPT_DIR=%~dp0
set PS_ARGS=
:parse_args
if "%~1"=="" goto :args_done
if /i "%~1"=="nosign" (
	set PS_ARGS=%PS_ARGS% -AllowUnsigned -Installer "%SCRIPT_DIR%builds\installtest\DinkSmallwoodHDInstaller-unsigned.exe"
) else if /i "%~1"=="cleanup" (
	set PS_ARGS=%PS_ARGS% -RemoveLeftovers
) else (
	echo ERROR: Unknown option "%~1". Usage: TestInstallWindows.bat [nosign] [cleanup]
	goto :fail
)
shift
goto :parse_args
:args_done

powershell -NoProfile -ExecutionPolicy Bypass -File "%SCRIPT_DIR%TestInstallWindows.ps1" %PS_ARGS%
REM not "if errorlevel 1": a negative code is a failure too (PowerShell gives one when it can't find the file)
if not "%ERRORLEVEL%"=="0" goto :fail

echo WINDOWS INSTALL TEST: PASS
if not defined NO_PAUSE pause
exit /b 0

:fail
echo WINDOWS INSTALL TEST: FAIL
if not defined NO_PAUSE pause
exit /b 1
