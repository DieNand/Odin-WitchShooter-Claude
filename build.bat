@echo off
rem Builds witch_shooter.exe for Windows with CMake + MSVC.
rem Needs Visual Studio 2022 or newer with "Desktop development with C++"
rem (it ships CMake and Ninja). The first build downloads raylib 6.2.
setlocal
cd /d "%~dp0"

where cl >nul 2>nul && goto build
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto novs
set "VSDIR="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR goto novs
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 goto novs

:build
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 exit /b 1
cmake --build build
if errorlevel 1 exit /b 1
copy /y build\witch_shooter.exe witch_shooter.exe >nul
if errorlevel 1 exit /b 1
echo Built witch_shooter.exe
exit /b 0

:novs
echo Visual Studio 2022 or newer with "Desktop development with C++" is required.
exit /b 1
