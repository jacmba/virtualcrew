# Layers (see docs/ARCHITECTURE.md): domain <- application <- aircraft modules, infrastructure, presentation

# --- Pure layers: standard C++ only -----------------------------------------------------------------------------------

file(GLOB_RECURSE VC_DOMAIN_SOURCES CONFIGURE_DEPENDS src/domain/*.cpp src/domain/*.h)
add_library(vc_domain STATIC ${VC_DOMAIN_SOURCES})
target_include_directories(vc_domain PUBLIC src)

file(GLOB_RECURSE VC_APPLICATION_SOURCES CONFIGURE_DEPENDS src/application/*.cpp src/application/*.h)
add_library(vc_application STATIC ${VC_APPLICATION_SOURCES})
target_link_libraries(vc_application PUBLIC vc_domain)

file(GLOB_RECURSE VC_B38M_SOURCES CONFIGURE_DEPENDS src/aircraft/b38m/*.cpp src/aircraft/b38m/*.h)
add_library(vc_b38m STATIC ${VC_B38M_SOURCES})
target_link_libraries(vc_b38m PUBLIC vc_application)

file(GLOB_RECURSE VC_A32X_SOURCES CONFIGURE_DEPENDS src/aircraft/a32x/*.cpp src/aircraft/a32x/*.h)
add_library(vc_a32x STATIC ${VC_A32X_SOURCES})
target_include_directories(vc_a32x PUBLIC src)
target_link_libraries(vc_a32x PUBLIC vc_application)

# Windows resource (icon + version info) generated from app/resources/app.rc.in
function(vc_windows_resource out_var exe_name description)
    set(VC_RC_EXE_NAME "${exe_name}")
    set(VC_RC_DESCRIPTION "${description}")
    set(VC_RC_ICON "${PROJECT_SOURCE_DIR}/branding/out/virtualcrew.ico")
    string(REPLACE "." "," VC_RC_VERSION_COMMA "${PROJECT_VERSION}.0")
    set(VC_RC_VERSION_DOT "${PROJECT_VERSION}.0")
    set(rc "${CMAKE_CURRENT_BINARY_DIR}/${exe_name}.rc")
    configure_file("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/resources/app.rc.in" "${rc}" @ONLY)
    set(${out_var} "${rc}" PARENT_SCOPE)
endfunction()

# --- Qt layers ------------------------------------------------------------------------------------------------------

if(VC_BUILD_QT)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets Multimedia Network HttpServer WebSockets)
    qt_standard_project_setup()

    # SimConnect of the MSFS 2024 SDK
    set(VC_SIMCONNECT_DIR "$ENV{MSFS2024_SDK}/SimConnect SDK" CACHE PATH "SimConnect SDK folder")
    if(NOT EXISTS "${VC_SIMCONNECT_DIR}/include/SimConnect.h")
        set(VC_SIMCONNECT_DIR "C:/MSFS 2024 SDK/SimConnect SDK" CACHE PATH "SimConnect SDK folder" FORCE)
    endif()
    add_library(SimConnect SHARED IMPORTED)
    set_target_properties(SimConnect PROPERTIES
        IMPORTED_LOCATION "${VC_SIMCONNECT_DIR}/lib/SimConnect.dll"
        IMPORTED_IMPLIB "${VC_SIMCONNECT_DIR}/lib/SimConnect.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${VC_SIMCONNECT_DIR}/include")

    # One library per adapter: src/infrastructure/<adapter>/ → vc_infra_<adapter>
    set(VC_INFRA_TARGETS)
    file(GLOB VC_INFRA_DIRS LIST_DIRECTORIES true CONFIGURE_DEPENDS src/infrastructure/*)
    foreach(dir IN LISTS VC_INFRA_DIRS)
        if(IS_DIRECTORY "${dir}")
            get_filename_component(adapter "${dir}" NAME)
            file(GLOB_RECURSE adapter_sources CONFIGURE_DEPENDS "${dir}/*.cpp" "${dir}/*.h")
            if(adapter_sources)
                add_library(vc_infra_${adapter} STATIC ${adapter_sources})
                target_link_libraries(vc_infra_${adapter} PUBLIC vc_application Qt6::Core)
                list(APPEND VC_INFRA_TARGETS vc_infra_${adapter})
            endif()
        endif()
    endforeach()
    if(TARGET vc_infra_simconnect)
        target_link_libraries(vc_infra_simconnect PUBLIC SimConnect)
    endif()
    if(TARGET vc_infra_audio)
        target_link_libraries(vc_infra_audio PUBLIC Qt6::Multimedia)
        # texts of the English phrases for the crew log (fallback; other languages read voices/<lang>/phrases.json)
        qt_add_resources(vc_infra_audio phrase_texts PREFIX "/voices" BASE "${PROJECT_SOURCE_DIR}/voices"
            FILES "${PROJECT_SOURCE_DIR}/voices/en/phrases.json")
    endif()
    if(TARGET vc_infra_speech)
        # Speech recognition (optional): the engine and the model are not part of the repository (scripts/fetch_vosk.ps1).
        # The engine DLL is loaded at run time, so the build never needs it; these folders are where a development run
        # looks for it, the packaged application looks next to the executable.
        set(VC_VOSK_DIR "${PROJECT_SOURCE_DIR}/third_party/vosk" CACHE PATH "Folder of the Vosk engine (bin/libvosk.dll)")
        set(VC_VOSK_MODELS_DIR "${PROJECT_SOURCE_DIR}/models/vosk" CACHE PATH "Folder of the Vosk models (<lang>/am, conf, graph)")
        target_link_libraries(vc_infra_speech PUBLIC Qt6::Multimedia)
        target_compile_definitions(vc_infra_speech PUBLIC
            VC_VOSK_DEV_DIR="${VC_VOSK_DIR}/bin" VC_VOSK_MODELS_DEV_DIR="${VC_VOSK_MODELS_DIR}")
        if(EXISTS "${VC_VOSK_DIR}/bin/libvosk.dll" AND EXISTS "${VC_VOSK_MODELS_DIR}/en/am/final.mdl")
            message(STATUS "Speech recognition: Vosk and the English model found")
        else()
            message(STATUS "Speech recognition: Vosk or its model not found, run scripts/fetch_vosk.ps1 (optional)")
        endif()
    endif()
    if(TARGET vc_infra_input)
        target_link_libraries(vc_infra_input PUBLIC Qt6::Gui user32 winmm)
    endif()
    if(TARGET vc_infra_simbrief)
        target_link_libraries(vc_infra_simbrief PUBLIC Qt6::Network)
    endif()
    if(TARGET vc_infra_fenix)
        target_link_libraries(vc_infra_fenix PUBLIC Qt6::Network)
    endif()
    if(TARGET vc_infra_web)
        target_link_libraries(vc_infra_web PUBLIC Qt6::Network Qt6::HttpServer Qt6::WebSockets)
        # Favicon of the web panel
        set(VC_BRAND_DIR "${PROJECT_SOURCE_DIR}/branding/out")
        set_source_files_properties("${VC_BRAND_DIR}/virtualcrew-32.png" PROPERTIES QT_RESOURCE_ALIAS favicon.png)
        qt_add_resources(vc_infra_web web_brand PREFIX "/web" BASE "${VC_BRAND_DIR}" FILES "${VC_BRAND_DIR}/virtualcrew-32.png")
    endif()

    file(GLOB_RECURSE VC_PRESENTATION_SOURCES CONFIGURE_DEPENDS src/presentation/*.cpp src/presentation/*.h)
    if(VC_PRESENTATION_SOURCES)
        add_library(vc_presentation STATIC ${VC_PRESENTATION_SOURCES})
        target_link_libraries(vc_presentation PUBLIC vc_application Qt6::Widgets)
        target_compile_definitions(vc_presentation PRIVATE VC_VERSION="${PROJECT_VERSION}")
        # Application icon (several sizes) and the Jacinsoft symbol
        set(VC_BRAND_DIR "${PROJECT_SOURCE_DIR}/branding/out")
        set(VC_BRAND_FILES virtualcrew-256.png virtualcrew-64.png virtualcrew-32.png virtualcrew-16.png jacinsoft-white-256.png)
        set(VC_BRAND_PATHS)
        foreach(f IN LISTS VC_BRAND_FILES)
            set_source_files_properties("${VC_BRAND_DIR}/${f}" PROPERTIES QT_RESOURCE_ALIAS ${f})
            list(APPEND VC_BRAND_PATHS "${VC_BRAND_DIR}/${f}")
        endforeach()
        qt_add_resources(vc_presentation brand PREFIX "/brand" BASE "${VC_BRAND_DIR}" FILES ${VC_BRAND_PATHS})
    endif()

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp" AND TARGET vc_presentation)
        vc_windows_resource(VC_APP_RC virtualcrew "Virtual Crew for MSFS 2024")
        qt_add_executable(virtualcrew WIN32 src/main.cpp ${VC_APP_RC})
        target_link_libraries(virtualcrew PRIVATE vc_b38m vc_a32x ${VC_INFRA_TARGETS} vc_presentation)
        # candidate lists of the "Probe aircraft variables" diagnostic: the packaged application looks in <exe>/probe
        target_compile_definitions(virtualcrew PRIVATE VC_VOICES_DIR="${VC_VOICES_DIR}"
            VC_PROBE_DIR="${PROJECT_SOURCE_DIR}/tools/probe")
        add_custom_command(TARGET virtualcrew POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${VC_SIMCONNECT_DIR}/lib/SimConnect.dll"
                    "$<TARGET_FILE_DIR:virtualcrew>")
    endif()

endif()

# --- Tests ----------------------------------------------------------------------------------------------------------

if(VC_BUILD_TESTS)
    include(FetchContent)
    FetchContent_Declare(googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)

    enable_testing()
    file(GLOB_RECURSE VC_TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp tests/*.h)
    add_executable(vc_tests ${VC_TEST_SOURCES})
    target_include_directories(vc_tests PRIVATE tests)
    target_link_libraries(vc_tests PRIVATE vc_b38m vc_a32x GTest::gtest_main)
    include(GoogleTest)
    gtest_discover_tests(vc_tests DISCOVERY_MODE PRE_TEST DISCOVERY_TIMEOUT 60)

    # Tests of the Qt adapters: tests_qt/<adapter>/*.cpp, linked with every adapter library
    if(VC_BUILD_QT)
        file(GLOB_RECURSE VC_QT_TEST_SOURCES CONFIGURE_DEPENDS tests_qt/*.cpp tests_qt/*.h)
        if(VC_QT_TEST_SOURCES AND VC_INFRA_TARGETS)
            add_executable(vc_qt_tests ${VC_QT_TEST_SOURCES})
            target_include_directories(vc_qt_tests PRIVATE tests tests_qt)
            target_link_libraries(vc_qt_tests PRIVATE vc_b38m vc_a32x ${VC_INFRA_TARGETS} GTest::gtest_main)
            target_compile_definitions(vc_qt_tests PRIVATE VC_VOICES_DIR="${VC_VOICES_DIR}"
                VC_SPEECH_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests_qt/speech/data")
            gtest_discover_tests(vc_qt_tests DISCOVERY_MODE PRE_TEST DISCOVERY_TIMEOUT 60)
        endif()
    endif()
endif()

# --- Testbench (after the tests, it adds its own) -------------------------------------------------------------------

if(VC_BUILD_QT AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/testbench/CMakeLists.txt")
    add_subdirectory(testbench)
endif()
