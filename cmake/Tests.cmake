# MultiScoper Test Configuration
# Defines the MultiScoperTests executable, test sources, lint test targets,
# and test harness build option.

enable_testing()

# Third-party packages are SYSTEM: their headers are not ours to warn about or lint.
CPMAddPackage(
    NAME googletest
    GITHUB_REPOSITORY google/googletest
    GIT_TAG v1.18.0
    SYSTEM YES
)

# rapidcheck — property-based testing, test-only dependency.
#
# Rapidcheck is linked only into MultiScoperTests (see target_link_libraries below).
# Plugin artifacts (VST3 / AU / CLAP / Standalone), the fuzzer subtree, RTSan
# builds, and the release preset do NOT fetch or link rapidcheck.
#
# Pinned to a commit SHA because upstream does not publish semver tags.
# See docs/decisions/006-dependency-pinning.md (policy) and
# docs/decisions/011-property-based-dsp-tests.md (scope and review cadence).
#
# Pin date: 2026-10 (emil-e/rapidcheck HEAD, PR #348).
# Review cadence: quarterly, per docs/decisions/006-dependency-pinning.md.
CPMAddPackage(
    NAME rapidcheck
    GITHUB_REPOSITORY emil-e/rapidcheck
    GIT_TAG 2c3c4365aca21ef4e612768fdc95b1ce8b39a651
    OPTIONS "RC_ENABLE_GTEST ON"
    SYSTEM YES
)

# Test source files
set(MULTISCOPER_TEST_SOURCES
    # Signal processor tests
    tests/test_signal_processor.cpp
    tests/test_signal_processor_edge.cpp
    tests/test_signal_processor_stereo_mode.cpp
    tests/test_trigger_locator.cpp
    tests/test_stereo_field.cpp
    tests/test_goniometer_geometry.cpp
    tests/test_color_space.cpp
    tests/test_gpu_fallback.cpp
    tests/test_editor_session_recall.cpp
    tests/test_theme_editor_entry.cpp
    tests/test_waveform_component_goniometer.cpp
    tests/test_trigger_indicator.cpp
    tests/test_waveform_lanes.cpp
    tests/test_trace_band.cpp
    tests/test_frame_pacer.cpp
    tests/test_opengl_lifecycle_manager.cpp
    tests/test_waveform_presenter_goniometer.cpp
    tests/test_plugin_editor_trigger.cpp

    # Core entity tests - split for better isolation
    tests/test_source_id.cpp
    tests/test_source_activity.cpp
    tests/test_instance_registry_crud.cpp
    tests/test_instance_registry_sync.cpp
    tests/test_instance_registry_lifecycle.cpp
    tests/test_instance_registry_dispatcher.cpp
    tests/test_plugin_processor_lifecycle.cpp
    tests/test_plugin_processor_state.cpp
    tests/test_plugin_processor_state_race.cpp
    tests/test_plugin_processor_audio.cpp

    # Capture buffer tests - split for better isolation
    tests/test_capture_buffer_core.cpp
    tests/test_capture_buffer_metadata.cpp
    tests/test_capture_buffer_threading.cpp
    tests/test_capture_buffer_concurrent.cpp
    tests/test_capture_buffer_integrity.cpp
    tests/test_capture_buffer_lifecycle.cpp
    tests/test_audio_buffer_thread_safety.cpp

    # Oscillator and pane tests
    tests/test_pane_drag_state.cpp
    tests/test_oscillator_core.cpp
    tests/test_oscillator_dsp.cpp
    tests/test_pane.cpp
    tests/test_theme_manager_crud.cpp
    tests/test_theme_manager_apply.cpp
    tests/test_theme_manager_persistence.cpp
    tests/test_theme_accessibility.cpp
    tests/test_button_contrast_regression.cpp

    # State persistence tests - split for better isolation
    tests/test_state_persistence_save.cpp
    tests/test_state_persistence_load.cpp
    tests/test_state_persistence_migration.cpp
    tests/test_state_persistence_edge.cpp

    # Timing tests
    tests/test_timing_config.cpp
    tests/test_timing_config_edge.cpp
    tests/test_timing_config_serialization.cpp
    tests/test_timing_config_validation.cpp
    tests/test_timing_engine.cpp
    tests/test_timing_engine_trigger.cpp
    tests/test_timing_engine_host.cpp
    tests/test_timing_engine_host_edge.cpp
    tests/test_timing_engine_serialization.cpp
    tests/test_timing_engine_serialization_edge.cpp
    tests/test_timing_engine_listeners.cpp

    # Analysis tests
    tests/test_analysis_engine.cpp
    tests/test_transient_detector.cpp

    # Rendering and config tests
    tests/test_stats_overlay.cpp
    tests/test_capture_quality_config.cpp
    tests/test_capture_quality_config_edge.cpp
    tests/test_decimating_capture_buffer.cpp
    tests/test_decimating_capture_buffer_edge.cpp
    tests/test_decimating_capture_buffer_reclamation.cpp
    tests/test_decimating_capture_buffer_concurrent.cpp
    tests/test_memory_budget_manager.cpp
    tests/test_memory_budget_manager_edge.cpp

    # UI component tests - split for better isolation
    tests/test_spring_physics.cpp
    tests/test_spring_interaction.cpp
    tests/test_spring_edge.cpp
    tests/test_animation_settings_validation.cpp
    tests/test_animation_settings_persistence.cpp
    tests/test_surface_style.cpp
    tests/test_spring_animation.cpp
    tests/test_spring_wall_clock.cpp
    tests/test_ripple_manager.cpp

    # UI behavior tests
    tests/test_timing_calculations.cpp
    tests/test_add_oscillator_dialog.cpp
    tests/test_accordion_sections_e2e.cpp
    tests/test_sidebar_theme_population.cpp
    tests/test_sidebar_component.cpp
    tests/test_status_bar_component.cpp
    tests/test_preset_manager.cpp
    tests/test_shaders.cpp
    tests/test_trace_styles.cpp
    tests/test_interface_preferences.cpp
    tests/test_plugin_factory.cpp
    tests/test_effect_chain.cpp
    tests/test_single_shader_effects.cpp
    tests/test_trails_effect.cpp
    tests/test_framebuffer_pool.cpp
    tests/test_waveform_presenter.cpp
    tests/test_waveform_frames.cpp
    tests/test_performance_metrics.cpp
    tests/test_timing_presenter.cpp
    tests/test_pane_layout.cpp
    tests/test_pane_layout_edge_cases.cpp
    tests/test_pane_layout_edge.cpp
    tests/test_pane_body.cpp
    tests/test_history_scrollback.cpp
    tests/test_pane_action_bar.cpp
    tests/test_pane_header.cpp
    tests/test_config_structs.cpp

    # Coverage initiative tests
    tests/test_window_layout.cpp
    tests/test_coordinator_lifecycle.cpp
    tests/test_coordinator_events.cpp
    tests/test_coordinator_state.cpp
    tests/test_visual_config_validation.cpp
    tests/test_visual_config_application.cpp
    tests/test_visual_config_presets.cpp
    tests/test_plugin_editor.cpp

    # UI component widget tests
    tests/test_multiscoper_button.cpp
    tests/test_multiscoper_toggle.cpp
    tests/test_multiscoper_dropdown.cpp
    tests/test_multiscoper_dropdown_callbacks.cpp
    tests/test_multiscoper_accordion.cpp
    tests/test_multiscoper_checkbox.cpp
    tests/test_multiscoper_colorpicker.cpp
    tests/test_multiscoper_colorswatches.cpp
    tests/test_multiscoper_modal.cpp
    tests/test_multiscoper_slider.cpp
    tests/test_multiscoper_textfield.cpp
    tests/test_oscillator_list_component.cpp
    tests/test_oscillator_list_item.cpp
    tests/test_section_header.cpp
    tests/test_multiscoper_look_and_feel.cpp
    tests/test_oscillator_color_dialog.cpp
    tests/test_oscillator_config_dialog.cpp
    tests/test_pane_closing_bug.cpp
    tests/test_pane_selector.cpp
    tests/test_select_pane_dialog.cpp
    tests/test_dialog_manager.cpp
    tests/test_dialog_tab_order.cpp
    tests/test_oscillator_panel_controller.cpp
    tests/test_key_passthrough.cpp

    # Concurrency primitives
    tests/test_seqlock.cpp
    tests/test_seqlock_try_read.cpp
    tests/test_mutex_annotations.cpp

    # UI logic controllers
    tests/test_magnetic_snap_controller.cpp

    # MultiScoperState unit tests
    tests/test_multiscoper_state.cpp

    # Schema migration framework and fixture-driven end-to-end migrations
    tests/test_schema_migration.cpp
    tests/test_multiscoper_state_migration.cpp

    # Integration tests
    tests/test_state_integration.cpp
    tests/test_processor_integration.cpp
    tests/test_cross_session_source_binding.cpp

    # Global preferences
    tests/test_global_preferences.cpp

    # Plugin processor edge cases
    tests/test_plugin_processor_edge.cpp

    # Instance registry stress tests
    tests/test_instance_registry_stress.cpp

    # Performance benchmarks
    tests/test_performance_benchmarks.cpp

    # Property-based DSP tests (rapidcheck). See ADR-011.
    tests/test_signal_processor_properties.cpp
    tests/test_timing_engine_properties.cpp
    tests/test_decimating_capture_buffer_properties.cpp
    tests/test_shared_capture_buffer_properties.cpp
)

add_executable(MultiScoperTests
    tests/test_main.cpp
    ${MULTISCOPER_TEST_SOURCES}

    # Test Harness Dependencies
    test_harness/src/TestElementRegistry.cpp

    # Source files (from Sources.cmake)
    ${MULTISCOPER_SOURCES}
)

target_include_directories(MultiScoperTests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/helpers
        ${CMAKE_CURRENT_SOURCE_DIR}/test_harness/include
)
target_include_directories(MultiScoperTests SYSTEM PRIVATE ${httplib_SOURCE_DIR})

target_link_libraries(MultiScoperTests
    PRIVATE
        MultiScoperBinaryData
        GTest::gtest_main  # gtest_main already includes gtest
        rapidcheck
        rapidcheck_gtest   # property-based testing adapter (ADR-011)
        juce::juce_core
        juce::juce_data_structures
        juce::juce_graphics
        juce::juce_gui_basics
        juce::juce_gui_extra
        juce::juce_events
        juce::juce_audio_basics
        juce::juce_audio_devices
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_dsp
        nlohmann_json::nlohmann_json
        $<$<BOOL:${MULTISCOPER_ENABLE_OPENGL}>:juce::juce_opengl>
        # The plugin's warning set: the product sources compiled into this binary
        # must fail here exactly as they fail in the plugin build.
        juce::juce_recommended_warning_flags
        MultiScoperStrictWarnings
        MultiScoperWarningSuppressions
)

# Apply clang-tidy to test sources
if(MULTISCOPER_CLANG_TIDY_CMD)
    get_target_property(TEST_SOURCES MultiScoperTests SOURCES)
    foreach(source ${TEST_SOURCES})
        if(source MATCHES "^src/" OR source MATCHES "^tests/" OR source MATCHES "^${CMAKE_CURRENT_SOURCE_DIR}/src/" OR source MATCHES "^${CMAKE_CURRENT_SOURCE_DIR}/tests/")
             set_source_files_properties(${source} PROPERTIES CXX_CLANG_TIDY "${MULTISCOPER_CLANG_TIDY_CMD}")
        endif()
    endforeach()
endif()

target_compile_definitions(MultiScoperTests
    PRIVATE
        JUCE_STANDALONE_APPLICATION=1
        # The test runner owns the message thread, so tests pump it themselves
        # (pumpMessageQueue -> MessageManager::runDispatchLoopUntil). Without this,
        # timers and callAsync never run in unit tests. Product targets keep JUCE's
        # default of 0; no product code uses modal loops.
        JUCE_MODAL_LOOPS_PERMITTED=1
        # Route failed jasserts through juce::Logger so tests/helpers/JuceAssertionGuard.h
        # fails the running test instead of printing a line nobody reads.
        JUCE_LOG_ASSERTIONS=1
        JUCE_USE_CURL=0
        JUCE_WEB_BROWSER=0
        MULTISCOPER_ENABLE_TEST_IDS=1
        $<$<BOOL:${MULTISCOPER_ENABLE_OPENGL}>:MULTISCOPER_ENABLE_OPENGL=1>
)

# Apply RTSan to tests (tests are executables, not shared libraries)
if(MULTISCOPER_ENABLE_RTSAN AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 20)
    target_compile_options(MultiScoperTests PRIVATE -fsanitize=realtime)
    target_link_options(MultiScoperTests PRIVATE -fsanitize=realtime)
endif()

include(GoogleTest)
# Per-test TIMEOUT is generous by design. CTestCostData shows every test
# normally finishes well under 1s, but ctest re-invokes the MultiScoperTests
# binary 1900+ times per suite run. On macOS that occasionally produces
# multi-second startup stalls (Spotlight re-index / Gatekeeper verify /
# stdout pipe buffering under pressure). A tight 30s ceiling was turning
# those transient stalls into flaky CI failures on tests that complete in
# milliseconds when run individually. 60s still surfaces real hangs while
# tolerating the macOS cold-launch tax. Do not raise this further without
# data — the goal is flake tolerance, not hiding slow tests.
gtest_discover_tests(MultiScoperTests
    DISCOVERY_TIMEOUT 30
    PROPERTIES TIMEOUT 60
)

# ============================================================================
# Lint Test Targets
# ============================================================================

# One test per lint in scripts/lint_suite.py, which holds each lint and its
# arguments; the lint target and CI's lint job run the same file.
if(MULTISCOPER_ENABLE_LINT)
    set(MULTISCOPER_LINT_SUITE ${CMAKE_CURRENT_SOURCE_DIR}/scripts/lint_suite.py)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${MULTISCOPER_LINT_SUITE})
    execute_process(
        COMMAND ${Python3_EXECUTABLE} ${MULTISCOPER_LINT_SUITE} --list
        OUTPUT_VARIABLE MULTISCOPER_LINTS
        OUTPUT_STRIP_TRAILING_WHITESPACE
        COMMAND_ERROR_IS_FATAL ANY
    )
    string(REGEX REPLACE "[\r\n]+" ";" MULTISCOPER_LINTS "${MULTISCOPER_LINTS}")
    foreach(lint IN LISTS MULTISCOPER_LINTS)
        add_test(NAME ${lint} COMMAND ${Python3_EXECUTABLE} ${MULTISCOPER_LINT_SUITE} --only ${lint})
        set_tests_properties(${lint} PROPERTIES LABELS "lint")
    endforeach()
endif()

# Ruff — Python lint and formatting, both errors (see ruff.toml for the pin).
if(MULTISCOPER_ENABLE_PYTHON_LINT)
    add_test(NAME PythonLint
        COMMAND ${MULTISCOPER_RUFF_COMMAND} check .
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )
    add_test(NAME PythonFormatLint
        COMMAND ${MULTISCOPER_RUFF_COMMAND} format --check .
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )
    set_tests_properties(PythonLint PythonFormatLint PROPERTIES LABELS "lint")
endif()

# clang-tidy check — opt-in because it is slow (every translation unit is parsed
# again: about 30 min for the whole tree on a laptop at 2 jobs).
# Enable via `cmake --preset dev -DMULTISCOPER_ENABLE_CLANG_TIDY_LINT=ON`
# then `ctest --preset dev -R ClangTidy`. CI's clang-tidy step (macOS build job)
# lints src only, to fit the runner's time; this test also covers include, tests
# and test_harness.
if(MULTISCOPER_ENABLE_CLANG_TIDY_LINT)
    add_test(NAME ClangTidyLint
        COMMAND ${Python3_EXECUTABLE} ${MULTISCOPER_CLANG_TIDY_LINT_SCRIPT}
            --root ${CMAKE_CURRENT_SOURCE_DIR}
            --build-dir ${CMAKE_CURRENT_BINARY_DIR}
            --paths include src tests test_harness
            --jobs 2
    )
    set_tests_properties(ClangTidyLint PROPERTIES LABELS "lint;slow" TIMEOUT 3600)
endif()
