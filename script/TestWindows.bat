@echo off
setlocal
REM ============================================================
REM  Dink Smallwood HD - Windows automated smoke test
REM
REM  Runs the already-built exe with -autotest (screenshots the
REM  main menu and a new game, installs a DMOD via the in-game
REM  browser and one from a URL, cleans up, quits) then collects
REM  the artifacts into script\testruns\windows\ and reports
REM  PASS/FAIL.  Build first (see AGENTS.md for the MSBuild
REM  command).  Honors NO_PAUSE=1.  Exits 0 on pass, 1 on fail.
REM
REM  It runs in its own copy of the game (script\testruns\windows\run),
REM  so somebody can play the one in bin\ meanwhile and keeps their
REM  saves and Continue.  Don't start this script twice at once.
REM ============================================================

set SCRIPT_DIR=%~dp0
set EXE=%SCRIPT_DIR%..\bin\winRTDink_Release GL.exe
set BIN_DIR=%SCRIPT_DIR%..\bin
set OUT_DIR=%SCRIPT_DIR%testruns\windows
set RUN_DIR=%SCRIPT_DIR%testruns\windows\run
set AUTOTEST_DIR=%SCRIPT_DIR%testruns\windows\run\autotest

if exist "%EXE%" goto :exe_ok
echo ERROR: "%EXE%" not found. Build it first, see AGENTS.md.
goto :fail
:exe_ok

if not exist "%RUN_DIR%" mkdir "%RUN_DIR%"
REM start like a fresh install: nothing of an earlier run
if exist "%SCRIPT_DIR%testruns\windows\run\autotest" rd /s /q "%SCRIPT_DIR%testruns\windows\run\autotest"
if exist "%SCRIPT_DIR%testruns\windows\run\dmods" rd /s /q "%SCRIPT_DIR%testruns\windows\run\dmods"
for %%f in (save.dat state.dat log.txt dink\continue_state.dat) do if exist "%RUN_DIR%\%%f" del "%RUN_DIR%\%%f"
mkdir "%RUN_DIR%\dmods"
for %%d in (audio interface dink) do (
	robocopy "%BIN_DIR%\%%d" "%RUN_DIR%\%%d" /E /NJH /NJS /NP /NFL /NDL /XF save*.dat quicksave* autosave* continue_state* >NUL
	if errorlevel 8 goto :copy_failed
)
for %%f in (fmod.dll zlibwapi.dll libcurl-x64.dll curl-ca-bundle.crt version_history.txt "winRTDink_Release GL.exe") do (
	copy /y "%BIN_DIR%\%%~f" "%RUN_DIR%\" >NUL || goto :copy_failed
)

echo Running autotest (the game window will open and drive itself, ~1-2 minutes)...
REM -nofocus: never take the foreground from whoever is using the PC, and keep running
REM without focus (the main loop otherwise freezes when the window isn't active)
start "" /wait /D "%RUN_DIR%" "%RUN_DIR%\winRTDink_Release GL.exe" -autotest -nofocus

if exist "%AUTOTEST_DIR%\autotest_results.txt" goto :results_ok
echo ERROR: No results file was written. Check %RUN_DIR%\log.txt
goto :fail

:copy_failed
echo ERROR: Couldn't copy the game to %RUN_DIR%, is a test still running there?
goto :fail
:results_ok

if not exist "%OUT_DIR%" mkdir "%OUT_DIR%"
xcopy /y /q "%AUTOTEST_DIR%\*" "%OUT_DIR%\" >NUL

echo.
echo ---- autotest_results.txt ----
type "%OUT_DIR%\autotest_results.txt"
echo ------------------------------
echo Artifacts copied to %OUT_DIR%
echo.

findstr /C:"SUMMARY: PASS" "%OUT_DIR%\autotest_results.txt" >NUL
if errorlevel 1 goto :fail

echo WINDOWS AUTOTEST: PASS
if not defined NO_PAUSE pause
exit /b 0

:fail
echo WINDOWS AUTOTEST: FAIL
if not defined NO_PAUSE pause
exit /b 1
