@echo off
setlocal
cd /d "%~dp0"
set H3_BACKEND=cpu
"%~dp0LightStudy.exe" %*
