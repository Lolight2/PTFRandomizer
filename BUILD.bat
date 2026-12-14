@echo off
setlocal EnableExtensions
cd /d "%~dp0"

set "IMAGE=pspdev/pspdev:latest"

echo === PTFRandomizer 1.8 PSP build ===
echo Docker image: %IMAGE%
echo Project: %CD%
echo.

where docker >nul 2>nul
if errorlevel 1 (
    echo ERROR: docker.exe was not found in PATH.
    pause
    exit /b 1
)

docker version >nul 2>nul
if errorlevel 1 (
    echo ERROR: Docker Desktop is not running or Docker is unavailable.
    pause
    exit /b 1
)

if not exist dist mkdir dist

echo Building with PSPSDK...
docker run --rm -v "%CD%:/build" -w /build %IMAGE% make clean dist
if errorlevel 1 (
    echo.
    echo BUILD FAILED.
    echo Copy the compiler/linker output and send it back to ChatGPT.
    pause
    exit /b 1
)

echo.
echo BUILD SUCCEEDED.
echo PRX: %CD%\dist\PTFRandomizer.prx
echo Config: %CD%\dist\PTFRandomizer.ini
echo.
pause
