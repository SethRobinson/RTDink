@echo off
setlocal
REM ============================================================
REM  Dink Smallwood HD - HTML5 automated smoke test
REM
REM  Runs TestHTML5.ps1: serves the built web version locally, runs
REM  -autotest in headless Edge, collects the artifacts into
REM  script\testruns\html5\.  Build first with
REM  html5\build_release.bat nopause.  Extra args go to the .ps1
REM  (e.g. -ShowBrowser).  Honors NO_PAUSE=1.  Exits 0 on pass, 1 on fail.
REM ============================================================

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0TestHTML5.ps1" %*
set RESULT=%ERRORLEVEL%
if not "%RESULT%"=="0" set RESULT=1
if not defined NO_PAUSE pause
exit /b %RESULT%
