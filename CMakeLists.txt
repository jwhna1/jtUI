cmake_minimum_required(VERSION 3.26)

# ─── vcpkg toolchain 自动探测（必须在 project() 之前）────────────────────
# 优先级: -DCMAKE_TOOLCHAIN_FILE → $VCPKG_ROOT → PATH 里的 vcpkg → 常见路径
# jtUI 本身不依赖任何 vcpkg 包；保留自动探测是为了让使用 vcpkg toolchain
# 的宿主项目可以复用同一套 CMake 入口。
# 不设 toolchain 时仍可正常 build —— jtUI 不需要 vcpkg。
if(NOT CMAKE_TOOLCHAIN_FILE OR CMAKE_TOOLCHAIN_FILE STREQUAL "")
    set(_jtui_vcpkg_root "")
    if(DEFINED ENV{VCPKG_ROOT} AND NOT "$ENV{VCPKG_ROOT}" STREQUAL "")
        set(_jtui_vcpkg_root "$ENV{VCPKG_ROOT}")
    endif()
    if(NOT _jtui_vcpkg_root)
        find_program(_jtui_vcpkg_exec NAMES vcpkg vcpkg.exe)
        if(_jtui_vcpkg_exec)
            get_filename_component(_jtui_vcpkg_root "${_jtui_vcpkg_exec}" DIRECTORY)
        endif()
    endif()
    if(NOT _jtui_vcpkg_root)
        foreach(_candidate "C:/vcpkg" "D:/vcpkg" "$ENV{USERPROFILE}/vcpkg" "$ENV{HOME}/vcpkg")
            if(EXISTS "${_candidate}/scripts/buildsystems/vcpkg.cmake")
                set(_jtui_vcpkg_root "${_candidate}")
                break()
            endif()
        endforeach()
    endif()
    if(_jtui_vcpkg_root AND EXISTS "${_jtui_vcpkg_root}/scripts/buildsystems/vcpkg.cmake")
        set(CMAKE_TOOLCHAIN_FILE
            "${_jtui_vcpkg_root}/scripts/buildsystems/vcpkg.cmake"
            CACHE FILEPATH "vcpkg toolchain file" FORCE)
        message(STATUS "Auto-detected vcpkg: ${_jtui_vcpkg_root}")
    endif()
endif()

project(
    jtUI
    VERSION 1.0.0
    DESCRIPTION "jtUI - A C++ desktop UI framework with Vue-like simplicity"
    HOMEPAGE_URL "https://jtai.cc"
    LANGUAGES C CXX
)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

option(HUI_BUILD_EXAMPLES "Build example applications" ON)
option(HUI_BUILD_TESTS "Build test targets" ON)
option(HUI_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

include(HuiWarnings)
include(HuiOptions)

hui_configure_global_options()

add_subdirectory(runtime/foundation)
add_subdirectory(runtime/object)
add_subdirectory(runtime/property)
add_subdirectory(runtime/theme)
add_subdirectory(runtime/layout)
add_subdirectory(runtime/event)
add_subdirectory(runtime/render)
add_subdirectory(runtime/media)

# Platform 层（spec §5）：Windows 平台特定实现。Linux 不参与编译。
if(WIN32)
    add_subdirectory(platform/win32)
endif()

add_subdirectory(widgets/basic)
add_subdirectory(widgets/common)
add_subdirectory(widgets/media)
add_subdirectory(runtime/app)
add_subdirectory(api)
add_subdirectory(ffi/c_api)

if(HUI_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(HUI_BUILD_EXAMPLES)
    add_subdirectory(examples/gallery)
    add_subdirectory(examples/folders_app)
    add_subdirectory(examples/jtui_hero)
    add_subdirectory(examples/jtui_live)
    add_subdirectory(examples/jtui_pro)
    add_subdirectory(examples/jtui_pulse)
    add_subdirectory(examples/jtui_studio)
    add_subdirectory(examples/jtui_atlas)
    add_subdirectory(examples/jtui_invest)
    add_subdirectory(examples/jtui_cinema)
endif()
