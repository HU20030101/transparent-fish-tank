@echo off
chcp 936 >nul
cd /d "%~dp0"
where pythonw >nul 2>&1
if %errorlevel%==0 (
    start "" pythonw "%~dp0simulator.py"
) else (
    python "%~dp0simulator.py"
    pause
)
