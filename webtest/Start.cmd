@echo off
rem SPDX-License-Identifier: AGPL-3.0-only
setlocal
rem Use only existing interpreters with either Windows Python launcher.
set "PYTHON_MANAGER_AUTOMATIC_INSTALL=false"
set "PYLAUNCHER_ALLOW_INSTALL="
title PicoKeys WebAuthn-Test
py -3 -I -B -c "import sys; sys.exit(sys.version_info < (3, 11))" >nul 2>&1
if not errorlevel 1 (
    py -3 -I -B "%~dp0server.py" %*
    goto done
)
python -I -B -c "import sys; sys.exit(sys.version_info < (3, 11))" >nul 2>&1
if not errorlevel 1 (
    python -I -B "%~dp0server.py" %*
    goto done
)
echo Fuer den lokalen Webtest wird Python 3.11 oder neuer benoetigt.
pause
exit /b 1

:done
if errorlevel 1 (
    pause
    exit /b 1
)
exit /b 0
