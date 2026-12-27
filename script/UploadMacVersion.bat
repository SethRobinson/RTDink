@echo off
setlocal
REM Uploads the DMG (made by BuildMac.bat, use the full notarized build) to rtsoft.com/dink/
REM UploadRelease.ps1 checks the file, keeps the old one as a backup and verifies the result.
REM TestInstallMac.bat must have passed with this very file.
REM Honors NO_PAUSE=1 and UPLOAD_DRYRUN=1 (shows what would happen, sends nothing).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0UploadRelease.ps1" -LocalDir "%~dp0." -Files "DinkSmallwoodHD.dmg" -RemoteDir www/dink -PublicUrl https://www.rtsoft.com/dink -InstallTests install-mac
set RESULT=%errorlevel%
if not "%RESULT%"=="0" set RESULT=1
if not defined NO_PAUSE pause
exit /b %RESULT%
