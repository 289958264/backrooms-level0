# ---------------------------------------------------------------------------
# build_windows.bat -- Visual Studio 2022 一键构建 (需要已安装 CMake)
#   用法: 双击运行, 或在命令行执行 scripts\build_windows.bat
#   产物: build\bin\backrooms.exe
# ---------------------------------------------------------------------------
@echo off
setlocal
cd /d "%~dp0\.."

where cmake >nul 2>nul
if errorlevel 1 (
    echo [错误] 未找到 cmake, 请先安装 CMake 并加入 PATH:
    echo        https://cmake.org/download/  (Windows x64 Installer)
    exit /b 1
)

if not exist build mkdir build
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
if errorlevel 1 exit /b 1

cmake --build build --config Release
if errorlevel 1 exit /b 1

echo.
echo 构建完成: build\bin\Release\backrooms.exe
echo 直接运行即可 (shaders 目录会自动复制到输出目录)
endlocal