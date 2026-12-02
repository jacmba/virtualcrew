# Virtual Crew installer: pure Win32 + C++20, no Qt, static CRT. The payload (zip of the staged package) is embedded
# as an RCDATA resource and decompressed with miniz.
#   VC_PAYLOAD_ZIP  zip to embed (empty: dev/test installer with an empty payload)
#   VC_VERSION      version shown in the UI and in the uninstall entry
cmake_minimum_required(VERSION 3.25)
cmake_policy(SET CMP0091 NEW)

set(VC_VERSION "0.0.0" CACHE STRING "Version of Virtual Crew being installed")
set(VC_PAYLOAD_ZIP "" CACHE FILEPATH "Zip of the package to embed in the installer")
option(VC_BUILD_TESTS "Build the unit tests (downloads GoogleTest)" ON)

# static CRT: the installer must run on a clean machine
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(VirtualCrewSetup LANGUAGES C CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_FUZZERS OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(INSTALL_PROJECT OFF CACHE BOOL "" FORCE)
FetchContent_Declare(miniz
    URL https://github.com/richgel999/miniz/archive/refs/tags/3.0.2.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(miniz)

# version for C++ and for the resource script
string(REGEX MATCHALL "[0-9]+" _parts "${VC_VERSION}")
list(APPEND _parts 0 0 0 0)
list(GET _parts 0 VC_V1)
list(GET _parts 1 VC_V2)
list(GET _parts 2 VC_V3)
list(GET _parts 3 VC_V4)
set(VC_VERSION_STR "${VC_VERSION}")
configure_file(src/ui/version.h.in "${CMAKE_BINARY_DIR}/generated/vc_version.h" @ONLY)

if(VC_PAYLOAD_ZIP)
    file(TO_CMAKE_PATH "${VC_PAYLOAD_ZIP}" VC_PAYLOAD_PATH)
    if(NOT EXISTS "${VC_PAYLOAD_PATH}")
        message(FATAL_ERROR "VC_PAYLOAD_ZIP does not exist: ${VC_PAYLOAD_PATH}")
    endif()
    # file(CONFIGURE) leaves the file alone when the content is the same (no needless resource recompile)
    file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/payload.inc"
        CONTENT "#define VC_HAS_PAYLOAD 1\nIDR_PAYLOAD RCDATA \"${VC_PAYLOAD_PATH}\"\n" @ONLY)
else()
    file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/payload.inc" CONTENT "/* dev build: empty payload */\n" @ONLY)
endif()

# brand assets embedded in the wizard (read-only use of branding/out)
get_filename_component(VC_BRANDING_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../branding/out" ABSOLUTE)
set(VC_BRANDING_FILES
    "${VC_BRANDING_DIR}/virtualcrew.ico" "${VC_BRANDING_DIR}/installer-background.png" "${VC_BRANDING_DIR}/installer-banner.png"
    "${VC_BRANDING_DIR}/virtualcrew-256.png" "${VC_BRANDING_DIR}/jacinsoft-white-256.png")
foreach(_f ${VC_BRANDING_FILES})
    if(NOT EXISTS "${_f}")
        message(FATAL_ERROR "Brand asset not found: ${_f}")
    endif()
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/branding.inc" CONTENT
"IDI_APP ICON \"${VC_BRANDING_DIR}/virtualcrew.ico\"
IDR_IMG_BACKGROUND RCDATA \"${VC_BRANDING_DIR}/installer-background.png\"
IDR_IMG_BANNER RCDATA \"${VC_BRANDING_DIR}/installer-banner.png\"
IDR_IMG_LOGO RCDATA \"${VC_BRANDING_DIR}/virtualcrew-256.png\"
IDR_IMG_JACINSOFT RCDATA \"${VC_BRANDING_DIR}/jacinsoft-white-256.png\"
" @ONLY)

function(vc_target_defaults target)
    target_compile_features(${target} PUBLIC cxx_std_20)
    target_compile_definitions(${target} PUBLIC UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
    target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4 /permissive- /utf-8 /Zc:__cplusplus>)
endfunction()

file(GLOB VC_CORE_SOURCES CONFIGURE_DEPENDS src/core/*.cpp src/core/*.h)
add_library(vcsetup_core STATIC ${VC_CORE_SOURCES})
target_include_directories(vcsetup_core PUBLIC src)
target_link_libraries(vcsetup_core PUBLIC miniz)
vc_target_defaults(vcsetup_core)

file(GLOB VC_ENGINE_SOURCES CONFIGURE_DEPENDS src/engine/*.cpp src/engine/*.h)
add_library(vcsetup_engine STATIC ${VC_ENGINE_SOURCES})
target_link_libraries(vcsetup_engine PUBLIC vcsetup_core advapi32 ole32 shell32 shlwapi uuid)
vc_target_defaults(vcsetup_engine)

set(VC_RC src/ui/app.rc)
add_executable(VirtualCrewSetup WIN32 src/ui/main.cpp src/ui/Wizard.cpp src/ui/Wizard.h src/ui/Imaging.cpp src/ui/Imaging.h
    src/ui/resource.h ${VC_RC})
target_include_directories(VirtualCrewSetup PRIVATE src/ui "${CMAKE_BINARY_DIR}/generated")
target_link_libraries(VirtualCrewSetup PRIVATE vcsetup_engine comctl32 uxtheme dwmapi msimg32 windowscodecs)
# the manifest is a resource of app.rc
target_link_options(VirtualCrewSetup PRIVATE /MANIFEST:NO)
set_source_files_properties(${VC_RC} PROPERTIES OBJECT_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/app.manifest;${CMAKE_BINARY_DIR}/generated/payload.inc;${CMAKE_BINARY_DIR}/generated/branding.inc;${VC_BRANDING_FILES};${VC_PAYLOAD_ZIP}")
vc_target_defaults(VirtualCrewSetup)

if(VC_BUILD_TESTS)
    enable_testing()
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(googletest)
    file(GLOB VC_TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
    add_executable(vcsetup_tests ${VC_TEST_SOURCES})
    target_link_libraries(vcsetup_tests PRIVATE vcsetup_engine GTest::gtest_main)
    vc_target_defaults(vcsetup_tests)
    include(GoogleTest)
    gtest_discover_tests(vcsetup_tests DISCOVERY_MODE PRE_TEST DISCOVERY_TIMEOUT 60)
endif()
