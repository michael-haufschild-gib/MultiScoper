/*
    MultiScoper - Test Fixtures

    Provides standardized test fixtures for different testing scenarios:
    - MultiScoperPluginTestFixture: For tests requiring full plugin (processor + editor)
    - MultiScoperComponentTestFixture: For tests of isolated UI components
    - MultiScoperStateTestFixture: For tests of state/model classes
*/

#pragma once

#include "core/GlobalPreferences.h"
#include "core/InstanceRegistry.h"
#include "core/MemoryBudgetManager.h"
#include "core/ServiceContext.h"
#include "core/interfaces/IInstanceRegistry.h"
#include "ui/theme/IThemeService.h"
#include "ui/theme/ThemeManager.h"

#include "MultiScoperTestUtils.h"
#include "helpers/MockServices.h"
#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"
#include "rendering/PresetManager.h"
#include "rendering/ShaderRegistry.h"

#include <juce_events/juce_events.h>

#include <gtest/gtest.h>
#include <map>
#include <set>

namespace multiscoper::test
{

/// In-memory user preferences for processors built by tests that do not exercise them;
/// a test that changes preferences builds its own so the change cannot leak into others.
inline GlobalPreferences& inMemoryPreferences()
{
    static GlobalPreferences preferences{juce::File{}};
    return preferences;
}

/// The frame pacer for processors whose test does not own one. Fixtures that open editors
/// own theirs: a paint left in a shared pacer could hold the next test's frames.
inline FramePacer& sharedTestFramePacer()
{
    static FramePacer pacer;
    return pacer;
}

/// Construct a MultiScoperPluginProcessor for tests using the config ctor.
inline std::unique_ptr<MultiScoperPluginProcessor>
makeProcessor(IInstanceRegistry& registry, IThemeService& themeService, ShaderRegistry& shaderRegistry,
              PresetManager& presetManager, MemoryBudgetManager& memoryBudgetManager,
              GlobalPreferences& globalPreferences = inMemoryPreferences(),
              FramePacer& framePacer = sharedTestFramePacer())
{
    return std::make_unique<MultiScoperPluginProcessor>(
        PluginProcessorConfig{.instanceRegistry = registry,
                              .themeService = themeService,
                              .shaderRegistry = shaderRegistry,
                              .presetManager = presetManager,
                              .memoryBudgetManager = memoryBudgetManager,
                              .globalPreferences = globalPreferences,
                              .framePacer = framePacer});
}

// =============================================================================
// Test Fixtures
// =============================================================================

/**
 * Base fixture for tests that need the full JUCE plugin infrastructure.
 *
 * Owns service instances (InstanceRegistry, ThemeManager, ShaderRegistry) via
 * dependency injection. No singletons are used.
 *
 * Use this for:
 * - Tests involving MultiScoperPluginEditor
 * - Integration tests that need full plugin behavior
 * - Any test requiring real services
 */
class MultiScoperPluginTestFixture : public ::testing::Test
{
protected:
    void SetUp() override
    {
        // Per-fixture temp dirs so ThemeManager/PresetManager never touch the
        // real user-data directory — keeps the processor test isolated and
        // prevents cross-run state leaks.
        const auto tempRoot = juce::File::getSpecialLocation(juce::File::tempDirectory);
        themesTempDir_ = tempRoot.getChildFile("multiscoper_fixture_themes_" + juce::Uuid().toString());
        presetsTempDir_ = tempRoot.getChildFile("multiscoper_fixture_presets_" + juce::Uuid().toString());
        ASSERT_TRUE(themesTempDir_.createDirectory())
            << "Failed to create fixture themes dir: " << themesTempDir_.getFullPathName();
        ASSERT_TRUE(presetsTempDir_.createDirectory())
            << "Failed to create fixture presets dir: " << presetsTempDir_.getFullPathName();

        // Create owned service instances (no singletons)
        registry_ = std::make_unique<InstanceRegistry>();
        themeManager_ = std::make_unique<ThemeManager>(themesTempDir_);
        shaderRegistry_ = std::make_unique<ShaderRegistry>();
        presetManager_ = std::make_unique<PresetManager>(presetsTempDir_);
        memoryBudgetManager_ = std::make_unique<MemoryBudgetManager>();
        preferences_ = std::make_unique<GlobalPreferences>(juce::File{});

        // Create processor with owned services
        processor = multiscoper::test::makeProcessor(*registry_, *themeManager_, *shaderRegistry_, *presetManager_,
                                                     *memoryBudgetManager_, *preferences_, framePacer_);

        // Disable GPU rendering for headless test environment
        // OpenGL context operations crash without a real display/window
        processor->getState().setGpuRenderingEnabled(false);

        // Initialize audio processing (required for editor creation)
        processor->prepareToPlay(44100.0, 512);

        // Pump message queue to process any async registrations
        pumpMessageQueue(100);
    }

    void TearDown() override
    {
        // Destroy editor first (if exists)
        destroyEditor();

        // Pump to process cleanup callbacks
        pumpMessageQueue(50);

        // Destroy processor
        processor.reset();

        // Pump before destroying services
        pumpMessageQueue(50);

        // Destroy services in reverse order
        preferences_.reset();
        memoryBudgetManager_.reset();
        presetManager_.reset();
        shaderRegistry_.reset();
        themeManager_.reset();
        registry_.reset();

        // Final cleanup
        pumpMessageQueue(50);

        // Remove the per-fixture scratch dirs after services are gone.
        themesTempDir_.deleteRecursively();
        presetsTempDir_.deleteRecursively();
    }

    /**
     * Creates the plugin editor. Call this when you need to test editor functionality.
     * Note: Editor creation is deferred because some tests only need processor.
     */
    void createEditor()
    {
        destroyEditor();
        // Go through the host-facing entry point so processor->getActiveEditor()
        // tracks this editor exactly as it does inside a DAW.
        editor.reset(dynamic_cast<MultiScoperPluginEditor*>(processor->createEditorAndMakeActive()));
        ASSERT_NE(editor, nullptr);
        // Pump to let editor initialize
        pumpMessageQueue(100);
    }

    /**
     * Deletes the editor the way plugin wrappers do: tell the processor first so
     * it drops its active-editor pointer, then delete.
     */
    void destroyEditor()
    {
        if (editor == nullptr)
            return;
        if (processor != nullptr)
            processor->editorBeingDeleted(editor.get());
        editor.reset();
    }

    // Accessors for test code that needs direct service access
    InstanceRegistry& getRegistry() { return *registry_; }
    ThemeManager& getThemeManager() { return *themeManager_; }
    ShaderRegistry& getShaderRegistry() { return *shaderRegistry_; }
    MemoryBudgetManager& getMemoryBudgetManager() { return *memoryBudgetManager_; }

    // Per-fixture scratch dirs backing the theme/preset managers
    juce::File themesTempDir_;
    juce::File presetsTempDir_;

    // Owned services
    std::unique_ptr<InstanceRegistry> registry_;
    std::unique_ptr<ThemeManager> themeManager_;
    std::unique_ptr<ShaderRegistry> shaderRegistry_;
    std::unique_ptr<PresetManager> presetManager_;
    std::unique_ptr<MemoryBudgetManager> memoryBudgetManager_;
    std::unique_ptr<GlobalPreferences> preferences_;
    FramePacer framePacer_; // This test's own: paints must not hold another test's frames

    std::unique_ptr<MultiScoperPluginProcessor> processor;
    std::unique_ptr<MultiScoperPluginEditor> editor;
};

/**
 * Fixture for isolated UI component tests that don't need the full plugin.
 *
 * Uses complete mock implementations that properly track listeners and state.
 * Safe to use for components that don't bypass DI to access singletons.
 *
 * Use this for:
 * - Testing individual UI components in isolation
 * - Tests where you need to control/verify service interactions
 * - Tests that don't require MultiScoperPluginEditor
 */
class MultiScoperComponentTestFixture : public ::testing::Test
{
protected:
    void SetUp() override
    {
        // Per-fixture preset scratch dir so component tests that happen to
        // trigger preset operations cannot touch the real user presets dir.
        presetsTempDir_ = juce::File::getSpecialLocation(juce::File::tempDirectory)
                              .getChildFile("multiscoper_component_presets_" + juce::Uuid().toString());
        ASSERT_TRUE(presetsTempDir_.createDirectory())
            << "Failed to create component fixture presets dir: " << presetsTempDir_.getFullPathName();

        mockRegistry = std::make_unique<MockInstanceRegistry>();
        mockThemeService = std::make_unique<MockThemeService>();
        shaderRegistry_ = std::make_unique<ShaderRegistry>();
        presetManager_ = std::make_unique<PresetManager>(presetsTempDir_);
    }

    void TearDown() override
    {
        // Pump to process any pending callbacks
        pumpMessageQueue(50);

        presetManager_.reset();
        shaderRegistry_.reset();
        mockThemeService.reset();
        mockRegistry.reset();

        presetsTempDir_.deleteRecursively();
    }

    /**
     * Creates a ServiceContext from mock services.
     * Returns by value since ServiceContext is a simple struct of references.
     */
    ServiceContext createServiceContext()
    {
        return ServiceContext{.instanceRegistry = *mockRegistry,
                              .themeService = *mockThemeService,
                              .shaderRegistry = *shaderRegistry_,
                              .presetManager = *presetManager_,
                              .framePacer = framePacer_};
    }

    juce::File presetsTempDir_;
    std::unique_ptr<MockInstanceRegistry> mockRegistry;
    std::unique_ptr<MockThemeService> mockThemeService;
    std::unique_ptr<ShaderRegistry> shaderRegistry_;
    std::unique_ptr<PresetManager> presetManager_;
    FramePacer framePacer_;
};

/**
 * Fixture for state/model tests that don't need UI or services.
 *
 * Use this for:
 * - Testing MultiScoperState, Oscillator, Pane, etc.
 * - Pure logic tests without UI dependencies
 */
class MultiScoperStateTestFixture : public ::testing::Test
{
protected:
    void SetUp() override
    {
        // No special setup needed for state tests
    }

    void TearDown() override
    {
        // No special teardown
    }
};

/**
 * Fixture specifically for tests involving processor audio processing.
 *
 * Provides helper methods for audio buffer manipulation.
 */
class MultiScoperTestFixture : public MultiScoperPluginTestFixture
{
protected:
    juce::AudioBuffer<float> createTestBuffer(int numChannels, int numSamples, float value = 0.5f)
    {
        juce::AudioBuffer<float> buffer(numChannels, numSamples);
        for (int ch = 0; ch < numChannels; ++ch)
            for (int i = 0; i < numSamples; ++i)
                buffer.setSample(ch, i, value);
        return buffer;
    }

    juce::AudioBuffer<float> createSineBuffer(int numChannels, int numSamples, float frequency = 440.0f,
                                              float sampleRate = 44100.0f)
    {
        juce::AudioBuffer<float> buffer(numChannels, numSamples);
        for (int ch = 0; ch < numChannels; ++ch)
        {
            for (int i = 0; i < numSamples; ++i)
            {
                float sample =
                    std::sin(2.0f * juce::MathConstants<float>::pi * frequency * static_cast<float>(i) / sampleRate);
                buffer.setSample(ch, i, sample);
            }
        }
        return buffer;
    }

    void processAudio(juce::AudioBuffer<float>& buffer)
    {
        juce::MidiBuffer midi;
        processor->processBlock(buffer, midi);
    }
};

} // namespace multiscoper::test
