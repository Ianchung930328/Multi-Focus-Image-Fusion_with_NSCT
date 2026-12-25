@echo off
setlocal
if not defined OpenCV_DIR exit /b 2
where cl >nul 2>nul
if errorlevel 1 exit /b 2
cd /d "%~dp0build"
cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /openmp /fp:precise /I"..\include" /I"..\source" /I"%OpenCV_DIR%\include" "..\source\best_fuse.cpp" "..\source\omp_port.cpp" /Fe:"..\bin\best_fuse.exe" /link /LIBPATH:"%OpenCV_DIR%\x64\vc16\lib" opencv_world510.lib bcrypt.lib psapi.lib
exit /b %errorlevel%
