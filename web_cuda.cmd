@echo off
setlocal
cd /d "%~dp0"
set H3_BACKEND=cuda
"%~dp0LightStudy.exe" %*
