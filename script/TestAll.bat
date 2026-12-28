@echo off
setlocal EnableDelayedExpansion
REM ============================================================
REM  Dink Smallwood HD - run every automated test we have
REM
REM  Usage: TestAll.bat [mac] [linux] [html5] [ios] [all] [nowin]
REM    (no args)  unit tests + the Windows -autotest smoke test + the
REM               Windows menu layout test (TestMenus.bat)
REM    mac        also TestMac.bat (needs a BuildMac.bat build and
REM               seth logged into the mac's GUI session)
REM    linux      also TestLinux.bat (tests the flatpak installed on
REM               glados, run BuildFlatpak.bat first)
REM    html5      also TestHTML5.bat (headless Edge against html5\, run
REM               html5\build_release.bat first)
REM    ios        also TestIOS.bat (builds the committed HEAD for the iOS
REM               simulator on the mac and runs it there)
REM    all        mac + linux + html5 + ios
REM    nowin      skip the Windows game runs (unit tests still run)
REM
REM  Unit tests (no game build needed):
REM    dinkc_goto     tests\dinkc_goto.cpp, built with MSVC
REM    touch_stick    tests\touch_stick.cpp (the on-screen joypad), MSVC
REM    dmod_cleanup   tests\dmod_cleanup.cpp, built with MSVC, run
REM                   against a fresh folder in testruns\unit\fixtures
REM    archive_safety proton's tests\archive_safety.cpp (the .dmod
REM                   unpacker), built with MSVC, run in a fresh folder
REM                   in testruns\unit\fixtures
REM    dmod_files     tests\dmod_files.cpp (script text and dir.ff readers),
REM                   built with MSVC, run in a fresh folder in
REM                   testruns\unit\fixtures
REM    image_safety   proton's tests\image_safety.cpp (the BMP, RTTEX and
REM                   JPG loaders), built with MSVC
REM    html5_loader   node tests\html5_loader.cjs (skipped without node)
REM  The smoke tests need their builds to exist already (this script
REM  never builds the game, except that TestIOS.bat builds for the
REM  simulator itself); see AGENTS.md.  Everything lands in
REM  script\testruns\ (gitignored); the summary table is also written
REM  to testruns\testall_summary.txt.
REM  Honors NO_PAUSE=1 (passed through to the per-platform scripts).
REM  Exits 0 if everything that ran passed, 1 otherwise.
REM ============================================================

set "SCRIPT_DIR=%~dp0"
set "RTDINK=%SCRIPT_DIR%.."
set "PROTON_SHARED=%SCRIPT_DIR%..\..\shared"
set "PROTON_TESTS=%SCRIPT_DIR%..\..\tests"
set "BZ2=%SCRIPT_DIR%..\..\shared\util\bzip2"
set "RUNS_DIR=%SCRIPT_DIR%testruns"
set "UNIT_DIR=%SCRIPT_DIR%testruns\unit"
set "SUMMARY=%SCRIPT_DIR%testruns\testall_summary.txt"

set RUN_WIN=1
set RUN_MAC=0
set RUN_LINUX=0
set RUN_HTML5=0
set RUN_IOS=0
:parse_args
if "%~1"=="" goto :args_done
if /i "%~1"=="mac" set RUN_MAC=1
if /i "%~1"=="linux" set RUN_LINUX=1
if /i "%~1"=="html5" set RUN_HTML5=1
if /i "%~1"=="ios" set RUN_IOS=1
if /i "%~1"=="all" set RUN_MAC=1& set RUN_LINUX=1& set RUN_HTML5=1& set RUN_IOS=1
if /i "%~1"=="nowin" set RUN_WIN=0
shift
goto :parse_args
:args_done

if not exist "%RUNS_DIR%" mkdir "%RUNS_DIR%"
if not exist "%UNIT_DIR%" mkdir "%UNIT_DIR%"
if not exist "%UNIT_DIR%\fixtures" mkdir "%UNIT_DIR%\fixtures"

set FAILED=0
set RESULTS=
> "%SUMMARY%" echo TestAll run %DATE% %TIME%

REM ---- MSVC environment for the unit tests ----
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VSDIR="
if exist "%VSWHERE%" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR set "VSDIR=C:\Program Files\Microsoft Visual Studio\18\Community"
set "VCVARS=%VSDIR%\VC\Auxiliary\Build\vcvars64.bat"
set HAVE_CL=0
if exist "%VCVARS%" (
	call "%VCVARS%" >nul
	where cl >nul 2>&1 && set HAVE_CL=1
)

REM ---- unit: dinkc_goto ----
if "%HAVE_CL%"=="1" (
	cl /nologo /EHsc /W3 /WX /Fe"%UNIT_DIR%\dinkc_goto.exe" /Fo"%UNIT_DIR%\\" "%RTDINK%\tests\dinkc_goto.cpp" > "%UNIT_DIR%\dinkc_goto_build.txt" 2>&1
	if errorlevel 1 (
		call :record dinkc_goto FAIL "build failed, see testruns\unit\dinkc_goto_build.txt"
	) else (
		"%UNIT_DIR%\dinkc_goto.exe" > "%UNIT_DIR%\dinkc_goto.txt" 2>&1
		if errorlevel 1 (call :record dinkc_goto FAIL "see testruns\unit\dinkc_goto.txt") else (call :record dinkc_goto PASS "")
	)
) else (
	call :record dinkc_goto FAIL "MSVC not found at %VCVARS%"
)

REM ---- unit: touch_stick ----
if "%HAVE_CL%"=="1" (
	cl /nologo /EHsc /W3 /WX /Fe"%UNIT_DIR%\touch_stick.exe" /Fo"%UNIT_DIR%\\" "%RTDINK%\tests\touch_stick.cpp" > "%UNIT_DIR%\touch_stick_build.txt" 2>&1
	if errorlevel 1 (
		call :record touch_stick FAIL "build failed, see testruns\unit\touch_stick_build.txt"
	) else (
		"%UNIT_DIR%\touch_stick.exe" > "%UNIT_DIR%\touch_stick.txt" 2>&1
		if errorlevel 1 (call :record touch_stick FAIL "see testruns\unit\touch_stick.txt") else (call :record touch_stick PASS "")
	)
) else (
	call :record touch_stick FAIL "MSVC not found at %VCVARS%"
)

REM ---- unit: wasd_keys ----
if "%HAVE_CL%"=="1" (
	cl /nologo /EHsc /W3 /WX /Fe"%UNIT_DIR%\wasd_keys.exe" /Fo"%UNIT_DIR%\\" "%RTDINK%\tests\wasd_keys.cpp" > "%UNIT_DIR%\wasd_keys_build.txt" 2>&1
	if errorlevel 1 (
		call :record wasd_keys FAIL "build failed, see testruns\unit\wasd_keys_build.txt"
	) else (
		"%UNIT_DIR%\wasd_keys.exe" > "%UNIT_DIR%\wasd_keys.txt" 2>&1
		if errorlevel 1 (call :record wasd_keys FAIL "see testruns\unit\wasd_keys.txt") else (call :record wasd_keys PASS "")
	)
) else (
	call :record wasd_keys FAIL "MSVC not found at %VCVARS%"
)

REM ---- unit: dmod_cleanup ----
if "%HAVE_CL%"=="1" (
	cl /nologo /EHsc /W3 /WX /I "%PROTON_SHARED%" /Fe"%UNIT_DIR%\dmod_cleanup.exe" /Fo"%UNIT_DIR%\\" "%RTDINK%\tests\dmod_cleanup.cpp" > "%UNIT_DIR%\dmod_cleanup_build.txt" 2>&1
	if errorlevel 1 (
		call :record dmod_cleanup FAIL "build failed, see testruns\unit\dmod_cleanup_build.txt"
	) else (
		REM a new empty folder each run (the test insists on "deletion-safety" in the path and only deletes inside it)
		set "FIXTURE=%UNIT_DIR%\fixtures\deletion-safety_!RANDOM!!RANDOM!"
		mkdir "!FIXTURE!"
		for %%f in ("!FIXTURE!") do set "FIXTURE=%%~ff"
		"%UNIT_DIR%\dmod_cleanup.exe" "!FIXTURE!" > "%UNIT_DIR%\dmod_cleanup.txt" 2>&1
		if errorlevel 1 (call :record dmod_cleanup FAIL "see testruns\unit\dmod_cleanup.txt") else (call :record dmod_cleanup PASS "")
	)
) else (
	call :record dmod_cleanup FAIL "MSVC not found at %VCVARS%"
)

REM ---- unit: archive_safety ----
if not exist "%PROTON_TESTS%\archive_safety.cpp" (
	call :record archive_safety SKIP "this proton checkout has no tests\archive_safety.cpp"
) else if "%HAVE_CL%"=="1" (
	cl /nologo /EHsc /W3 /WX /I "%PROTON_TESTS%\archive_stubs" /Fe"%UNIT_DIR%\archive_safety.exe" /Fo"%UNIT_DIR%\\" "%PROTON_TESTS%\archive_safety.cpp" "%BZ2%\blocksort.c" "%BZ2%\bzlib.c" "%BZ2%\compress.c" "%BZ2%\crctable.c" "%BZ2%\decompress.c" "%BZ2%\huffman.c" "%BZ2%\randtable.c" > "%UNIT_DIR%\archive_safety_build.txt" 2>&1
	if errorlevel 1 (
		call :record archive_safety FAIL "build failed, see testruns\unit\archive_safety_build.txt"
	) else (
		REM it wants a folder with no earlier run in it, and deletes nothing
		set "FIXTURE=%UNIT_DIR%\fixtures\archive-safety_!RANDOM!!RANDOM!"
		mkdir "!FIXTURE!"
		for %%f in ("!FIXTURE!") do set "FIXTURE=%%~ff"
		"%UNIT_DIR%\archive_safety.exe" "!FIXTURE!" > "%UNIT_DIR%\archive_safety.txt" 2>&1
		if errorlevel 1 (call :record archive_safety FAIL "see testruns\unit\archive_safety.txt") else (call :record archive_safety PASS "")
	)
) else (
	call :record archive_safety FAIL "MSVC not found at %VCVARS%"
)

REM ---- unit: dmod_files ----
if "%HAVE_CL%"=="1" (
	cl /nologo /EHsc /W3 /WX /I "%RTDINK%\tests\dmod_files_stubs" /I "%RTDINK%\source\dink" /Fe"%UNIT_DIR%\dmod_files.exe" /Fo"%UNIT_DIR%\\" "%RTDINK%\tests\dmod_files.cpp" "%RTDINK%\source\dink\misc_util.cpp" "%RTDINK%\source\dink\FFReader.cpp" > "%UNIT_DIR%\dmod_files_build.txt" 2>&1
	if errorlevel 1 (
		call :record dmod_files FAIL "build failed, see testruns\unit\dmod_files_build.txt"
	) else (
		REM it writes its test files to a folder of its own, and deletes nothing
		set "FIXTURE=%UNIT_DIR%\fixtures\dmod-files_!RANDOM!!RANDOM!"
		mkdir "!FIXTURE!"
		for %%f in ("!FIXTURE!") do set "FIXTURE=%%~ff"
		"%UNIT_DIR%\dmod_files.exe" "!FIXTURE!" > "%UNIT_DIR%\dmod_files.txt" 2>&1
		if errorlevel 1 (call :record dmod_files FAIL "see testruns\unit\dmod_files.txt") else (call :record dmod_files PASS "")
	)
) else (
	call :record dmod_files FAIL "MSVC not found at %VCVARS%"
)

REM ---- unit: image_safety ----
if not exist "%PROTON_TESTS%\image_safety.cpp" (
	call :record image_safety SKIP "this proton checkout has no tests\image_safety.cpp"
) else if "%HAVE_CL%"=="1" (
	REM No NDEBUG, so an assert on a file's contents fails the test.  Its objects get a folder of their own (jpeglib is 46 files).
	if not exist "%UNIT_DIR%\image_safety_obj" mkdir "%UNIT_DIR%\image_safety_obj"
	cl /nologo /EHsc /W3 /WX /O2 /D_CRT_SECURE_NO_WARNINGS /I "%PROTON_TESTS%\image_stubs" /I "%PROTON_SHARED%" /Fe"%UNIT_DIR%\image_safety.exe" /Fo"%UNIT_DIR%\image_safety_obj\\" "%PROTON_TESTS%\image_safety.cpp" "%PROTON_SHARED%\Irrlicht\source\Irrlicht\jpeglib\*.c" > "%UNIT_DIR%\image_safety_build.txt" 2>&1
	if errorlevel 1 (
		call :record image_safety FAIL "build failed, see testruns\unit\image_safety_build.txt"
	) else (
		"%UNIT_DIR%\image_safety.exe" > "%UNIT_DIR%\image_safety.txt" 2>&1
		if errorlevel 1 (call :record image_safety FAIL "see testruns\unit\image_safety.txt") else (call :record image_safety PASS "")
	)
) else (
	call :record image_safety FAIL "MSVC not found at %VCVARS%"
)

REM ---- unit: html5_loader ----
where node >nul 2>&1
if errorlevel 1 (
	call :record html5_loader SKIP "node not installed"
) else (
	node "%RTDINK%\tests\html5_loader.cjs" > "%UNIT_DIR%\html5_loader.txt" 2>&1
	if errorlevel 1 (call :record html5_loader FAIL "see testruns\unit\html5_loader.txt") else (call :record html5_loader PASS "")
)

REM ---- smoke tests (they print their own results) ----
set NO_PAUSE=1
if "%RUN_WIN%"=="1" (
	echo.
	echo ==== Windows smoke test ====
	call "%SCRIPT_DIR%TestWindows.bat"
	if errorlevel 1 (call :record windows_autotest FAIL "see testruns\windows\autotest_results.txt") else (call :record windows_autotest PASS "")
) else (
	call :record windows_autotest SKIP "nowin"
)
if "%RUN_WIN%"=="1" (
	echo.
	echo ==== Windows menu layout test ====
	call "%SCRIPT_DIR%TestMenus.bat"
	if errorlevel 1 (call :record windows_menus FAIL "see testruns\menus") else (call :record windows_menus PASS "look at the pictures in testruns\menus after changing a menu")
) else (
	call :record windows_menus SKIP "nowin"
)
if "%RUN_MAC%"=="1" (
	echo.
	echo ==== Mac smoke test ====
	call "%SCRIPT_DIR%TestMac.bat"
	if errorlevel 1 (call :record mac_autotest FAIL "see testruns\mac\autotest_results.txt") else (call :record mac_autotest PASS "")
) else (
	call :record mac_autotest SKIP "pass mac or all to run"
)
if "%RUN_LINUX%"=="1" (
	echo.
	echo ==== Linux smoke test ====
	call "%SCRIPT_DIR%TestLinux.bat"
	if errorlevel 1 (call :record linux_autotest FAIL "see testruns\linux\autotest_results.txt") else (call :record linux_autotest PASS "")
) else (
	call :record linux_autotest SKIP "pass linux or all to run"
)
if "%RUN_HTML5%"=="1" (
	echo.
	echo ==== HTML5 smoke test ====
	call "%SCRIPT_DIR%TestHTML5.bat"
	if errorlevel 1 (call :record html5_autotest FAIL "see testruns\html5\autotest_results.txt") else (call :record html5_autotest PASS "")
) else (
	call :record html5_autotest SKIP "pass html5 or all to run"
)
if "%RUN_IOS%"=="1" (
	echo.
	echo ==== iOS simulator smoke test ====
	call "%SCRIPT_DIR%TestIOS.bat"
	if errorlevel 1 (call :record ios_autotest FAIL "see testruns\ios\autotest_results.txt") else (call :record ios_autotest PASS "")
) else (
	call :record ios_autotest SKIP "pass ios or all to run"
)

echo.
echo ==== TestAll summary ====
type "%SUMMARY%"
echo.
if "%FAILED%"=="0" (
	echo TESTALL: PASS
	>> "%SUMMARY%" echo TESTALL: PASS
	exit /b 0
)
echo TESTALL: FAIL
>> "%SUMMARY%" echo TESTALL: FAIL
exit /b 1

REM ---- :record name verdict "detail" ----
:record
set "LINE=%~2  %~1"
if not "%~3"=="" set "LINE=!LINE!  (%~3)"
>> "%SUMMARY%" echo !LINE!
echo [%~2] %~1 %~3
if /i "%~2"=="FAIL" set FAILED=1
exit /b 0
