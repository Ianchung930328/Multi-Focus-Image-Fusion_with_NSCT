@echo off
setlocal
rem Builds bin\mfif_studio.exe and bin\best_fuse_dmap.exe.
rem Run in an x64 Native Tools Command Prompt with OpenCV_DIR pointing to the
rem OpenCV 5.1 "build" folder (same requirements as build.cmd).
if not defined OpenCV_DIR exit /b 2
where cl >nul 2>nul
if errorlevel 1 exit /b 2
cd /d "%~dp0build"
for %%T in (mfif_studio best_fuse_dmap) do (
  cl /nologo /O2 /MD /EHsc /std:c++17 /utf-8 /openmp /fp:precise /I"..\include" /I"..\source" /I"%OpenCV_DIR%\include" "..\source\%%T.cpp" "..\source\omp_port.cpp" /Fe:"..\bin\%%T.exe" /link /LIBPATH:"%OpenCV_DIR%\x64\vc16\lib" opencv_world510.lib bcrypt.lib psapi.lib comdlg32.lib || exit /b 1
  del /q "..\bin\%%T.lib" "..\bin\%%T.exp" 2>nul
)
exit /b 0
