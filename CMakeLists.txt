cmake_minimum_required(VERSION 3.28)
project(constexpr_jit LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_SCAN_FOR_MODULES ON)

if(MSVC)
    add_compile_options(/W4 /WX /wd4100 /wd4201)
else()
    add_compile_options(
        -Wall 
        -Wextra 
        -Wpedantic 
        -Wshadow 
        -Wunused 
        -Wconversion 
        -Wsign-conversion
    )
endif()

add_library(constexpr_jit_lib)

target_sources(constexpr_jit_lib
    PUBLIC
        FILE_SET CXX_MODULES FILES
            src/runtime.cppm
            src/constexpr_jit.cppm
    PRIVATE
        src/runtime.cpp
)

add_executable(constexpr_jit_runner src/main.cpp)
target_link_libraries(constexpr_jit_runner PRIVATE constexpr_jit_lib)

if(UNIX AND NOT APPLE)
    target_link_libraries(constexpr_jit_lib PRIVATE dl)
endif()

if(CMAKE_EXPORT_COMPILE_COMMANDS AND NOT MSVC)
    add_custom_target(fix_compile_commands ALL
        COMMAND sed -i -e "s/-fmodules-ts//g" 
                       -e "s/-fmodule-mapper=[^ ]*//g" 
                       -e "s/-fdeps-format=[^ ]*//g" 
                       ${CMAKE_BINARY_DIR}/compile_commands.json
        COMMENT "Cleaning up C++20 Module flags for Clangd compatibility..."
        VERBATIM
    )
endif()
