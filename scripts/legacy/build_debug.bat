@echo off
cd /d M:\
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 >nul 2>&1
cmake --build M:\out\build\default --config Debug --target mangastudio_native >M:\build_debug.log 2>&1
echo BUILD_EXIT=%ERRORLEVEL%
