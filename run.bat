@echo off
cd /d "%~dp0"
.venv\Scripts\python.exe tools\mod.py build install run
if errorlevel 1 pause
