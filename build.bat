@echo off
setlocal
cd /d "%~dp0"

echo [Cider Terminal Lyrics v1.1.0] Configuring Release build...
where cmake >nul 2>nul
if errorlevel 1 (
    echo ERROR: CMake was not found in PATH.
    echo Install CMake and make sure it is available in PATH.
    exit /b 1
)

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 exit /b 1

echo [Cider Terminal Lyrics v1.1.0] Clean rebuild...
cmake --build build --config Release --clean-first
if errorlevel 1 exit /b 1

echo.
if exist "build\Release\cider-lyrics.exe" (
    echo Build complete: %CD%\build\Release\cider-lyrics.exe
    echo Run with: build\Release\cider-lyrics.exe
) else if exist "build\cider-lyrics.exe" (
    echo Build complete: %CD%\build\cider-lyrics.exe
    echo Run with: build\cider-lyrics.exe
) else (
    echo ERROR: The build finished but cider-lyrics.exe was not found.
    exit /b 1
)
exit /b 0
