@echo off
setlocal
if not "%~1"=="" goto start_server

set "MFIF_WEB_URL=http://127.0.0.1:8765/"
set "MFIF_WEB_ROOT=%~dp0"
powershell.exe -NoProfile -Command "try { $site = Invoke-RestMethod -Uri ($env:MFIF_WEB_URL + 'api/status') -TimeoutSec 2 -ErrorAction Stop; if ($site.application -eq 'mfif-studio' -and $site.protocol -eq 'cpp-x04-v1' -and $site.package_root.TrimEnd('\') -ieq $env:MFIF_WEB_ROOT.TrimEnd('\')) { exit 0 }; Write-Host 'Port 8765 belongs to a different or outdated server. Close that server or run web.cmd --port 8766.'; exit 2 } catch {} ; exit 1"
if errorlevel 2 exit /b 2
if errorlevel 1 goto start_server

echo MFIF Studio: %MFIF_WEB_URL%
powershell.exe -NoProfile -Command "try { Start-Process -FilePath $env:MFIF_WEB_URL -ErrorAction Stop } catch { exit 1 }"
if not errorlevel 1 exit /b 0
set "MFIF_WEB_BROWSER=%ProgramFiles%\Google\Chrome\Application\chrome.exe"
if not exist "%MFIF_WEB_BROWSER%" set "MFIF_WEB_BROWSER=%ProgramFiles(x86)%\Microsoft\Edge\Application\msedge.exe"
if exist "%MFIF_WEB_BROWSER%" (
  powershell.exe -NoProfile -Command "try { Start-Process -FilePath $env:MFIF_WEB_BROWSER -ArgumentList $env:MFIF_WEB_URL -ErrorAction Stop } catch { exit 1 }"
  if not errorlevel 1 exit /b 0
)
echo Open the address above in your browser.
exit /b 0

:start_server
where node >nul 2>nul
if not errorlevel 1 (
  node "%~dp0web\server.js" --open %*
  exit /b
)
if defined MFIF_WEB_PYTHON (
  "%MFIF_WEB_PYTHON%" "%~dp0web\server.py" --open %*
  exit /b
)
py -3 --version >nul 2>nul
if not errorlevel 1 (
  py -3 "%~dp0web\server.py" --open %*
  exit /b
)
python --version >nul 2>nul
if not errorlevel 1 (
  python "%~dp0web\server.py" --open %*
  exit /b
)
echo Python 3 was not found. Install it or set MFIF_WEB_PYTHON to python.exe.
pause
exit /b 1
