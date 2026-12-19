@echo off
setlocal
cd /d "%~dp0"
where clang++ >nul 2>nul
if errorlevel 1 (
    echo clang++ was not found. Install LLVM and the Visual Studio Build Tools, then try again.
    exit /b 1
)
clang++ -std=c++20 -O2 -shared -fuse-ld=lld -o version.dll main.cpp
if errorlevel 1 exit /b 1
del /q version.exp version.lib 2>nul
echo Built %~dp0version.dll
