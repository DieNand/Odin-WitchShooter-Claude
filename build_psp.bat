@echo off
rem Builds the PSP version inside the pspdev SDK container (needs Docker
rem Desktop): build-psp\EBOOT.PBP, plus the same game as a disc image,
rem build-psp\WitchShooter.iso and .cso, for emulators and front-ends that
rem only list disc images. The images are pinned by digest so the toolchain
rem and its raylib port stay exactly the ones this was tested with.
setlocal
cd /d "%~dp0"

set "PSPDEV_IMAGE=pspdev/pspdev:latest@sha256:ee385df3aa783189d5a033af5eb1d4a9cdd93718fb8bf652ec7bb48e54038a8b"
set "PYTHON_IMAGE=python:3.13-alpine@sha256:9ef1a599f863231c3d91e941389bfdc4a2d6070557243d54df1a4e57015b960e"

where docker >nul 2>nul
if errorlevel 1 (
  echo Docker is required: https://www.docker.com/products/docker-desktop/
  exit /b 1
)

docker run --rm -v "%cd%:/src" -w /src %PSPDEV_IMAGE% sh -c "psp-cmake -S . -B build-psp -DCMAKE_BUILD_TYPE=Release && cmake --build build-psp"
if errorlevel 1 exit /b 1

docker run --rm -v "%cd%:/src" -w /src %PYTHON_IMAGE% python psp/make_cso.py build-psp/witch_shooter.prx psp/ICON0.PNG build-psp/WitchShooter
if errorlevel 1 exit /b 1

echo.
echo Built build-psp\EBOOT.PBP, build-psp\WitchShooter.iso and build-psp\WitchShooter.cso
echo PSP: copy EBOOT.PBP to the memory stick as PSP\GAME\WitchShooter\EBOOT.PBP
echo Emulators: open EBOOT.PBP, WitchShooter.cso or WitchShooter.iso
