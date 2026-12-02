cmake_minimum_required(VERSION 3.25)
project(gt3pc LANGUAGES C CXX)

option(GT3PC_X64_COMPONENTS "Build the native Linux x64 components" OFF)
option(GT3PC_X64_GAME "Build the standalone native Linux x64 Vulkan game" OFF)
if(GT3PC_X64_COMPONENTS OR GT3PC_X64_GAME)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR
       NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
        message(FATAL_ERROR "The linux-x64 preset requires an x86-64 Linux target.")
    endif()
    if(GT3PC_X64_GAME)
        if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
            message(FATAL_ERROR "Use the linux-x64-game preset with Clang for 32-bit EE address fields.")
        endif()
        add_compile_definitions(GT3PC_X64_GAME=1)
        add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fms-extensions>)
    endif()
elseif(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "On Linux use --preset linux-x64-game for the x86-64 game, linux for i686, or linux-x64 for component tools.")
endif()

# build/compile_commands.json: each file's compile command, for the editors'
# code navigation (VS Code's C/C++ extension, clangd).
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Static CRT: the executables need no redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(MSVC)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
    add_compile_options(/utf-8 /W3 /wd4244 /wd4267 /wd4305 /wd4996)
else()
    # EE arithmetic and VU accumulator chains must not be reassociated or
    # contracted. The decompiled code also aliases its packed game data.
    add_compile_options(-msse2 -mfpmath=sse -ffp-contract=off -fno-strict-aliasing -fwrapv)
endif()

set(GT3PC_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
include(CTest)

if(GT3PC_X64_COMPONENTS)
    include(cmake/linux-sdl.cmake)
    include(cmake/vulkan.cmake)
    add_subdirectory(tools/mdldump)
    add_subdirectory(tools/texdump)
    if(BUILD_TESTING)
        add_subdirectory(tools/schedtest)
        add_test(NAME scheduler COMMAND schedtest)
        set_tests_properties(scheduler PROPERTIES TIMEOUT 30)
        add_test(NAME model_decoder COMMAND mdldump --selftest)
        add_test(NAME texture_decoder COMMAND texdump selftest)
    endif()
    return()
endif()

if(EXISTS ${GT3PC_ROOT}/src/CMakeLists.txt)
    add_subdirectory(src)
endif()

# Test and development tools: one folder each under tools/ with its own
# CMakeLists.txt (tools/<name>/CMakeLists.txt), each also buildable alone.
option(GT3PC_BUILD_TOOLS "Build the test tools of tools/ too" OFF)
if(GT3PC_BUILD_TOOLS)
    file(GLOB GT3PC_TOOL_LISTS CONFIGURE_DEPENDS ${GT3PC_ROOT}/tools/*/CMakeLists.txt)
    foreach(list ${GT3PC_TOOL_LISTS})
        get_filename_component(dir ${list} DIRECTORY)
        get_filename_component(tool ${dir} NAME)
        if(TARGET ${tool})
            continue()
        endif()
        add_subdirectory(${dir})
    endforeach()
endif()
