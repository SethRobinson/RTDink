REM Usage: BuildAndPackageWindows.bat [nosign]
REM   nosign  only makes an unsigned installer to test with TestInstallWindows.bat, as
REM           builds\installtest\DinkSmallwoodHDInstaller-unsigned.exe. The release
REM           installer and builds\win are left alone.
set C_NOSIGN=
if /i "%~1"=="nosign" set C_NOSIGN=1

REM ** Make sure american code page is used, otherwise the %DATE environmental var might be wrong
CHCP 437
echo "Make sure you already built "Release GL" x64 before running this, it's just going to use the exe it finds!

REM first clean out any bogus files
cd ..\
cd media
set NO_PAUSE=1
:call update_media.bat
cd ..



cd script

:setup for VS 2026 (v18)
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\"vcvars32.bat

set C_TARGET_EXE=..\bin\dink.exe

REM erase it so we know it got built right
del %C_TARGET_EXE% > NUL 2>NUL

copy "..\bin\winRTDink_Release GL.exe" %C_TARGET_EXE%

if not exist %C_TARGET_EXE% (
    echo.
    echo ****************************************************
    echo ERROR: Failed to create %C_TARGET_EXE%
    echo Make sure you have built "Release GL" x64 first!
    echo Expected source: ..\bin\winRTDink_Release GL.exe
    echo ****************************************************
    echo.
    pause
    exit /b 1
)

set CL=/DRT_SCRIPT_BUILD
:This would need to be "Release GL|x64" for the 64 bit build.  But I don't think we really need to do one yet


:disabling this build stuff for now because I'm too lazy to set it up for vs2022

:for full rebuild
:devenv ..\windows_vs2017\iphoneRTDink.sln /rebuild "Release GL|Win32" 

:for no rebuild
:devenv ..\windows_vs2017\iphoneRTDink.sln /build "Release GL|Win32" 

if defined C_NOSIGN goto :exe_signed

:Sign it with the RTsoft cert (optional)

echo "Waiting 5 seconds "
timeout 5

REM The EV signing token lives in BRAIN: Sign-OnBrain.ps1 copies the file there over ssh, runs
REM sign.bat on it, verifies the timestamped signature and copies it back (Dec 2026)
call :SignOnBrain %C_TARGET_EXE%
if errorlevel 1 (
    echo.
    echo ****************************************************
    echo ERROR: Signing %C_TARGET_EXE% failed!
    echo ****************************************************
    echo.
    %RT_PROTON_UTIL%\beeper.exe /p
    pause
    exit /b 1
)

:exe_signed
REM Saved games in bin\dink stay where they are: dink.nsi skips them, and the portable tree
REM below gets them removed from its own copy (this used to delete them from bin\dink)

REM make the windows installer part
SET C_FILENAME=DinkSmallwoodHDInstaller.exe
if defined C_NOSIGN SET C_FILENAME=builds\installtest\DinkSmallwoodHDInstaller-unsigned.exe
if defined C_NOSIGN if not exist "%~dp0builds\installtest" mkdir "%~dp0builds\installtest"
del %C_FILENAME% > NUL 2>NUL

REM get version information from the source code
echo Grabbing version # information from source code.

%RT_PROTON_UTIL%\ctoenv.exe ..\source\App.cpp "m_version = " C_VERSION /r
if errorlevel 1 %RT_PROTON_UTIL%\beeper.exe /p
call setenv.bat
del setenv.bat

%RT_PROTON_UTIL%\ctoenv.exe ..\source\App.cpp "m_versionString = \"" C_TEXT_VERSION_TEMP
if errorlevel 1  %RT_PROTON_UTIL%\beeper.exe /p
call setenv.bat
del setenv.bat
SET C_TEXT_VERSION=%C_TEXT_VERSION_TEMP%
REM done with temp var, kill it
SET C_TEXT_VERSION_TEMP=
echo Building installer: %C_FILENAME% %C_TEXT_VERSION%

cd win_installer
..\..\..\..\util\NSIS\makensis.exe dink.nsi
if errorlevel 1 (
    echo.
    echo ****************************************************
    echo ERROR: Building %C_FILENAME% failed!
    echo ****************************************************
    echo.
    %RT_PROTON_UTIL%\beeper.exe /p
    pause
    exit /b 1
)

cd ..
if defined C_NOSIGN (
    echo Made %~dp0%C_FILENAME%, NOT signed, only for testing.
    exit /b 0
)
set d_fname=%C_FILENAME%

echo "Waiting 5 seconds because NSIS does something and ruins the signing if I don't"
timeout 5

call :SignOnBrain %C_FILENAME%
if errorlevel 1 (
    echo.
    echo ****************************************************
    echo ERROR: Signing %C_FILENAME% failed!
    echo ****************************************************
    echo.
    %RT_PROTON_UTIL%\beeper.exe /p
    pause
    exit /b 1
)

:call FTPToSiteWin.bat
REM (we're already in the script dir here)

:testy
:Um, great.  But now let's put all the stuff in a standalone directory so other methods can package it easier
mkdir builds
rmdir /S /Q builds\win
mkdir builds\win
cd builds\win

  copy "..\..\..\bin\dink.exe" .
  REM dink.pdb is optional, it's like 11 MB but it allows auto logged crash stacks to contain useful info
  copy "..\..\..\bin\dink.pdb" .
  REM same readme.txt the NSIS installer ships (repo root only has README.md)
  copy "..\..\win_installer\readme.txt" .
  copy "..\..\..\bin\fmod.dll" .
  copy "..\..\..\bin\version_history.txt" .
  
  
   copy "..\..\..\bin\zlibwapi.dll" .
   REM libcurl-x64.dll has its TLS library (LibreSSL) linked in, so there are no OpenSSL DLLs to ship
   copy "..\..\..\bin\libcurl-x64.dll" .
   copy "..\..\..\bin\LICENSE.libcurl.txt" .
   copy "..\..\..\bin\curl-ca-bundle.crt" .
  
 mkdir audio
 xcopy /r /E ..\..\..\bin\audio audio

 mkdir dink
 xcopy /r /E "..\..\..\bin\dink" dink
 REM not the saved games of whoever builds this
 del "%~dp0builds\win\dink\save*.dat" "%~dp0builds\win\dink\autosave*.dat" "%~dp0builds\win\dink\quicksave.dat" "%~dp0builds\win\dink\continue_state.dat*" > NUL 2>NUL

 mkdir interface
 xcopy /r /E "..\..\..\bin\interface" interface

 mkdir dmods
  
copy "..\..\..\bin\dmods\info.txt" dmods

pause

goto :eof

:SignOnBrain
powershell -NoProfile -ExecutionPolicy Bypass -File "%RT_PROJECTS%\Signing\Sign-OnBrain.ps1" -File "%~1" -Description "Dink Smallwood HD" -Url https://www.rtsoft.com
exit /b %errorlevel%
