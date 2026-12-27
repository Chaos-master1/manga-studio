@echo off
cd /d M:\
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 >nul 2>&1
rmdir /s /q M:\out\build\release
"C:\Program Files\CMake\bin\cmake.exe" --preset release -S M:\ -B M:\out\build\release >M:\reconfigure.log 2>&1
echo CONFIGURE_EXIT=%ERRORLEVEL%
"C:\Program Files\CMake\bin\cmake.exe" --build M:\out\build\release --config Release --target mangastudio_native >M:\build.log 2>&1
echo BUILD_EXIT=%ERRORLEVEL%
