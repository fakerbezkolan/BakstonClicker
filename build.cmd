@echo off
setlocal
cd /d "%~dp0"
where cl >nul 2>nul
if not errorlevel 1 goto msvc
where g++ >nul 2>nul
if not errorlevel 1 goto mingw
echo Open the x64 Native Tools Command Prompt for Visual Studio 2022 or newer,
echo or install MinGW-w64 UCRT64 / MSYS2 and put g++ and windres on PATH.
exit /b 1
:msvc
rc /nologo /fo resources.res resources.rc
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE /DNOMINMAX main.cpp resources.res /Fe:..\BakstonClicker.exe /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib gdiplus.lib shell32.lib shlwapi.lib ole32.lib advapi32.lib comctl32.lib comdlg32.lib
if errorlevel 1 exit /b 1
del /q main.obj resources.res 2>nul
echo Built ..\BakstonClicker.exe (static runtime, no additional DLLs).
exit /b 0
:mingw
windres resources.rc -O coff -o resources.o
if errorlevel 1 exit /b 1
g++ -std=c++17 -O2 -Wall -Wextra -Wno-misleading-indentation -municode -mwindows -s -static -static-libgcc -static-libstdc++ main.cpp resources.o -o ..\BakstonClicker.exe -lgdiplus -lcomctl32 -lcomdlg32 -lshell32 -lshlwapi -lole32 -ladvapi32 -lgdi32 -luser32
if errorlevel 1 exit /b 1
del /q resources.o 2>nul
echo Built ..\BakstonClicker.exe (static runtime, no additional DLLs).
exit /b 0
