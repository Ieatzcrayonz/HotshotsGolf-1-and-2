@echo off
rem Builds HotshotsGolf.exe into the folder given (default: this one).
rem Run from a Visual Studio x64 developer prompt.
setlocal
set OUT=%~1
if "%OUT%"=="" set OUT=.
pushd "%~dp0"
rc /nologo /fo "%TEMP%\hotshots.res" launcher.rc || exit /b 1
cl /nologo /std:c++20 /O2 /MT /W4 /EHsc /DUNICODE /D_UNICODE launcher.cpp "%TEMP%\hotshots.res" /Fo"%TEMP%\\" /Fe"%OUT%\HotshotsGolf.exe" /link /SUBSYSTEM:WINDOWS /MANIFEST:NO user32.lib gdi32.lib gdiplus.lib ole32.lib || exit /b 1
popd
