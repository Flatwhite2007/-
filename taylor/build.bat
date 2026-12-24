@echo off
setlocal
cd /d "%~dp0"

set "VS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
)
if not defined VS if exist "D:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" set "VS=D:\Program Files\Microsoft Visual Studio\18\Community"
if not defined VS if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" set "VS=%ProgramFiles%\Microsoft Visual Studio\2022\Community"

if not defined VS (
    echo [ERROR] Visual Studio C++ build tools were not found.
    echo         Install "Desktop development with C++" / MSVC + Windows SDK,
    echo         or edit the VS path in build.bat.
    exit /b 1
)

call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1

if not exist build mkdir build

echo Building Taylor Visualizer...
cl /nologo /O2 /W3 /std:c11 /utf-8 ^
   /Fo:build\ /Fd:build\taylor.pdb ^
   taylor.c /Fe:taylor.exe ^
   /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib dwmapi.lib

if errorlevel 1 (
    echo [ERROR] Build failed.
    exit /b 1
)

echo.
echo Build succeeded: taylor.exe
echo Run: run.bat
exit /b 0
