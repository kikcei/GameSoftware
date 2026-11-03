@echo off
python "%~dp0tools\run_monitor.py" %*
if errorlevel 1 pause
