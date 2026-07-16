@echo off
cd /d M:\out\build\quick
set PATH=M:\out\build\default\vcpkg_installed\x64-windows\bin;%PATH%
set QT_PLUGIN_PATH=M:\out\build\default\vcpkg_installed\x64-windows\Qt6\plugins
set QT_QPA_PLATFORM_PLUGIN_PATH=M:\out\build\default\vcpkg_installed\x64-windows\Qt6\plugins\platforms
set MANGASTUDIO_LOG_CONSOLE=1
mangastudio_native.exe --selftest >M:\selftest.log 2>&1
echo SELFTEST_EXIT=%ERRORLEVEL%
