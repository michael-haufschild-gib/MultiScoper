/*
    MultiScoper - Oscillator List Item Tests
    Tests for the item-level OscillatorListItemComponent (construction, label binding).
*/

#include "core/Oscillator.h"
#include "core/interfaces/IInstanceRegistry.h"
#include "ui/components/InlineEditLabel.h"
#include "ui/components/MultiScoperButton.h"
#include "ui/components/SegmentedButtonBar.h"
#include "ui/panels/OscillatorListItem.h"
#include "ui/theme/ThemeManager.h"

#include "MultiScoperTestFixtures.h"
#include "MultiScoperTestUtils.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <gtest/gtest.h>

using namespace multiscoper;
using namespace multiscoper::test;

namespace
{

// Find the first child of the given type in parent. Returns nullptr if none.
template <typename T>
T* findChildOfType(juce::Component& parent)
{
    for (int i = 0; i < parent.getNumChildComponents(); ++i)
    {
        if (auto* typed = dynamic_cast<T*>(parent.getChildComponent(i)))
            return typed;
    }
    return nullptr;
}

struct ModeChoiceRecorder : OscillatorListItemComponent::Listener
{
    std::vector<ProcessingMode> modes;
    void oscillatorModeChanged(const OscillatorId& /*id*/, ProcessingMode mode) override { modes.push_back(mode); }
};

} // anonymous namespace

class OscillatorListItemTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        themeManager_ = std::make_unique<ThemeManager>();
        mockRegistry_ = std::make_unique<MockInstanceRegistry>();
    }

    void TearDown() override
    {
        pumpMessageQueue(50);
        mockRegistry_.reset();
        themeManager_.reset();
        pumpMessageQueue(50);
    }

    IThemeService& getThemeService() { return *themeManager_; }
    IInstanceRegistry& getRegistry() { return *mockRegistry_; }

    std::unique_ptr<ThemeManager> themeManager_;
    std::unique_ptr<MockInstanceRegistry> mockRegistry_;
};

TEST_F(OscillatorListItemTest, LabelUpdatesFromOscillator)
{
    Oscillator osc;
    osc.setName("Initial Name");

    OscillatorListItemComponent item(osc, getRegistry(), getThemeService());

    auto* nameLabel = findChildOfType<InlineEditLabel>(item);
    ASSERT_NE(nameLabel, nullptr);
    EXPECT_EQ(nameLabel->getText(), "Initial Name");

    osc.setName("Updated Name");
    item.updateFromOscillator(osc);

    EXPECT_EQ(nameLabel->getText(), "Updated Name");
}

TEST_F(OscillatorListItemTest, NameLabelIsVisibleOnConstruction)
{
    Oscillator osc;
    osc.setName("Visible Test");

    OscillatorListItemComponent item(osc, getRegistry(), getThemeService());

    auto* nameLabel = findChildOfType<InlineEditLabel>(item);
    ASSERT_NE(nameLabel, nullptr);
    EXPECT_TRUE(nameLabel->isVisible());
}

TEST_F(OscillatorListItemTest, SetListIndexRegistersDisplayPositionTestIds)
{
    Oscillator osc;
    osc.setOrderIndex(42); // Simulate an arbitrary underlying order index.

    OscillatorListItemComponent item(osc, getRegistry(), getThemeService());

    // Before setListIndex, the item has no testId (it is assigned by the list).
    EXPECT_FALSE(item.hasTestId());

    item.setListIndex(3);
    EXPECT_EQ(item.getTestId(), "sidebar_oscillators_item_3");

    // Reassigning to a new display position re-registers under the new id.
    item.setListIndex(7);
    EXPECT_EQ(item.getTestId(), "sidebar_oscillators_item_7");
}

// Bug caught: the expanded row laid out its mode chips at a fixed minimum width;
// with seven modes the chips overflowed the row at the default sidebar width and
// the last ones (Goniometer) were clipped and could not be clicked. At the
// minimum sidebar width even six chips overflowed.
TEST_F(OscillatorListItemTest, EveryModeChipFitsInsideTheRowAtSupportedSidebarWidths)
{
    Oscillator const osc;
    OscillatorListItemComponent item(osc, getRegistry(), getThemeService());
    item.setSelected(true);
    auto* chips = findChildOfType<SegmentedButtonBar>(item);
    ASSERT_NE(chips, nullptr);

    for (const int rowWidth : {262, 162}) // Default and minimum sidebar
    {
        item.setSize(rowWidth, OscillatorListItemComponent::EXPANDED_HEIGHT);
        ASSERT_TRUE(chips->isVisible());
        ASSERT_EQ(chips->getNumChildComponents(), NUM_PROCESSING_MODES);
        EXPECT_LE(chips->getRight(), item.getWidth()) << "row width " << rowWidth;
        for (auto const* chip : chips->getChildren())
        {
            EXPECT_GE(chip->getX(), 0) << "row width " << rowWidth;
            EXPECT_LE(chip->getRight(), chips->getWidth()) << "row width " << rowWidth;
            EXPECT_GE(chip->getWidth(), 16) << "a chip must stay wide enough for its icon";
        }
    }
}

// Bug caught: showing the oscillator's mode on its selected row went through the
// same path as a chip click, so every refresh re-reported the row's mode as a user
// choice, and a refresh holding an older mode wrote it back over a newer one.
TEST_F(OscillatorListItemTest, ShowingTheModeIsNotAUserChoiceButClickingAChipIs)
{
    Oscillator osc;
    OscillatorListItemComponent item(osc, getRegistry(), getThemeService());
    ModeChoiceRecorder recorder;
    item.addListener(&recorder);
    item.setSize(262, OscillatorListItemComponent::EXPANDED_HEIGHT);
    item.setSelected(true);

    osc.setProcessingMode(ProcessingMode::Mid);
    item.updateFromOscillator(osc);
    EXPECT_TRUE(recorder.modes.empty()) << "a refresh must not report a mode choice";

    auto* chips = findChildOfType<SegmentedButtonBar>(item);
    ASSERT_NE(chips, nullptr);
    MultiScoperButton* sideChip = nullptr;
    for (auto* child : chips->getChildren())
    {
        if (auto* chip = dynamic_cast<MultiScoperButton*>(child);
            chip != nullptr && chip->getButtonId() == static_cast<int>(ProcessingMode::Side))
            sideChip = chip;
    }
    ASSERT_NE(sideChip, nullptr);
    sideChip->triggerClick();

    ASSERT_EQ(recorder.modes.size(), 1u);
    EXPECT_EQ(recorder.modes.front(), ProcessingMode::Side);
    item.removeListener(&recorder);
}
