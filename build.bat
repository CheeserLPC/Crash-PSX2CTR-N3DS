@echo off
setlocal
python "%~dp0build.py" --fetch-runner %*
if errorlevel 1 (
    echo.
    echo Build failed! Make sure Python 3.10+ and devkitPro (3ds-dev) are installed.
    pause
    exit /b 1
)
echo.
echo Build succeeded!
pause
