@echo off
setlocal
REM Publishes script\versions.php, which makes installed games offer the update. Run it LAST: it
REM refuses unless the installer, DMG and flatpaks on the server are the ones in this folder.
REM UploadRelease.ps1 checks the file, keeps the old one as a backup and verifies the result.
REM Honors NO_PAUSE=1 and UPLOAD_DRYRUN=1 (shows what would happen, sends nothing).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0UploadRelease.ps1" -LocalDir "%~dp0." -Files "versions.php" -RemoteDir www/dink -PublicUrl https://www.rtsoft.com/dink -RequireLive "DinkSmallwoodHDInstaller.exe,DinkSmallwoodHD.dmg,DinkSmallwoodHD-x86_64.flatpak,DinkSmallwoodHD-aarch64.flatpak"
set RESULT=%errorlevel%
if not "%RESULT%"=="0" set RESULT=1
if not defined NO_PAUSE pause
exit /b %RESULT%
