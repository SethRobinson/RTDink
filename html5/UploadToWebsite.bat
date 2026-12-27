@echo off
setlocal DisableDelayedExpansion
cd /d "%~dp0" || exit /b 1

REM Upload only the build artifacts; keep website-owned PWA files intact.
for %%F in (RTDink.data RTDink.html RTDink.js RTDink.wasm DinkFileTransfer.js WebLoaderData\logo.png WebLoaderData\progressLogo.Dark.png WebLoaderData\progressLogo.Light.png WebLoaderData\RTLoader.js) do (
    if not exist "%%F" (
        echo Missing build artifact: %%F
        exit /b 1
    )
)
copy /Y RTDink.html index.html >nul
if errorlevel 1 exit /b 1

REM script\UploadRelease.ps1 stages and checks the files, backs up the live ones and swaps them in
REM in this order: the cache-busted pages come last. Other files in the folder are left alone.
REM Use "nobrowser htmlonly" after regenerating HTML without a WASM rebuild.
REM UPLOAD_DRYRUN=1 shows what would happen and sends nothing.
set UPLOAD_FILES=DinkFileTransfer.js,RTDink.html,index.html
if /i not "%~2"=="htmlonly" set UPLOAD_FILES=RTDink.data,RTDink.js,RTDink.wasm,WebLoaderData/logo.png,WebLoaderData/progressLogo.Dark.png,WebLoaderData/progressLogo.Light.png,WebLoaderData/RTLoader.js,%UPLOAD_FILES%
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0..\script\UploadRelease.ps1" -LocalDir "%~dp0." -Files "%UPLOAD_FILES%" -RemoteDir www/web/dink -PublicUrl https://www.rtsoft.com/web/dink
if not "%errorlevel%"=="0" exit /b 1
if defined UPLOAD_DRYRUN exit /b 0

REM Automation can upload without opening a visible browser.
if /i not "%~1"=="nobrowser" start https://www.rtsoft.com/web/dink/
exit /b 0
