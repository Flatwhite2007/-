@echo off
cd /d "%~dp0"
if not exist taylor.exe (
    echo taylor.exe not found, building first...
    call build.bat
    if errorlevel 1 exit /b 1
)
start "" taylor.exe
