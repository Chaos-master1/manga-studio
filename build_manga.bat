@echo off
cd /d M:\
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 >nul 2>&1
"C:\Program Files\CMake\bin\cmake.exe" --build out\build\release --config Release --target mangastudio_native >M:\build.log 2>&1
echo EXIT_CODE=%ERRORLEVEL%
