@echo off
rem finds python and runs the installer, see setup\setup.py --help
setlocal
set "PYTHON="
rem windows ships a python.exe that only opens the store, so each one has to run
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
