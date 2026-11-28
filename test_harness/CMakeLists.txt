# MultiScoper E2E Test Harness
# Standalone application for autonomous testing of the plugin
# Must be included from the main CMakeLists.txt as a subdirectory

cmake_minimum_required(VERSION 3.25)

# Build only for native architecture (not universal) to avoid linker issues
# with libraries that don't have x86_64 versions
if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "${CMAKE_SYSTEM_PROCESSOR}" CACHE STRING "" FORCE)
endif()

# httplib and nlohmann/json are defined in the parent CMakeLists.txt via CPM.
# Do NOT re-declare them here — version mismatches cause ODR violations.

# Test harness sources
set(TEST_HARNESS_SOURCES
    src/Main.cpp
    src/TestAudioGenerator.cpp
    src/TestTransport.cpp
    src/TestTrack.cpp
    src/TestDAW.cpp
    src/TestHttpServer.cpp
    src/TestHttpServerTransport.cpp
    src/TestHttpServerUI.cpp
    src/TestHttpServerUIKeyboard.cpp
    src/TestHttpServerScreenshot.cpp
    src/TestHttpServerState.cpp
    src/TestHttpServerStatePersistence.cpp
    src/TestHttpServerProject.cpp
    src/TestHttpServerWaveform.cpp
    src/TestHttpServerDiagnostic.cpp
    src/TestHttpServerPanes.cpp
    src/TestHttpServerMetrics.cpp
    src/TestHttpServerDAW.cpp
    src/TestElementRegistry.cpp
    src/TestUIController.cpp
    src/TestUIControllerForms.cpp
    src/TestUIControllerQueries.cpp
    src/TestUIControllerSimulation.cpp
    src/TestScreenshot.cpp
    src/TestLogCapture.cpp
    src/TestMetrics.cpp
)

# Add platform-specific sources
if(APPLE)
    list(APPEND TEST_HARNESS_SOURCES src/TestScreenshotMac.mm)
endif()

set(TEST_HARNESS_HEADERS
    include/TestAudioGenerator.h
    include/TestTransport.h
    include/TestTrack.h
    include/TestDAW.h
    include/TestHttpServer.h
    include/TestElementRegistry.h
    include/TestUIController.h
    include/TestScreenshot.h
    include/TestMetrics.h
    include/TestLogCapture.h
    include/TestableComponent.h
)

# Include shared source definitions
include(${CMAKE_SOURCE_DIR}/cmake/Sources.cmake)

# Create JUCE standalone application
juce_add_gui_app(MultiScoperTestHarness
    PRODUCT_NAME "MultiScoper Test Harness"
    COMPANY_NAME "MultiScoper"
    BUNDLE_ID "com.multiscoper.testharness"
)

# Add sources to the target.  The harness always needs the test-server
# sources so the Python E2E suite can drive the editor via HTTP; production
# plugin builds gate them behind MULTISCOPER_ENABLE_TEST_SERVER.
target_sources(MultiScoperTestHarness PRIVATE
    ${TEST_HARNESS_SOURCES}
    ${TEST_HARNESS_HEADERS}
    ${MULTISCOPER_SOURCES}
    ${MULTISCOPER_TEST_SERVER_SOURCES}
)

# Include directories
target_include_directories(MultiScoperTestHarness PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
)
target_include_directories(MultiScoperTestHarness SYSTEM PRIVATE ${httplib_SOURCE_DIR})

# Link against JUCE and libraries
target_link_libraries(MultiScoperTestHarness PRIVATE
    MultiScoperBinaryData
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_graphics
    juce::juce_core
    juce::juce_data_structures
    juce::juce_events
    juce::juce_audio_basics
    juce::juce_dsp
    $<$<BOOL:${MULTISCOPER_ENABLE_OPENGL}>:juce::juce_opengl>
    nlohmann_json::nlohmann_json
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
    MultiScoperStrictWarnings      # -Werror, as for the plugin
    MultiScoperWarningSuppressions # Must be after JUCE warnings to override
)

# Compile definitions
target_compile_definitions(MultiScoperTestHarness PRIVATE
    JUCE_STANDALONE_APPLICATION=1
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    TEST_HARNESS=1
    MULTISCOPER_ENABLE_TEST_SERVER=1
    # Route failed jasserts through juce::Logger (TestLogCapture) so the e2e suite
    # can fail the test that caused them (GET /diagnostic/assertions, conftest).
    JUCE_LOG_ASSERTIONS=1
    $<$<BOOL:${MULTISCOPER_ENABLE_OPENGL}>:MULTISCOPER_ENABLE_OPENGL=1>
)
