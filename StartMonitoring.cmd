@echo off
setlocal
where py >nul 2>&1
if not errorlevel 1 (
    py -3 -c "import sys; sys.exit(0 if sys.version_info >= (3, 10) else 1)" >nul 2>&1
    if not errorlevel 1 (
        py -3 "%~dp0tools\run_monitor.py" %*
        goto result
    )
)
for /f "delims=" %%P in ('where python.exe 2^>nul') do (
    if /I not "%%~dpP"=="%LOCALAPPDATA%\Microsoft\WindowsApps\" (
        "%%P" -c "import sys; sys.exit(0 if sys.version_info >= (3, 10) else 1)" >nul 2>&1
        if not errorlevel 1 (
            "%%P" "%~dp0tools\run_monitor.py" %*
            goto result
        )
    )
)
echo [Monitor] Python 3.10 or newer was not found.
echo [Monitor] Install Python with the Python launcher or add python.exe to PATH.
echo [Monitor] Then run StartMonitoring.cmd again. No packages are required.
pause
exit /b 1

:result
set "monitorExit=%errorlevel%"
if not "%monitorExit%"=="0" pause
exit /b %monitorExit%
