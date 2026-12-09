cmake_minimum_required(VERSION 3.25)

project(VirtualCrew VERSION 0.4.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(VC_BUILD_QT "Build the Qt application and the testbench (needs Qt 6)" ON)
option(VC_BUILD_TESTS "Build the unit tests (downloads GoogleTest)" ON)
# voices used in development, when no voices/ folder is next to the executable
set(VC_VOICES_DIR "${PROJECT_SOURCE_DIR}/voices" CACHE PATH "Folder of the voices (<lang>/phrases.json, <lang>/male, <lang>/female)")

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8 /Zc:__cplusplus)
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
endif()

if(VC_BUILD_TESTS)
    enable_testing()
endif()

add_subdirectory(app)
