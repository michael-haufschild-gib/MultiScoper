/*
    MultiScoper - Session recall with the editor open
    Hosts recall sessions and presets while the plugin window is open; the
    window must show what was recalled.
*/

#include "core/Oscillator.h"
#include "ui/layout/PaneComponent.h"
#include "ui/layout/sections/OptionsSection.h"

#include "MultiScoperTestFixtures.h"
#include "plugin/PluginEditor.h"

#include <gtest/gtest.h>

using namespace multiscoper;
using namespace multiscoper::test;

namespace
{

template <typename T>
T* findChildOfType(juce::Component& root)
{
    if (auto* match = dynamic_cast<T*>(&root))
        return match;
    for (auto* child : root.getChildren())
    {
        if (auto* match = child != nullptr ? findChildOfType<T>(*child) : nullptr)
            return match;
    }
    return nullptr;
}

size_t countShownOscillators(const MultiScoperPluginEditor& editor)
{
    size_t count = 0;
    for (const auto& pane : editor.getPaneComponents())
        count += pane->getOscillatorCount();
    return count;
}

} // namespace

// Bug caught: the editor read theme and display options only when it opened, so
// recalling a session with the window open kept showing the previous theme, grid,
// auto-scale, gain and layout while the processor ran the recalled ones.
TEST_F(MultiScoperPluginTestFixture, RecallingASessionWithTheEditorOpenShowsItsThemeOptionsAndOscillators)
{
    createEditor();
    pumpMessageQueue(20);
    auto& state = processor->getState();
    auto* options = findChildOfType<OptionsSection>(*editor);
    ASSERT_NE(options, nullptr);
    const bool grid = state.isShowGridEnabled();
    const bool autoScale = state.isAutoScaleEnabled();
    const float gainDb = state.getGainDb();
    const auto themeName = state.getThemeName();

    // The session the host will recall
    state.setThemeName("Classic Amber");
    state.setShowGridEnabled(!grid);
    state.setAutoScaleEnabled(!autoScale);
    state.setGainDb(-6.0f);
    state.setColumnLayout(ColumnLayout::Triple);
    ASSERT_FALSE(state.getOscillators().empty());
    Oscillator recalled;
    recalled.setName("Recalled");
    recalled.setPaneId(state.getOscillators().front().getPaneId());
    state.addOscillator(recalled);
    const auto recalledOscillatorCount = state.getOscillatorCount();
    juce::MemoryBlock session;
    processor->getStateInformation(session);

    // The user carries on, then the host recalls the session
    state.setThemeName(themeName);
    state.setShowGridEnabled(grid);
    state.setAutoScaleEnabled(autoScale);
    state.setGainDb(gainDb);
    state.setColumnLayout(ColumnLayout::Single);
    state.removeOscillator(recalled.getId());
    pumpMessageQueue(20);
    ASSERT_NE(state.getOscillatorCount(), recalledOscillatorCount);

    processor->setStateInformation(session.getData(), static_cast<int>(session.getSize()));
    pumpMessageQueue(20);

    EXPECT_EQ(processor->getThemeService().getCurrentTheme().name, "Classic Amber") << "the recalled theme is drawn";
    EXPECT_EQ(options->getCurrentThemeName(), "Classic Amber");
    EXPECT_EQ(options->isShowGridEnabled(), !grid);
    EXPECT_EQ(options->isAutoScaleEnabled(), !autoScale);
    EXPECT_FLOAT_EQ(options->getGainDb(), -6.0f);
    EXPECT_EQ(options->getColumnCount(), 3);
    EXPECT_EQ(countShownOscillators(*editor), recalledOscillatorCount);
}

// Bug caught: an editor that closed while still registered for restores is
// called after destruction on the next recall (crash), and the recall must still
// reach the processor with no window open.
TEST_F(MultiScoperPluginTestFixture, RecallAfterTheEditorClosesStillAppliesTheSession)
{
    createEditor();
    auto& state = processor->getState();
    state.setThemeName("Classic Amber");
    juce::MemoryBlock session;
    processor->getStateInformation(session);
    state.setThemeName("Light Mode");
    destroyEditor();

    processor->setStateInformation(session.getData(), static_cast<int>(session.getSize()));
    pumpMessageQueue(20);

    EXPECT_EQ(state.getThemeName(), "Classic Amber");
}
