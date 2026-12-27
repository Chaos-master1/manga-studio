@echo off
set VCPKG_VISUAL_STUDIO_PATH=C:\Program Files\Microsoft Visual Studio\2022\Community
set VCPKG_DEFAULT_TRIPLET=x64-windows
set VCPKG_DISABLE_METRICS=1
cd /d M:\
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 >nul 2>&1
"C:\Program Files\CMake\bin\cmake.exe" --build M:\out\build\default --config Debug --target mangastudio_native >M:\build_debug2.log 2>&1
echo BUILD_EXIT=%ERRORLEVEL%
