@echo off
setlocal
REM ============================================================
REM  Dink Smallwood HD - opens every menu at several window shapes
REM
REM  Runs TestMenus.ps1: checks that every button and label is on
REM  the screen and leaves a picture of each menu in
REM  script\testruns\menus\.  Build the Windows version first.
REM  Extra args go to the .ps1 (e.g. -Sizes 1920x1080 -Menus main).
REM  Honors NO_PAUSE=1.  Exits 0 on pass, 1 on fail.
REM ============================================================

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0TestMenus.ps1" %*
set RESULT=%ERRORLEVEL%
if not "%RESULT%"=="0" set RESULT=1
if not defined NO_PAUSE pause
exit /b %RESULT%
