@echo off
setlocal
set "PYTHON="
rem the store python.exe does not run
py -3 -c "" >nul 2>nul
if not errorlevel 1 set "PYTHON=py -3"
if defined PYTHON goto run
python -c "" >nul 2>nul
if not errorlevel 1 set "PYTHON=python"
if defined PYTHON goto run
echo meelemod: Python is missing. Install it from https://www.python.org/downloads
echo and run setup.bat again.
pause
exit /b 1

:run
%PYTHON% "%~dp0setup\setup.py" %*
if not errorlevel 1 exit /b 0
pause
exit /b 1
