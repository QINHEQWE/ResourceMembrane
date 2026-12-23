cmake_minimum_required(VERSION 3.21)

if(DEFINED ENV{VCPKG_ROOT} AND NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake" CACHE STRING "")
    set(VCPKG_MANIFEST_MODE OFF CACHE BOOL "" FORCE)
    if(NOT DEFINED VCPKG_TARGET_TRIPLET)
        set(VCPKG_TARGET_TRIPLET "x64-windows-static" CACHE STRING "")
    endif()
endif()

project(ResourceMembrane VERSION 1.3.1 LANGUAGES CXX)

enable_language(RC)
set(GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
configure_file(cmake/Version.h.in "${GENERATED_DIR}/Version.h" @ONLY)
configure_file(cmake/Version.rc.in "${GENERATED_DIR}/Version.rc" @ONLY)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_VR OFF CACHE BOOL "" FORCE)

set(COMMONLIB_SSE_NG_DIR "D:/git/HandScaleDrawFix/extern/CommonLibSSE-NG" CACHE PATH "Path to CommonLibSSE-NG")
add_subdirectory("${COMMONLIB_SSE_NG_DIR}" CommonLibSSE)

add_library(${PROJECT_NAME} SHARED
    src/PluginEntry.cpp
    src/Main.cpp
    src/Menu.cpp
    "${GENERATED_DIR}/Version.rc"
)

target_include_directories(${PROJECT_NAME} PRIVATE src "${GENERATED_DIR}")
target_link_libraries(${PROJECT_NAME} PRIVATE CommonLibSSE::CommonLibSSE)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE
        /W3 /permissive- /utf-8 /Zc:preprocessor
        "/FI${CMAKE_CURRENT_SOURCE_DIR}/src/BuildCompat.h"
    )
endif()
