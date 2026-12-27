@echo off
setlocal
REM ============================================================
REM  Dink Smallwood HD - install test for the Android release APK
REM
REM  Installs AndroidGradle\app\build\outputs\apk\release\app-release.apk
REM  (gradlew assembleRelease) on the attached device or emulator,
REM  runs it (smoke test, a DMOD install, a restart that plays and
REM  saves that DMOD), updates it, uninstalls it and checks what is
REM  left. See the top of TestInstallAndroid.ps1, options go there
REM  (-Serial, -Apk, -TimeoutSec).
REM
REM  Refuses a real device that already has Dink HD on it.
REM  Needs ANDROID_HOME, and JAVA_HOME (or java on the PATH).
REM  Results: script\testruns\install-android\install_results.txt
REM  Honors NO_PAUSE=1.  Exits 0 on pass, 1 on fail.
REM ============================================================

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0TestInstallAndroid.ps1" %*
set RESULT=%ERRORLEVEL%
if not "%RESULT%"=="0" set RESULT=1
if "%RESULT%"=="0" (echo ANDROID INSTALL TEST: PASS) else (echo ANDROID INSTALL TEST: FAIL)
if not defined NO_PAUSE pause
exit /b %RESULT%
