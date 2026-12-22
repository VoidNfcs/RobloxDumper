@echo off
cd /d "%~dp0"

if exist "VoidnfcRobloxDumper.exe" (
    VoidnfcRobloxDumper.exe
) else if exist "cmake-build-release\VoidnfcRobloxDumper\Release\VoidnfcRobloxDumper.exe" (
    cmake-build-release\VoidnfcRobloxDumper\Release\VoidnfcRobloxDumper.exe
) else if exist "cmake-build-release\VoidnfcRobloxDumper\VoidnfcRobloxDumper.exe" (
    cmake-build-release\VoidnfcRobloxDumper\VoidnfcRobloxDumper.exe
) else if exist "cmake-build-debug\VoidnfcRobloxDumper\Debug\VoidnfcRobloxDumper.exe" (
    cmake-build-debug\VoidnfcRobloxDumper\Debug\VoidnfcRobloxDumper.exe
) else if exist "cmake-build-debug\VoidnfcRobloxDumper\VoidnfcRobloxDumper.exe" (
    cmake-build-debug\VoidnfcRobloxDumper\VoidnfcRobloxDumper.exe
) else (
    echo VoidnfcRobloxDumper.exe not found. Build it first with:
    echo   cmake -S . -B cmake-build-release -G "Visual Studio 18 2026" -A x64
    echo   cmake --build cmake-build-release --config Release
)

pause
