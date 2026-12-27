@echo off
setlocal
REM Uploads the signed installer (made by BuildAndPackageWindows.bat) to rtsoft.com/dink/
REM UploadRelease.ps1 checks the file, keeps the old one as a backup and verifies the result.
REM TestInstallWindows.bat must have passed with this very file.
REM Honors NO_PAUSE=1 and UPLOAD_DRYRUN=1 (shows what would happen, sends nothing).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0UploadRelease.ps1" -LocalDir "%~dp0." -Files "DinkSmallwoodHDInstaller.exe" -RemoteDir www/dink -PublicUrl https://www.rtsoft.com/dink -RequireSignature -InstallTests install-windows
set RESULT=%errorlevel%
if not "%RESULT%"=="0" set RESULT=1
if not defined NO_PAUSE pause
exit /b %RESULT%
