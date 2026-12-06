# ---------------------------------------------------------------------------
# build_mingw.ps1 -- 不依赖 CMake 的 MinGW-w64 一键构建
#   用法: powershell -ExecutionPolicy Bypass -File scripts\build_mingw.ps1
#   产物: build_mingw\backrooms.exe (并自动复制 shaders\)
#
#   注意: .c 文件必须用 gcc 编译 (g++ 会按 C++ 解析并报错),
#         glad.c 与 GLFW 的全部源文件都属于这种情况。
# ---------------------------------------------------------------------------
param(
    [string]$Gcc = "gcc",
    [string]$Gxx = "g++",
    [string]$Ar  = "ar"
)

$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$out  = Join-Path $root "build_mingw"
$obj  = Join-Path $out "obj"
New-Item -ItemType Directory -Force -Path $obj | Out-Null

$inc = @(
    "-I$root\src",
    "-I$root\third_party\glad\include",
    "-I$root\third_party\glfw\include",
    "-I$root\third_party\glm"
)

Write-Host "== 编译 glad =="
& $Gcc -c -O2 -I"$root\third_party\glad\include" `
        "$root\third_party\glad\src\glad.c" -o "$obj\glad.o"

Write-Host "== 编译 GLFW 3.4 =="
$glfwFiles = @(
    'context.c','init.c','input.c','monitor.c','platform.c','vulkan.c','window.c',
    'egl_context.c','osmesa_context.c','wgl_context.c',
    'null_init.c','null_joystick.c','null_monitor.c','null_window.c',
    'win32_init.c','win32_joystick.c','win32_module.c','win32_monitor.c',
    'win32_thread.c','win32_time.c','win32_window.c'
)
$glfwObjs = @()
foreach ($f in $glfwFiles) {
    $o = Join-Path $obj ($f -replace '\.c$', '.o')
    & $Gcc -c -O2 -D_GLFW_WIN32 -I"$root\third_party\glfw\include" -I"$root\third_party\glfw\src" `
            "$root\third_party\glfw\src\$f" -o $o
    $glfwObjs += $o
}
& $Ar rcs "$out\libglfw3.a" $glfwObjs

Write-Host "== 编译工程源码 =="
$appObjs = @()
foreach ($f in @('PathUtil','Layout','MeshBuilder','Renderer','main')) {
    $o = Join-Path $obj "$f.o"
    & $Gxx -c -O2 -std=c++17 @inc "$root\src\$f.cpp" -o $o
    $appObjs += $o
}

Write-Host "== 链接 =="
& $Gxx -o "$out\backrooms.exe" $appObjs "$obj\glad.o" `
      -L"$out" -lglfw3 -lopengl32 -lgdi32 -luser32 -lshell32 `
      -static-libgcc -static-libstdc++

Copy-Item "$root\shaders" $out -Recurse -Force
Write-Host "完成: $out\backrooms.exe"