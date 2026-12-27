@echo off
set VCPKG_MANIFEST_INSTALL=OFF
set VCPKG_APPLOCAL_DEPS=OFF
cd /d M:\
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 >nul 2>&1
"C:\Program Files\CMake\bin\cmake.exe" --build M:\out\build\default --config Debug --target mangastudio_native >M:\build_debug3.log 2>&1
echo BUILD_EXIT=%ERRORLEVEL%
