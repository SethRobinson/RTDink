@echo off
setlocal
REM Uploads both flatpak bundles (made by BuildFlatpak.bat) to rtsoft.com/dink/
REM UploadRelease.ps1 checks the file, keeps the old one as a backup and verifies the result.
REM TestInstallLinux.bat x86_64 and aarch64 must have passed with these very files.
REM Honors NO_PAUSE=1 and UPLOAD_DRYRUN=1 (shows what would happen, sends nothing).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0UploadRelease.ps1" -LocalDir "%~dp0." -Files "DinkSmallwoodHD-x86_64.flatpak,DinkSmallwoodHD-aarch64.flatpak" -RemoteDir www/dink -PublicUrl https://www.rtsoft.com/dink -InstallTests "install-linux-x86_64,install-linux-aarch64"
set RESULT=%errorlevel%
if not "%RESULT%"=="0" set RESULT=1
if not defined NO_PAUSE pause
exit /b %RESULT%
