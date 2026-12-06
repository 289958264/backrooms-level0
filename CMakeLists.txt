cmake_minimum_required(VERSION 3.16)
project(BackroomsL0 LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# 第一视角低恐后室 —— 纯 OpenGL 3.3 core 实现
#   依赖全部随仓库提供: glad(生成好的加载器) / glfw 3.4 源码 / glm 头文件
#   不依赖任何游戏引擎、渲染框架、模型或贴图加载库
# ---------------------------------------------------------------------------

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

if (MSVC)
    # 源码里有中文注释, 统一按 UTF-8 解析, 避免 C4819
    add_compile_options(/utf-8 /W3)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
    add_compile_options(-O2 -Wall -Wextra -Wno-unused-parameter)
endif()

if (NOT WIN32)
    message(FATAL_ERROR "本工程按课程要求面向 Windows + OpenGL 3.3 core 配置。")
endif()

# ---------------------------------------------------------------------------
# glad: 由 gload 生成后的加载器源码
# ---------------------------------------------------------------------------
add_library(glad STATIC third_party/glad/src/glad.c)
target_include_directories(glad PUBLIC third_party/glad/include)

# ---------------------------------------------------------------------------
# GLFW 3.4: 直接编译源码 (官方 Win32 源文件集合), 不需要额外下载
# ---------------------------------------------------------------------------
set(GLFW_SRC
    third_party/glfw/src/context.c
    third_party/glfw/src/init.c
    third_party/glfw/src/input.c
    third_party/glfw/src/monitor.c
    third_party/glfw/src/platform.c
    third_party/glfw/src/vulkan.c
    third_party/glfw/src/window.c
    third_party/glfw/src/egl_context.c
    third_party/glfw/src/osmesa_context.c
    third_party/glfw/src/wgl_context.c
    third_party/glfw/src/null_init.c
    third_party/glfw/src/null_joystick.c
    third_party/glfw/src/null_monitor.c
    third_party/glfw/src/null_window.c
    third_party/glfw/src/win32_init.c
    third_party/glfw/src/win32_joystick.c
    third_party/glfw/src/win32_module.c
    third_party/glfw/src/win32_monitor.c
    third_party/glfw/src/win32_thread.c
    third_party/glfw/src/win32_time.c
    third_party/glfw/src/win32_window.c
)
add_library(glfw STATIC ${GLFW_SRC})
target_compile_definitions(glfw PRIVATE _GLFW_WIN32)
target_include_directories(glfw
    PUBLIC  third_party/glfw/include
    PRIVATE third_party/glfw/src)
target_link_libraries(glfw PUBLIC opengl32 gdi32 user32 shell32)

# ---------------------------------------------------------------------------
# 主程序
# ---------------------------------------------------------------------------
add_executable(backrooms
    src/main.cpp
    src/Layout.cpp
    src/MeshBuilder.cpp
    src/Renderer.cpp
    src/PathUtil.cpp)

target_include_directories(backrooms PRIVATE
    src
    third_party/glm
    ${CMAKE_SOURCE_DIR}/third_party/glad/include)

target_link_libraries(backrooms PRIVATE glad glfw)

# 把 shaders/ 复制到可执行文件旁边, 程序运行时会从磁盘读取 .vert/.frag
add_custom_command(TARGET backrooms POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/shaders
            $<TARGET_FILE_DIR:backrooms>/shaders
    COMMENT "复制 shaders/ 到输出目录")

set_target_properties(backrooms PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)