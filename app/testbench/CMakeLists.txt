# Testbench: the real crew, audio and UI driven by a simulated aircraft instead of SimConnect.


# Simulated aircraft and flight scenario: pure Qt Core
add_library(vc_testbench_core STATIC
    SimulatedAircraft.cpp SimulatedAircraft.h
    FlightScenario.cpp FlightScenario.h
    FenixAircraft.cpp FenixAircraft.h)
target_include_directories(vc_testbench_core PUBLIC ..)
target_link_libraries(vc_testbench_core PUBLIC vc_application Qt6::Core)

vc_windows_resource(VC_TESTBENCH_RC virtualcrew-testbench "Virtual Crew Testbench")
qt_add_executable(virtualcrew-testbench WIN32
    main.cpp ListenMode.cpp ListenMode.h ${VC_TESTBENCH_RC}
    ControlPanel.cpp ControlPanel.h ScreenshotMode.cpp ScreenshotMode.h TimelineMode.cpp TimelineMode.h)
target_include_directories(virtualcrew-testbench PRIVATE ..)
target_compile_definitions(virtualcrew-testbench PRIVATE VC_VOICES_DIR="${VC_VOICES_DIR}")
target_link_libraries(virtualcrew-testbench PRIVATE
    vc_testbench_core vc_b38m vc_a32x vc_infra_audio vc_infra_persistence vc_infra_clock vc_infra_input vc_infra_logging vc_infra_speech vc_infra_web vc_presentation
    Qt6::Widgets)

# Tests of the simulated aircraft (the GoogleTest targets are declared before this folder is added)
if(TARGET GTest::gtest_main)
    add_executable(vc_testbench_tests SimulatedAircraftTests.cpp FlightScenarioTests.cpp)
    target_link_libraries(vc_testbench_tests PRIVATE vc_testbench_core GTest::gtest_main)
    include(GoogleTest)
    gtest_discover_tests(vc_testbench_tests DISCOVERY_MODE PRE_TEST DISCOVERY_TIMEOUT 60)
endif()
