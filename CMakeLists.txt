cmake_minimum_required(VERSION 3.31)

# C and C++ everywhere; Objective-C++ only on Apple, for JUCE's Apple code and
# the .mm platform sources. Other platforms have no Objective-C++ compiler (on
# Windows CMake would pick MinGW's g++ and fail its compiler check).
project(MultiScoper VERSION 1.0.0 LANGUAGES C CXX)
if(APPLE)
    enable_language(OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Auto-install pre-commit hook during configure (if .git exists and hook is missing)
if(EXISTS "${CMAKE_SOURCE_DIR}/.git" AND EXISTS "${CMAKE_SOURCE_DIR}/scripts/pre-commit")
    if(NOT EXISTS "${CMAKE_SOURCE_DIR}/.git/hooks/pre-commit")
        file(CREATE_LINK
            "${CMAKE_SOURCE_DIR}/scripts/pre-commit"
            "${CMAKE_SOURCE_DIR}/.git/hooks/pre-commit"
            SYMBOLIC
        )
        message(STATUS "Installed pre-commit hook (symlink to scripts/pre-commit)")
    endif()
endif()

# MSVC reads sources and encodes narrow string literals in the system code page
# unless told otherwise. The sources are UTF-8 and hand narrow literals such as
# "\u2013 FPS" to juce::String::fromUTF8, so compile them as UTF-8, as Clang and GCC do.
add_compile_options("$<$<COMPILE_LANG_AND_ID:C,MSVC>:/utf-8>" "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/utf-8>")

# Windows-specific compile definitions
if(WIN32)
    add_compile_definitions(
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _CRT_SECURE_NO_WARNINGS
    )
endif()

# ============================================================================
# Compiler Cache (ccache) - Speeds up rebuilds by caching compiled objects
# Supports Ninja and Makefile generators. Install: brew install ccache (macOS)
# ============================================================================
find_program(CCACHE_EXECUTABLE ccache)
if(CCACHE_EXECUTABLE)
    message(STATUS "Found ccache: ${CCACHE_EXECUTABLE}")
    # Only set if not already defined (allows override via -D or CMakePresets.json)
    if(NOT DEFINED CMAKE_C_COMPILER_LAUNCHER)
        set(CMAKE_C_COMPILER_LAUNCHER "${CCACHE_EXECUTABLE}")
    endif()
    if(NOT DEFINED CMAKE_CXX_COMPILER_LAUNCHER)
        set(CMAKE_CXX_COMPILER_LAUNCHER "${CCACHE_EXECUTABLE}")
    endif()
else()
    message(STATUS "ccache not found - builds will not be cached")
    message(STATUS "  Install: brew install ccache (macOS) | apt install ccache (Linux)")
endif()

# Build universal binary for macOS (Intel + Apple Silicon)
if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Build architectures for macOS")
endif()

# Copy built plugins to system plugin directories (requires write permissions)
# Disabled by default for dev builds where ~/Library permissions may block the copy.
option(MULTISCOPER_COPY_PLUGIN_AFTER_BUILD "Copy built plugins to system plugin directories" ON)

# Option for OpenGL support
option(MULTISCOPER_ENABLE_OPENGL "Enable OpenGL context for GPU compositing" ON)

# Option for RealtimeSanitizer (requires Clang 18+)
# Detects real-time safety violations: allocations, locks, syscalls in audio thread
option(MULTISCOPER_ENABLE_RTSAN "Enable RealtimeSanitizer for real-time safety checking" OFF)

# Option for libFuzzer targets (requires mainline LLVM Clang, Linux-only in CI).
# AppleClang does NOT ship a working libFuzzer runtime. See fuzz/CMakeLists.txt
# and docs/decisions/010-fuzz-targets.md for the full rationale.
option(MULTISCOPER_BUILD_FUZZERS "Build libFuzzer targets (Linux + Clang only)" OFF)

# Option for Clang-Tidy Static Analysis
# Catches performance issues, bugs, and modernization opportunities
option(MULTISCOPER_ENABLE_CLANG_TIDY "Enable clang-tidy static analysis" OFF)

if(MULTISCOPER_ENABLE_CLANG_TIDY)
    find_program(CLANG_TIDY_EXE
        NAMES clang-tidy
        HINTS /opt/homebrew/opt/llvm/bin /usr/local/opt/llvm/bin
        DOC "Path to clang-tidy executable"
    )

    if(CLANG_TIDY_EXE)
        message(STATUS "Found clang-tidy: ${CLANG_TIDY_EXE}")
        # Checks and options are configured in .clang-tidy at project root.
        # WarningsAsErrors: '*' ensures all findings are errors.
        set(MULTISCOPER_CLANG_TIDY_CMD "${CLANG_TIDY_EXE}")
    else()
        message(WARNING "MULTISCOPER_ENABLE_CLANG_TIDY is ON but clang-tidy executable was not found in default path or Homebrew locations")
    endif()
endif()

# Lint suite (scripts/lint_suite.py): every whole-tree lint and its arguments.
# ctest runs each as a test labelled "lint", the lint target runs them all and
# CI's lint job runs the same file.
option(MULTISCOPER_ENABLE_LINT "Register the lint suite as ctest tests and in the lint target" ON)

# clang-tidy via ctest (CI runs it in the macOS build job). Off by default: every
# translation unit is parsed again.
option(MULTISCOPER_ENABLE_CLANG_TIDY_LINT "Enable clang-tidy lint CTest" OFF)
set(MULTISCOPER_CLANG_TIDY_LINT_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/scripts/clang_tidy_lint.py")

# Ruff (Python lint + format) via ctest; matches CI's Ruff step.
option(MULTISCOPER_ENABLE_PYTHON_LINT "Enable Ruff Python lint and format CTests" ON)

if(MULTISCOPER_ENABLE_LINT OR MULTISCOPER_ENABLE_CLANG_TIDY_LINT)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
endif()

if(MULTISCOPER_ENABLE_LINT)
    # FormatLint needs clang-format of the pinned LLVM major; say so up front.
    find_program(CLANG_FORMAT_EXECUTABLE clang-format)
    if(NOT CLANG_FORMAT_EXECUTABLE)
        message(STATUS "clang-format not found on PATH — FormatLint will report FAILED at ctest time. Install LLVM 23's (the pinned major, scripts/clang_tidy_lint.py LLVM_MAJOR): brew install clang-format (macOS) / pip install 'clang-format==23.*'")
    endif()
endif()

if(MULTISCOPER_ENABLE_PYTHON_LINT)
    # ruff.toml's required-version is the pin. uvx runs exactly that version
    # without a global install; a ruff on PATH must match it or Ruff refuses
    # to run, which fails the test with Ruff's own version message.
    file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/ruff.toml" _multiscoper_ruff_pin REGEX "^required-version")
    string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" MULTISCOPER_RUFF_VERSION "${_multiscoper_ruff_pin}")
    if(NOT MULTISCOPER_RUFF_VERSION)
        message(FATAL_ERROR "ruff.toml must pin Ruff with required-version = \"==X.Y.Z\"")
    endif()
    find_program(UVX_EXECUTABLE uvx)
    find_program(RUFF_EXECUTABLE ruff)
    if(UVX_EXECUTABLE)
        set(MULTISCOPER_RUFF_COMMAND ${UVX_EXECUTABLE} ruff@${MULTISCOPER_RUFF_VERSION})
    elseif(RUFF_EXECUTABLE)
        set(MULTISCOPER_RUFF_COMMAND ${RUFF_EXECUTABLE})
    else()
        message(STATUS "Neither uvx nor ruff found — PythonLint will FAIL at ctest time. Install: brew install uv, or pip install ruff==${MULTISCOPER_RUFF_VERSION}")
        set(MULTISCOPER_RUFF_COMMAND ruff)
    endif()
endif()

# Option for Code Coverage
option(MULTISCOPER_ENABLE_COVERAGE "Enable code coverage generation" OFF)

if(MULTISCOPER_ENABLE_COVERAGE)
    message(STATUS "Code Coverage Enabled")
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        add_compile_options(-fprofile-instr-generate -fcoverage-mapping)
        add_link_options(-fprofile-instr-generate -fcoverage-mapping)
    elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        add_compile_options(--coverage)
        add_link_options(--coverage)
    else()
        message(WARNING "Code coverage not supported for this compiler: ${CMAKE_CXX_COMPILER_ID}")
    endif()
endif()

# Fetch CPM.cmake
include(cmake/CPM.cmake)

# JUCE
CPMAddPackage(
    NAME JUCE
    GITHUB_REPOSITORY juce-framework/JUCE
    GIT_TAG 9.0.6
    OPTIONS "JUCE_BUILD_EXAMPLES OFF" "JUCE_BUILD_EXTRAS OFF"
)

# cpp-httplib
CPMAddPackage(
    NAME httplib
    GITHUB_REPOSITORY yhirose/cpp-httplib
    GIT_TAG v0.67.0
)

# nlohmann/json — official release tarball (≈110 KB) instead of a git clone of
# the full repository history; upstream documents this as the FetchContent path.
CPMAddPackage(
    NAME json
    VERSION 3.12.0
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
    SYSTEM YES # Third-party headers: their warnings are not ours (ADR-006, D27)
)

# CLAP format support via clap-juce-extensions
# Pinned to a specific commit for reproducible builds.
# Tagged releases (0.24.0-0.26.0) predate JUCE 9 support (upstream #178, #183);
# main tracks JUCE 9. Pin: 2026-11-17 (clap 1.2.10, upstream #197).
CPMAddPackage(
    NAME clap-juce-extensions
    GITHUB_REPOSITORY free-audio/clap-juce-extensions
    GIT_TAG 3837f4a6ed2ab0ba46aba69ae5b7041c7c64ce74
)

# Include source file definitions
include(cmake/Sources.cmake)

# Define the plugin
juce_add_plugin(MultiScoper
    COMPANY_NAME "MultiScoper"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${MULTISCOPER_COPY_PLUGIN_AFTER_BUILD}
    PLUGIN_MANUFACTURER_CODE Msco
    PLUGIN_CODE MSc1
    FORMATS AU VST3 Standalone
    PRODUCT_NAME "MultiScoper"
    BUNDLE_ID "com.multiscoper.MultiScoper"
    VST3_CATEGORIES "Fx" "Analyzer"
    AU_MAIN_TYPE "kAudioUnitType_Effect"
)

# Enable CLAP format via clap-juce-extensions
clap_juce_extensions_plugin(
    TARGET MultiScoper
    CLAP_ID "com.multiscoper.MultiScoper"
    CLAP_FEATURES "audio-effect" "analyzer" "visualizer"
)

# Binary resources (SVG icons from icomoon)
juce_add_binary_data(MultiScoperBinaryData
    HEADER_NAME "BinaryData.h"
    NAMESPACE BinaryData
    SOURCES
        resources/icomoon/SVG/bin.svg
        resources/icomoon/SVG/cog.svg
        resources/icomoon/SVG/eye.svg
        resources/icomoon/SVG/eye-blocked.svg
        resources/icomoon/SVG/cross.svg
        resources/icomoon/SVG/checkmark.svg
        resources/icomoon/SVG/stats-bars.svg
        resources/icomoon/SVG/pause2.svg
        resources/icomoon/SVG/play3.svg
        resources/icomoon/SVG/redo.svg
        resources/shaders/stroke.vert
        resources/shaders/basic.frag
        resources/shaders/neon_glow.frag
        resources/shaders/dual_outline.frag
        resources/shaders/gradient_fill.vert
        resources/shaders/gradient_fill.frag
        resources/fonts/PTRootUI-Light.ttf
        resources/fonts/PTRootUI-Regular.ttf
        resources/fonts/PTRootUI-Medium.ttf
        resources/fonts/PTRootUI-Bold.ttf
        resources/fonts/OFL.txt
)

# Source files
target_sources(MultiScoper PRIVATE ${MULTISCOPER_SOURCES})

# Test-server (HTTP automation endpoint inside the plugin). OFF for ship
# builds — a release binary must NOT start an HTTP server on port 9876.
# The standalone test harness builds this in via its own CMakeLists.
option(MULTISCOPER_ENABLE_TEST_SERVER
    "Compile the PluginTestServer into the plugin (Standalone HTTP API on port 9876). Disable for release." OFF)

if(MULTISCOPER_ENABLE_TEST_SERVER)
    target_sources(MultiScoper PRIVATE ${MULTISCOPER_TEST_SERVER_SOURCES})
    target_compile_definitions(MultiScoper PRIVATE MULTISCOPER_ENABLE_TEST_SERVER=1)
endif()

# Include directories
target_include_directories(MultiScoper
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_include_directories(MultiScoper SYSTEM PRIVATE ${httplib_SOURCE_DIR})

# JUCE compile definitions
# Note: JUCE_DISPLAY_SPLASH_SCREEN removed - JUCE 8+ no longer uses splash screen
target_compile_definitions(MultiScoper
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_REPORT_APP_USAGE=0
        JUCE_STRICT_REFCOUNTEDPOINTER=1
        $<$<BOOL:${MULTISCOPER_ENABLE_OPENGL}>:MULTISCOPER_ENABLE_OPENGL=1>
)

# Strict warnings — applied via interface library so only project targets link it.
# JUCE's module sources compile inside the targets that link a module, so they get
# these flags too; the end of this file makes their warnings non-fatal.
add_library(MultiScoperStrictWarnings INTERFACE)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(MultiScoperStrictWarnings INTERFACE -Wall -Wextra -Wpedantic -Werror)
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(MultiScoperStrictWarnings INTERFACE -Wall -Wextra -Wpedantic -Werror)
elseif(MSVC)
    target_compile_options(MultiScoperStrictWarnings INTERFACE /W4 /WX)
endif()

# Define interface library for warning suppressions to ensure they come last
add_library(MultiScoperWarningSuppressions INTERFACE)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(MultiScoperWarningSuppressions INTERFACE
        -Wno-unknown-warning-option
        -Wno-nontrivial-memcall
        -Wno-nontrivial-memaccess
        -Wno-switch-enum
    )
endif()

# Link JUCE modules
target_link_libraries(MultiScoper
    PRIVATE
        MultiScoperBinaryData
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_graphics
        juce::juce_gui_basics
        juce::juce_gui_extra
        juce::juce_core
        juce::juce_data_structures
        juce::juce_events
        juce::juce_dsp
        nlohmann_json::nlohmann_json
        $<$<BOOL:${MULTISCOPER_ENABLE_OPENGL}>:juce::juce_opengl>
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
        MultiScoperStrictWarnings      # -Werror for project code
        MultiScoperWarningSuppressions # Must be after JUCE warnings to override
)

# Enable Clang thread-safety analysis ONLY on InstanceRegistry.cpp.
# Applied per-source rather than globally because types not yet annotated
# with capability/guarded_by would produce false negatives if -Wthread-safety
# fired against them. Expand this list as more types adopt multiscoper::Mutex.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set_source_files_properties(
        ${CMAKE_CURRENT_SOURCE_DIR}/src/core/InstanceRegistry.cpp
        PROPERTIES
            COMPILE_OPTIONS "-Wthread-safety;-Wthread-safety-analysis;-Werror=thread-safety"
    )
endif()

# Apply clang-tidy only to our source files (excluding JUCE)
if(MULTISCOPER_CLANG_TIDY_CMD)
    get_target_property(MULTISCOPER_ALL_SOURCES MultiScoper SOURCES)
    foreach(source ${MULTISCOPER_ALL_SOURCES})
        # Only check files in src/ (handles relative and absolute paths)
        if(source MATCHES "^src/" OR source MATCHES "^${CMAKE_CURRENT_SOURCE_DIR}/src/")
             set_source_files_properties(${source} PROPERTIES CXX_CLANG_TIDY "${MULTISCOPER_CLANG_TIDY_CMD}")
        endif()
    endforeach()
endif()

# lint target: the lint suite, Ruff and (when enabled) clang-tidy in one command.
# Usage: cmake --build --preset dev --target lint
set(MULTISCOPER_LINT_COMMANDS "")
if(MULTISCOPER_ENABLE_LINT)
    list(APPEND MULTISCOPER_LINT_COMMANDS COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/lint_suite.py)
endif()
if(MULTISCOPER_ENABLE_PYTHON_LINT)
    list(APPEND MULTISCOPER_LINT_COMMANDS
        COMMAND ${MULTISCOPER_RUFF_COMMAND} check .
        COMMAND ${MULTISCOPER_RUFF_COMMAND} format --check .)
endif()
if(MULTISCOPER_ENABLE_CLANG_TIDY_LINT)
    list(APPEND MULTISCOPER_LINT_COMMANDS
        COMMAND ${Python3_EXECUTABLE} ${MULTISCOPER_CLANG_TIDY_LINT_SCRIPT}
            --root ${CMAKE_CURRENT_SOURCE_DIR} --build-dir ${CMAKE_CURRENT_BINARY_DIR} --paths src)
endif()
if(MULTISCOPER_LINT_COMMANDS)
    add_custom_target(lint ${MULTISCOPER_LINT_COMMANDS}
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        COMMENT "Running the lint suite"
        VERBATIM
        USES_TERMINAL
    )
endif()

# Suppress warnings from JUCE third-party dependencies (Harfbuzz, VST3 SDK)
# Handled by MultiScoperWarningSuppressions interface library above

# RealtimeSanitizer flags (LLVM Clang 20+ only - not Apple Clang, not Ubuntu's packaged Clang)
# Catches allocations, mutex locks, and blocking syscalls in audio thread
# Note: RTSan is only used for testing (MultiScoperTests target), not for plugin builds.
# Plugin targets (VST3, AU, Standalone) are shared libraries that have complex
# linking requirements with RTSan that are not worth the effort to maintain.
if(MULTISCOPER_ENABLE_RTSAN)
    # Check for LLVM Clang (not AppleClang) version 20+
    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 20)
        message(STATUS "RealtimeSanitizer enabled (Clang ${CMAKE_CXX_COMPILER_VERSION})")
        # Compile with RTSan instrumentation for the shared code library
        target_compile_options(MultiScoper PRIVATE -fsanitize=realtime)
        target_link_options(MultiScoper PRIVATE -fsanitize=realtime)
    else()
        message(WARNING "RealtimeSanitizer requires LLVM Clang 20+. Current compiler: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
    endif()
endif()

# Tests
option(MULTISCOPER_BUILD_TESTS "Build unit tests" ON)

if(MULTISCOPER_BUILD_TESTS)
    include(cmake/Tests.cmake)
endif()

# E2E Test Harness (optional)
option(MULTISCOPER_BUILD_TEST_HARNESS "Build E2E test harness application" OFF)

if(MULTISCOPER_BUILD_TEST_HARNESS)
    add_subdirectory(test_harness)
endif()

# libFuzzer targets (optional, Clang + Linux only — AppleClang is not supported).
# See fuzz/CMakeLists.txt and docs/decisions/010-fuzz-targets.md.
if(MULTISCOPER_BUILD_FUZZERS)
    add_subdirectory(fuzz)
endif()

# Google Benchmark microbenchmarks (optional developer tool / CI artifact).
# NO regression gate — see docs/decisions/012-benchmarks-no-regression-gate.md.
option(MULTISCOPER_BUILD_BENCHMARKS "Build Google Benchmark microbenchmarks" OFF)

if(MULTISCOPER_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()

# JUCE module sources: warnings shown, never fatal. Linking a JUCE module compiles
# its sources inside the linking target, under that target's MultiScoperStrictWarnings
# -Werror; but their warnings are JUCE's to fix (GCC 13 reports -Wdangling-reference
# in juce_LookAndFeel_V2.cpp), so -Werror stays with the project's own code.
file(GLOB MULTISCOPER_JUCE_MODULE_SOURCES
    "${JUCE_SOURCE_DIR}/modules/*/*.c"
    "${JUCE_SOURCE_DIR}/modules/*/*.cpp"
    "${JUCE_SOURCE_DIR}/modules/*/*.mm"
)
set(MULTISCOPER_JUCE_CONSUMERS MultiScoper)
foreach(consumer MultiScoperTests MultiScoperTestHarness MultiScoperBenchmarks fuzz_multiscoper_state_fromxml)
    if(TARGET ${consumer})
        list(APPEND MULTISCOPER_JUCE_CONSUMERS ${consumer})
    endif()
endforeach()
# TARGET_DIRECTORY: each consumer's directory scope (fuzz, benchmarks and the
# harness are subdirectories).
set_source_files_properties(${MULTISCOPER_JUCE_MODULE_SOURCES}
    TARGET_DIRECTORY ${MULTISCOPER_JUCE_CONSUMERS}
    PROPERTIES COMPILE_OPTIONS "$<IF:$<CXX_COMPILER_ID:MSVC>,/WX-,-Wno-error>"
)
