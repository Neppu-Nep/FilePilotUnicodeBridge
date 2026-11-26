@echo off
setlocal
pushd "%~dp0" || exit /b 1

echo [1/2] Checking for g++ and preparing the build folder...
where g++.exe >nul 2>&1
if errorlevel 1 (
    echo Install 64-bit MinGW-w64 GCC and add its bin folder to PATH. 1>&2
    popd
    exit /b 1
)

if not exist build mkdir build
if not exist build (
    echo Could not create the build folder. 1>&2
    popd
    exit /b 1
)

echo [2/2] Compiling and linking dwmapi.dll...
g++ -m64 -std=c++17 -O2 -shared -static -static-libgcc -static-libstdc++ ^
    src\compatibility.cpp src\dllmain.cpp src\editor.cpp src\graphics.cpp ^
    src\hooks.cpp src\renderer.cpp src\runtime.cpp ^
    -o build\dwmapi.dll -ldwrite -ld3d11 -ldxgi -lpsapi -lgdi32 -lole32 -luuid -lcrypt32

set "result=%errorlevel%"
if "%result%"=="0" (
    echo Build complete: build\dwmapi.dll
) else (
    echo Build failed with exit code %result%. 1>&2
)
popd
exit /b %result%
