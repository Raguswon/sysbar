@echo off
rem Builds sysbar.exe. Needs GCC, see README.md
setlocal
if not defined CXX set CXX=g++
if not defined WINDRES set WINDRES=windres
set RES=%TEMP%\sysbar-res.o
cd /d "%~dp0src" || exit /b 1
"%WINDRES%" app.rc -O coff -o "%RES%" || exit /b 1
set SRC=base.cpp boot.cpp clean.cpp main.cpp panel.cpp pref.cpp sense.cpp strip.cpp tray.cpp ui.cpp
set LIBS=-ld2d1 -ldwrite -lwindowscodecs -ldwmapi -liphlpapi -lpsapi -lole32 -loleaut32 -luuid -lgdi32 -lmsimg32 -ladvapi32 -lshell32 -lwtsapi32 -luser32
"%CXX%" -std=c++17 -Os -ffunction-sections -fdata-sections -static -s -mwindows -Wl,--gc-sections %SRC% "%RES%" -o ..\sysbar.exe %LIBS%
set BAD=%ERRORLEVEL%
del "%RES%" 2>nul
if %BAD%==0 echo OK: sysbar.exe
exit /b %BAD%
