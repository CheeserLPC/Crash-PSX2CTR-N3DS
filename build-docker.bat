@echo off
setlocal EnableDelayedExpansion
cd /d "%~dp0"

echo ============================================================
echo  Crash Bandicoot (New 3DS) - Easy Docker Builder
echo ============================================================
echo.

where docker >nul 2>nul
if errorlevel 1 (
    echo [ERROR] Docker Desktop was not found!
    echo.
    echo 1. Download and install Docker Desktop from:
    echo    https://www.docker.com/products/docker-desktop/
    echo 2. Open Docker Desktop and wait until it finishes starting up.
    echo 3. Double-click build-docker.bat again.
    echo.
    pause
    exit /b 1
)

docker info >nul 2>nul
if errorlevel 1 (
    echo [ERROR] Docker Desktop is installed, but it is NOT running!
    echo.
    echo Please open Docker Desktop from your Start Menu, wait until
    echo the bottom-left says "Engine running", then run this again.
    echo.
    pause
    exit /b 1
)

if not exist "discs" mkdir "discs"

if "%~1"=="" (
    set "FOUND_DISC=0"
    if exist "discs\*.bin" set "FOUND_DISC=1"
    if exist "discs\*.iso" set "FOUND_DISC=1"
    if exist "*.bin" set "FOUND_DISC=1"
    if exist "*.iso" set "FOUND_DISC=1"
    if "!FOUND_DISC!"=="0" (
        echo [ACTION NEEDED] No Crash Bandicoot ^(.bin^) disc file found!
        echo.
        echo Please put your Crash Bandicoot ^(USA, SCUS-94900^) .bin file
        echo inside this folder:
        echo   %CD%\discs\
        echo.
        echo ^(If your file is a .zip or .7z, extract it first so the .bin
        echo  file is directly inside the "discs" folder.^)
        echo.
        echo Once your .bin file is in "discs", double-click build-docker.bat again!
        echo.
        pause
        exit /b 1
    )
)

echo [1/2] Preparing Docker builder ^(first run takes a few minutes to download^)...
docker build -t crash-psx2ctr-builder .
if errorlevel 1 (
    echo.
    echo [ERROR] Docker image build failed. Make sure Docker Desktop is running
    echo and you have an internet connection.
    pause
    exit /b 1
)

echo.
echo [2/2] Building Crash Bandicoot for New 3DS...
docker run --rm -v "%CD%:/work" crash-psx2ctr-builder --fetch-runner %*
set "RC=%ERRORLEVEL%"
if not "%RC%"=="0" (
    echo.
    echo [ERROR] Build failed with exit code %RC%.
    echo Check the messages above for details.
    pause
    exit /b %RC%
)

echo.
echo ============================================================
echo  BUILD SUCCEEDED!
echo ============================================================
echo Your built files are in:
echo   %CD%\build-3ds\sdmc\
echo.
echo Would you like to copy everything to your New 3DS SD card now?
echo Plug your 3DS SD card into your PC, check its drive letter in
echo File Explorer ^(for example: E^), and type it below.
echo.
set "SD_DRIVE="
set /p "SD_DRIVE=SD card drive letter (e.g. E), or press Enter to skip: "
if "%SD_DRIVE%"=="" goto :manual_steps

set "SD_DRIVE=%SD_DRIVE:~0,1%"
if not exist "%SD_DRIVE%:\" (
    echo.
    echo [WARN] Drive %SD_DRIVE%:\ was not found. Skipping SD copy.
    goto :manual_steps
)

echo.
echo Copying built files to %SD_DRIVE%:\ ...
xcopy /E /I /Y "build-3ds\sdmc\*" "%SD_DRIVE%:\" >nul
if errorlevel 1 (
    echo [WARN] Could not copy files to %SD_DRIVE%:\. You can copy them manually.
    goto :manual_steps
)

if not exist "%SD_DRIVE%:\psx2ctr\crash\disc1.bin" (
    set "SRC_BIN="
    for %%F in ("discs\*.bin") do if not defined SRC_BIN set "SRC_BIN=%%~fF"
    if not defined SRC_BIN for %%F in ("*.bin") do if not defined SRC_BIN set "SRC_BIN=%%~fF"
    if defined SRC_BIN (
        echo Copying Crash disc image as %SD_DRIVE%:\psx2ctr\crash\disc1.bin ^(this may take a minute^)...
        copy /Y "!SRC_BIN!" "%SD_DRIVE%:\psx2ctr\crash\disc1.bin" >nul
    )
)

echo.
echo ============================================================
echo  ALL DONE! NEXT STEPS ON YOUR NEW 3DS:
echo ============================================================
echo  1. Put the SD card back into your New 3DS / New 2DS XL.
echo  2. Open FBI -^> SD -^> cias -^> PSX2CTR_runner.cia
echo     and choose "Install and delete CIA".
echo  3. Return to the HOME Menu and launch PSX2CTR!
echo ============================================================
echo.
pause
exit /b 0

:manual_steps
echo.
echo To copy to your 3DS SD card manually:
echo  1. Copy everything inside "%CD%\build-3ds\sdmc\"
echo     to the root of your 3DS SD card ^(merge folders if asked^).
echo  2. Copy your Crash .bin file to your SD card at:
echo     psx2ctr\crash\disc1.bin  ^(rename it to disc1.bin^)
echo  3. On your New 3DS, open FBI -^> SD -^> cias -^> PSX2CTR_runner.cia
echo     and choose "Install and delete CIA", then launch PSX2CTR!
echo.
pause
exit /b 0
