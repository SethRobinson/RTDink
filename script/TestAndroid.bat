@echo off
setlocal
REM ============================================================
REM  Dink Smallwood HD - Android automated smoke test (adb)
REM
REM  Runs -autotest on the attached device/emulator against the build
REM  already installed there (AndroidGradle\BuildAndInstallDebug.bat),
REM  copies the artifacts to script\testruns\android\ and reports
REM  PASS/FAIL. Options go to TestAndroid.ps1 (-Serial, -TimeoutSec).
REM
REM  Honors NO_PAUSE=1.  Exits 0 on pass, 1 on fail.
REM ============================================================

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0TestAndroid.ps1" %*
set RESULT=%ERRORLEVEL%
if not "%RESULT%"=="0" set RESULT=1
if not defined NO_PAUSE pause
exit /b %RESULT%
