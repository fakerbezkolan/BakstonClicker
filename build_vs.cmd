@echo off
setlocal
cd /d "%~dp0"
if not exist "exe" mkdir "exe"

where cl >nul 2>nul
if not errorlevel 1 goto build

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto try_mingw

for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
    set "VSINSTALL=%%i"
)

if defined VSINSTALL if exist "%VSINSTALL%\VC\Auxiliary\Build\vcvars64.bat" (
    echo Znaleziono Visual Studio: %VSINSTALL%
    call "%VSINSTALL%\VC\Auxiliary\Build\vcvars64.bat" >nul
    goto build
)

:try_mingw
where g++ >nul 2>nul
if not errorlevel 1 goto build

echo Nie znaleziono kompilatora C++ z Visual Studio (Desktop development with C++) ani MinGW w PATH.
echo Otworz BakstonClicker.sln w Visual Studio albo uruchom build.cmd z x64 Native Tools Command Prompt.
pause
exit /b 1

:build
call source\build.cmd
if errorlevel 1 (
    echo Kompilacja nie powiodla sie.
    pause
    exit /b 1
)
move /Y BakstonClicker.exe exe\BakstonClicker.exe >nul
echo.
echo Gotowe! Skompilowany plik: exe\BakstonClicker.exe
pause
exit /b 0
