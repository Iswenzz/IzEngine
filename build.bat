@echo off

:: Build
echo [+] Build
rmdir build /s /q
mkdir build
cd build
cmake .. --preset x64-windows-editor
cmake --build . --config Release
