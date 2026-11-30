@echo off
rem Builds the PSP version (build-psp\EBOOT.PBP) inside the pspdev SDK
rem container. Needs Docker Desktop. The image is pinned by digest so the
rem toolchain and its raylib port stay exactly the ones this was tested with.
setlocal
cd /d "%~dp0"

set "PSPDEV_IMAGE=pspdev/pspdev:latest@sha256:ee385df3aa783189d5a033af5eb1d4a9cdd93718fb8bf652ec7bb48e54038a8b"

where docker >nul 2>nul
if errorlevel 1 (
  echo Docker is required: https://www.docker.com/products/docker-desktop/
  exit /b 1
)

docker run --rm -v "%cd%:/src" -w /src %PSPDEV_IMAGE% sh -c "psp-cmake -S . -B build-psp -DCMAKE_BUILD_TYPE=Release && cmake --build build-psp"
if errorlevel 1 exit /b 1

echo.
echo Built build-psp\EBOOT.PBP
echo Copy it to the memory stick as PSP\GAME\WitchShooter\EBOOT.PBP
