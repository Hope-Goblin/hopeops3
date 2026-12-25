@echo off
rem Black Ops III for the Switch 2, from your own disc, with Docker Desktop.
rem   build.bat "C:\path\to\disc.iso" "C:\path\to\4156091D"
rem     1: the disc's image, or a folder with its files (default.xex, default_zm.xex)
rem     2: the console's Content\0000000000000000\4156091D (title update 8, Compatibility Packs 1 and 2)
rem   set COPY_GAME=0   first: only the programs, without copying the game's files (several GB)
rem   set JOBS=1        first: less memory
setlocal
cd /d "%~dp0"
if "%~2"=="" (echo Usage: build.bat "disc.iso or folder" "4156091D folder" & exit /b 1)
if not exist "%~1" (echo Not there: "%~1" & exit /b 1)
if not exist "%~2\" (echo Not a folder: "%~2" & exit /b 1)
if "%JOBS%"=="" set JOBS=2
if "%COPY_GAME%"=="" set COPY_GAME=1
if exist "%~1\" (
  set "GAMEMOUNT=%~f1:/game:ro"
  set "GAMEPATH=/game"
) else (
  set "GAMEMOUNT=%~f1:/disc.iso:ro"
  set "GAMEPATH=/disc.iso"
)
docker info >nul 2>&1 || (echo Start Docker Desktop first. & exit /b 1)
echo === Toolchain (the first time is slow)
docker build -t hopeops3 . || exit /b 1
if not exist out mkdir out
echo === Port (run build.bat again to go on after an error)
docker run --rm -e JOBS=%JOBS% -e COPY_GAME=%COPY_GAME% -e "PROJECT_URL=%PROJECT_URL%" -e "GAME=%GAMEPATH%" -e DLC=/dlc -v hopeops3-work:/port -v "%GAMEMOUNT%" -v "%~f2:/dlc:ro" -v "%cd%:/source:ro" -v "%cd%\out:/result" hopeops3 bash /source/switch/container.sh || exit /b 1
echo.
echo Done. Copy the two folders in "%cd%\out\sd" ("switch" and "bo3-game") to the root of the SD card.
echo Then paste your disc image and your 4156091D folder into "bo3-game" on the card.
