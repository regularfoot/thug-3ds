@echo off
setlocal
cd /d "%~dp0"
chcp 65001 >nul
if not exist "tools\one_click.py" (
  echo Extract the entire project ZIP before running this file.
  goto failed
)
echo THUG 3DS - build your own copy
echo Docker Desktop must be running. The first run downloads build tools.
if not exist ".installer\tools" mkdir ".installer\tools"
if not exist ".installer\tools\uv.exe" (
  powershell.exe -NoLogo -NoProfile -Command "$ErrorActionPreference='Stop'; $p='.installer/tools/uv.zip'; Invoke-WebRequest -UseBasicParsing 'https://github.com/astral-sh/uv/releases/download/0.13.10/uv-x86_64-pc-windows-msvc.zip' -OutFile $p; if ((Get-FileHash $p -Algorithm SHA256).Hash -ne '297b3881fe1adfb922becc2c1613202abb41dc83ea5ff43d472aa087ca1f8683') { throw 'Download checksum mismatch' }; Expand-Archive -LiteralPath $p -DestinationPath '.installer/tools' -Force"
  if errorlevel 1 goto failed
)
set "UV_CACHE_DIR=%CD%\.installer\uv-cache"
set "UV_PYTHON_INSTALL_DIR=%CD%\.installer\python-runtimes"
set "PYTHONUTF8=1"
if not exist ".installer\python\Scripts\python.exe" ".installer\tools\uv.exe" venv --python 3.13 ".installer\python"
if errorlevel 1 goto failed
".installer\python\Scripts\python.exe" "tools\one_click.py" %*
if errorlevel 1 goto failed
echo.
pause
exit /b 0
:failed
echo.
echo Build stopped. Your original files were not changed.
echo Check the error above.
pause
exit /b 1
