/*
    MultiScoper - Plugin Editor Trigger Tests
    Triggered waveform mode: sidebar <-> timing engine <-> every waveform, including
    host state recall while the editor is open.
*/

#include "core/dsp/TimingEngine.h"

#include "MultiScoperTestFixtures.h"
#include "helpers/EditorFinders.h"
#include "plugin/PluginEditor.h"

#include <gtest/gtest.h>

using namespace multiscoper;
using namespace multiscoper::test;

class PluginEditorTriggerTest : public MultiScoperPluginTestFixture
{
};

TEST_F(PluginEditorTriggerTest, TimingSectionRestoresTriggeredModeEdgeAndLevelFromEngine)
{
    auto& timingEngine = processor->getTimingEngine();
    timingEngine.setWaveformTriggerMode(WaveformTriggerMode::FallingEdge);
    timingEngine.setTriggerThreshold(-0.3f);

    createEditor();

    auto* timingSection = findTimingSection(*editor);
    ASSERT_NE(timingSection, nullptr);
    EXPECT_EQ(timingSection->getWaveformMode(), WaveformMode::Triggered);
    EXPECT_EQ(timingSection->getTriggerEdge(), TriggerEdge::Falling);
    EXPECT_FLOAT_EQ(timingSection->getTriggerLevel(), -0.3f);

    // Restoring the sidebar must not rewrite the engine's edge.
    EXPECT_EQ(timingEngine.getConfig().triggerMode, WaveformTriggerMode::FallingEdge);

    const auto triggers = collectWaveformTriggers(*editor);
    ASSERT_FALSE(triggers.empty());
    for (const auto& trigger : triggers)
    {
        EXPECT_TRUE(trigger.enabled);
        EXPECT_EQ(trigger.edge, TriggerEdge::Falling);
        EXPECT_FLOAT_EQ(trigger.level, -0.3f);
    }
}

TEST_F(PluginEditorTriggerTest, SelectingTriggeredModeArmsEveryWaveformAndPersistsInEngine)
{
    createEditor();
    auto* timingSection = findTimingSection(*editor);
    ASSERT_NE(timingSection, nullptr);

    timingSection->setTriggerEdge(TriggerEdge::Both);
    timingSection->setTriggerLevel(0.2f);
    timingSection->setWaveformMode(WaveformMode::Triggered);
    pumpMessageQueue(20);

    const auto engineConfig = processor->getTimingEngine().getConfig();
    EXPECT_EQ(engineConfig.triggerMode, WaveformTriggerMode::BothEdges);
    EXPECT_FALSE(engineConfig.syncToPlayhead);
    EXPECT_FLOAT_EQ(engineConfig.triggerThreshold, 0.2f);

    auto const triggers = collectWaveformTriggers(*editor);
    ASSERT_FALSE(triggers.empty());
    for (const auto& trigger : triggers)
    {
        EXPECT_TRUE(trigger.enabled);
        EXPECT_EQ(trigger.edge, TriggerEdge::Both);
        EXPECT_FLOAT_EQ(trigger.level, 0.2f);
    }

    // Changing the edge while triggered retargets the engine and the waveforms.
    timingSection->setTriggerEdge(TriggerEdge::Rising);
    pumpMessageQueue(20);
    EXPECT_EQ(processor->getTimingEngine().getConfig().triggerMode, WaveformTriggerMode::RisingEdge);
    EXPECT_EQ(collectWaveformTriggers(*editor).front().edge, TriggerEdge::Rising);

    // Leaving Triggered disarms every waveform.
    timingSection->setWaveformMode(WaveformMode::FreeRunning);
    pumpMessageQueue(20);
    EXPECT_EQ(processor->getTimingEngine().getConfig().triggerMode, WaveformTriggerMode::None);
    for (const auto& trigger : collectWaveformTriggers(*editor))
        EXPECT_FALSE(trigger.enabled);
}

TEST_F(PluginEditorTriggerTest, HostStateRestoreWhileOpenUpdatesTimingSidebarAndWaveforms)
{
    createEditor();
    auto* timingSection = findTimingSection(*editor);
    ASSERT_NE(timingSection, nullptr);
    ASSERT_EQ(timingSection->getWaveformMode(), WaveformMode::FreeRunning);

    // Save a session whose timing uses a falling-edge trigger at -0.2. Writing the
    // engine directly leaves the open sidebar unaware, as a host-side change would.
    auto& timingEngine = processor->getTimingEngine();
    timingEngine.setWaveformTriggerMode(WaveformTriggerMode::FallingEdge);
    timingEngine.setTriggerThreshold(-0.2f);
    juce::MemoryBlock saved;
    processor->getStateInformation(saved);

    // Back to defaults, then the host recalls the session with the editor open.
    timingEngine.setConfig(EngineTimingConfig{});
    processor->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    ASSERT_EQ(timingEngine.getConfig().triggerMode, WaveformTriggerMode::FallingEdge);
    pumpMessageQueue(100); // The editor's 60 Hz timer delivers the restore notification

    EXPECT_EQ(timingSection->getWaveformMode(), WaveformMode::Triggered);
    EXPECT_EQ(timingSection->getTriggerEdge(), TriggerEdge::Falling);
    EXPECT_FLOAT_EQ(timingSection->getTriggerLevel(), -0.2f);

    const auto triggers = collectWaveformTriggers(*editor);
    ASSERT_FALSE(triggers.empty());
    for (const auto& trigger : triggers)
    {
        EXPECT_TRUE(trigger.enabled);
        EXPECT_EQ(trigger.edge, TriggerEdge::Falling);
    }
}

TEST_F(PluginEditorTriggerTest, TriggerEdgeChangeOutsideTriggeredModeLeavesEngineUntouched)
{
    createEditor();
    auto* timingSection = findTimingSection(*editor);
    ASSERT_NE(timingSection, nullptr);

    timingSection->setWaveformMode(WaveformMode::RestartOnNote);
    timingSection->setTriggerEdge(TriggerEdge::Falling);
    pumpMessageQueue(20);

    EXPECT_EQ(processor->getTimingEngine().getConfig().triggerMode, WaveformTriggerMode::Midi);

    // The remembered edge is used once Triggered is chosen.
    timingSection->setWaveformMode(WaveformMode::Triggered);
    pumpMessageQueue(20);
    EXPECT_EQ(processor->getTimingEngine().getConfig().triggerMode, WaveformTriggerMode::FallingEdge);
}
