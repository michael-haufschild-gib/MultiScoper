/*
    MultiScoper - E2E Tests for Accordion Sidebar Sections
    Verifies MultiScoperAccordionSection and OptionsSection behavior
*/

#include "core/dsp/TimingConfig.h"
#include "ui/components/MultiScoperAccordion.h"
#include "ui/components/MultiScoperToggle.h"
#include "ui/layout/sections/DynamicHeightContent.h"
#include "ui/layout/sections/OptionsSection.h"
#include "ui/layout/sections/TimingSidebarSection.h"
#include "ui/theme/ThemeManager.h"

#include "TestElementRegistry.h"

#include <array>
#include <gtest/gtest.h>
#include <vector>

using namespace multiscoper;

// ============================================================================
// MultiScoperAccordionSection Tests
// ============================================================================

class AccordionSectionTest : public ::testing::Test
{
protected:
    IThemeService& getThemeService() { return *themeManager_; }
    ThemeManager& getThemeManager() { return *themeManager_; }

    void SetUp() override
    {
        themeManager_ = std::make_unique<ThemeManager>();
        section_ = std::make_unique<MultiScoperAccordionSection>(getThemeService(), "Test Section", "test_section");
        content_ = std::make_unique<juce::Component>();
        content_->setSize(200, 100);
    }

    void TearDown() override
    {
        section_.reset();
        content_.reset();
        themeManager_.reset();
    }

    std::unique_ptr<ThemeManager> themeManager_;
    std::unique_ptr<MultiScoperAccordionSection> section_;
    std::unique_ptr<juce::Component> content_;
};

class AccordionContainerTest : public ::testing::Test
{
protected:
    IThemeService& getThemeService() { return *themeManager_; }

    void SetUp() override
    {
        themeManager_ = std::make_unique<ThemeManager>();
        accordion_ = std::make_unique<MultiScoperAccordion>(getThemeService());
    }

    void TearDown() override
    {
        accordion_.reset();
        themeManager_.reset();
    }

    std::unique_ptr<ThemeManager> themeManager_;
    std::unique_ptr<MultiScoperAccordion> accordion_;
};

// Test: MultiScoperAccordionSection initializes in collapsed state by default (unlike CollapsibleSection)
TEST_F(AccordionSectionTest, InitializesCollapsed) { EXPECT_FALSE(section_->isExpanded()); }

// Test: setExpanded updates state
TEST_F(AccordionSectionTest, SetExpandedUpdatesState)
{
    section_->setExpanded(true, false); // No animation for test
    EXPECT_TRUE(section_->isExpanded());

    section_->setExpanded(false, false);
    EXPECT_FALSE(section_->isExpanded());
}

// Test: toggle inverts current state
TEST_F(AccordionSectionTest, ToggleInvertsState)
{
    section_->setExpanded(false, false);
    EXPECT_FALSE(section_->isExpanded());

    section_->toggle();
    // Note: toggle() triggers animation, state should update immediately logic-wise
    // In implementation: expanded_ = expanded; then animation starts.
    EXPECT_TRUE(section_->isExpanded());

    section_->toggle();
    EXPECT_FALSE(section_->isExpanded());
}

// Test: Expanded state callback is invoked
TEST_F(AccordionSectionTest, ExpandedStateCallbackInvoked)
{
    bool callbackInvoked = false;
    bool lastExpandedState = false;

    section_->onExpandedChanged = [&](bool expanded) {
        callbackInvoked = true;
        lastExpandedState = expanded;
    };

    section_->setExpanded(true, false);
    EXPECT_TRUE(callbackInvoked);
    EXPECT_TRUE(lastExpandedState);

    callbackInvoked = false;
    section_->setExpanded(false, false);
    EXPECT_TRUE(callbackInvoked);
    EXPECT_FALSE(lastExpandedState);
}

// Test: Callback not invoked if state doesn't change
TEST_F(AccordionSectionTest, NoCallbackIfStateUnchanged)
{
    bool callbackInvoked = false;

    section_->onExpandedChanged = [&](bool) { callbackInvoked = true; };

    // Already collapsed, setting to collapsed should not invoke callback
    section_->setExpanded(false, false);
    EXPECT_FALSE(callbackInvoked);

    // Set to expanded
    section_->setExpanded(true, false);
    callbackInvoked = false;

    // Already expanded, setting to expanded should not invoke callback
    section_->setExpanded(true, false);
    EXPECT_FALSE(callbackInvoked);
}

// Test: getPreferredHeight returns HEADER_HEIGHT when collapsed
TEST_F(AccordionSectionTest, PreferredHeightWhenCollapsed)
{
    section_->setExpanded(false, false);
    EXPECT_EQ(section_->getPreferredHeight(), section_->getHeaderHeight());
}

// Test: getPreferredHeight includes content height when expanded
TEST_F(AccordionSectionTest, PreferredHeightIncludesContentWhenExpanded)
{
    section_->setContent(content_.get());
    section_->setExpanded(true, false);
    // MultiScoperAccordionSection::getPreferredHeight uses expandSpring_.position
    // With animate=false, position is set instantly.

    int const expectedHeight = section_->getHeaderHeight() + content_->getHeight();
    EXPECT_EQ(section_->getPreferredHeight(), expectedHeight);
}

// Test: Content visibility follows expanded state
TEST_F(AccordionSectionTest, ContentVisibilityFollowsExpandedState)
{
    section_->setContent(content_.get());

    // Expanded: content should be visible
    section_->setExpanded(true, false);
    EXPECT_TRUE(content_->isVisible());

    // Collapsed: content should be hidden (or transitioning)
    // With animate=false, visibility is updated immediately in setExpanded logic if using standard impl
    // MultiScoperAccordionSection::setExpanded logic:
    // if (!animate) { ... if (content_) content_->setVisible(expanded); ... }
    section_->setExpanded(false, false);
    EXPECT_FALSE(content_->isVisible());
}

TEST_F(AccordionContainerTest, RemovingSectionKeepsSingleExpandBehaviorForRemainingSections)
{
    auto* first = accordion_->addSection("First");
    auto* middle = accordion_->addSection("Middle");
    auto* last = accordion_->addSection("Last");
    ASSERT_NE(first, nullptr);
    ASSERT_NE(middle, nullptr);
    ASSERT_NE(last, nullptr);

    accordion_->removeSection(1); // Remove "Middle", "Last" shifts from index 2 -> 1
    auto* shiftedLast = accordion_->getSection(1);
    ASSERT_NE(shiftedLast, nullptr);

    shiftedLast->setExpanded(true, false);
    EXPECT_TRUE(shiftedLast->isExpanded());
    EXPECT_FALSE(accordion_->getSection(0)->isExpanded());
}

// ============================================================================
// OptionsSection Tests
// ============================================================================

class OptionsSectionTest : public ::testing::Test
{
protected:
    IThemeService& getThemeService() { return *themeManager_; }
    ThemeManager& getThemeManager() { return *themeManager_; }

    void SetUp() override
    {
        themeManager_ = std::make_unique<ThemeManager>();
        section_ = std::make_unique<OptionsSection>(getThemeService());
    }

    void TearDown() override
    {
        section_.reset();
        themeManager_.reset();
    }

    std::unique_ptr<ThemeManager> themeManager_;
    std::unique_ptr<OptionsSection> section_;
};

TEST_F(OptionsSectionTest, DefaultGainIsZero) { EXPECT_FLOAT_EQ(section_->getGainDb(), 0.0f); }

TEST_F(OptionsSectionTest, QualityPresetDropdownStartsDisabledWhenAutoAdjustEnabled)
{
    auto* qualityDropdown = dynamic_cast<MultiScoperDropdown*>(
        multiscoper::test::TestElementRegistry::getInstance().findElement("sidebar_options_qualityPresetDropdown"));

    ASSERT_NE(qualityDropdown, nullptr);
    EXPECT_FALSE(qualityDropdown->isEnabled());
}

namespace
{
MultiScoperDropdown* bufferDropdown()
{
    return dynamic_cast<MultiScoperDropdown*>(
        multiscoper::test::TestElementRegistry::getInstance().findElement("sidebar_options_bufferDurationDropdown"));
}

struct BufferDurationRecorder : OptionsSection::Listener
{
    std::vector<BufferDuration> received;
    void bufferDurationChanged(BufferDuration duration) override { received.push_back(duration); }
};
} // namespace

// The dropdown read "Medium (5s)" for a 4 s capture and had no entry for 30 s, so a
// session saved at 30 s showed no selection.
TEST_F(OptionsSectionTest, BufferDropdownOffersEveryLengthTheCaptureKeepsLabelledWithIt)
{
    auto* dropdown = bufferDropdown();
    ASSERT_NE(dropdown, nullptr);
    ASSERT_EQ(dropdown->getNumItems(), 4);
    const std::array<juce::String, 4> expected{"1 second", "4 seconds", "10 seconds", "30 seconds"};
    for (int i = 0; i < 4; ++i)
    {
        EXPECT_EQ(dropdown->getItem(i).label, expected[static_cast<size_t>(i)]);
        EXPECT_FLOAT_EQ(bufferDurationToSeconds(static_cast<BufferDuration>(i)),
                        dropdown->getItem(i).label.getFloatValue())
            << "the label states the length the capture keeps";
    }
    EXPECT_EQ(dropdown->getSelectedLabel(), "4 seconds") << "default";
}

TEST_F(OptionsSectionTest, RecalledThirtySecondBufferIsShownAndPickingALengthReportsIt)
{
    auto* dropdown = bufferDropdown();
    ASSERT_NE(dropdown, nullptr);
    section_->setBufferDuration(BufferDuration::VeryLong);
    EXPECT_EQ(dropdown->getSelectedLabel(), "30 seconds");

    BufferDurationRecorder recorder;
    section_->addListener(&recorder);
    dropdown->setSelectedIndex(2);
    section_->removeListener(&recorder);

    ASSERT_EQ(recorder.received.size(), 1u);
    EXPECT_EQ(recorder.received[0], BufferDuration::Long);
    EXPECT_EQ(section_->getBufferDuration(), BufferDuration::Long);
}

// ============================================================================
// Integration Tests: MultiScoperAccordionSection with OptionsSection
// ============================================================================

class AccordionOptionsSectionTest : public ::testing::Test
{
protected:
    IThemeService& getThemeService() { return *themeManager_; }
    ThemeManager& getThemeManager() { return *themeManager_; }

    void SetUp() override
    {
        themeManager_ = std::make_unique<ThemeManager>();
        accordionSection_ =
            std::make_unique<MultiScoperAccordionSection>(getThemeService(), "OPTIONS", "sidebar_options");
        options_ = std::make_unique<OptionsSection>(getThemeService());
        accordionSection_->setContent(options_.get());
        accordionSection_->setBounds(0, 0, 200, 400);
    }

    void TearDown() override
    {
        accordionSection_.reset();
        options_.reset();
        themeManager_.reset();
    }

    std::unique_ptr<ThemeManager> themeManager_;
    std::unique_ptr<MultiScoperAccordionSection> accordionSection_;
    std::unique_ptr<OptionsSection> options_;
};

// Test: OptionsSection is visible when expanded
TEST_F(AccordionOptionsSectionTest, OptionsVisibleWhenExpanded)
{
    accordionSection_->setExpanded(true, false);
    EXPECT_TRUE(options_->isVisible());
}

// Test: OptionsSection is hidden when collapsed
TEST_F(AccordionOptionsSectionTest, OptionsHiddenWhenCollapsed)
{
    accordionSection_->setExpanded(false, false);
    EXPECT_FALSE(options_->isVisible());
}

// ============================================================================
// Integration Tests: MultiScoperAccordionSection with TimingSidebarSection
// ============================================================================

class AccordionTimingSectionTest : public ::testing::Test
{
protected:
    IThemeService& getThemeService() { return *themeManager_; }
    ThemeManager& getThemeManager() { return *themeManager_; }

    void SetUp() override
    {
        themeManager_ = std::make_unique<ThemeManager>();
        accordionSection_ =
            std::make_unique<MultiScoperAccordionSection>(getThemeService(), "TIMING", "sidebar_timing");
        timing_ = std::make_unique<TimingSidebarSection>(getThemeService());
        accordionSection_->setContent(timing_.get());
        accordionSection_->setBounds(0, 0, 200, 400);
    }

    void TearDown() override
    {
        accordionSection_.reset();
        timing_.reset();
        themeManager_.reset();
    }

    std::unique_ptr<ThemeManager> themeManager_;
    std::unique_ptr<MultiScoperAccordionSection> accordionSection_;
    std::unique_ptr<TimingSidebarSection> timing_;
};

// Test: Collapsible queries DynamicHeightContent's preferred height
TEST_F(AccordionTimingSectionTest, QueriesDynamicContentHeight)
{
    // Get preferred height from TimingSidebarSection directly
    int const timingPreferredHeight = timing_->getPreferredHeight();

    // AccordionSection's preferred height when expanded should be header + content
    accordionSection_->setExpanded(true, false);
    int const accordionHeight = accordionSection_->getPreferredHeight();

    EXPECT_EQ(accordionHeight, accordionSection_->getHeaderHeight() + timingPreferredHeight);
}

// Test: Changing timing mode updates preferred height
TEST_F(AccordionTimingSectionTest, TimingModeChangeAffectsPreferredHeight)
{
    accordionSection_->setExpanded(true, false);

    timing_->setTimingMode(TimingMode::TIME);
    int const timeHeight = accordionSection_->getPreferredHeight();

    timing_->setTimingMode(TimingMode::MELODIC);
    int const melodicHeight = accordionSection_->getPreferredHeight();

    // Just verify they are calculated and include header
    EXPECT_GT(timeHeight, accordionSection_->getHeaderHeight());
    EXPECT_GT(melodicHeight, accordionSection_->getHeaderHeight());
}

// Test: DynamicHeightContent callback is wired up correctly
TEST_F(AccordionTimingSectionTest, CallbackWiredUpCorrectly)
{
    // MultiScoperAccordionSection should trigger parent resized() when content height changes.
    // Since we don't have a parent here, we can't verify parent->resized() call easily.
    // However, we can check if the callback is set on the content.

    auto* dynamicContent = dynamic_cast<DynamicHeightContent*>(timing_.get());
    ASSERT_NE(dynamicContent, nullptr);
    EXPECT_TRUE(dynamicContent->onPreferredHeightChanged != nullptr);
}

// Bug caught: in MELODIC mode the BPM row gave the host-sync toggle a fixed 70 px, which cut its
// label to "S..." next to the switch.
TEST_F(AccordionTimingSectionTest, TheHostSyncToggleShowsItsWholeLabel)
{
    timing_->setBounds(0, 0, 230, 400);
    timing_->setTimingMode(TimingMode::MELODIC);

    MultiScoperToggle* sync = nullptr;
    for (auto* child : timing_->getChildren())
        if (auto* toggle = dynamic_cast<MultiScoperToggle*>(child); toggle && toggle->getLabel() == "Sync")
            sync = toggle;
    ASSERT_NE(sync, nullptr);
    ASSERT_TRUE(sync->isVisible());
    EXPECT_GE(sync->getWidth(), sync->getPreferredWidth()) << "the label is cut";
    EXPECT_LE(sync->getRight(), timing_->getWidth()) << "the toggle runs off the sidebar";
    EXPECT_TRUE(sync->getTooltip().isNotEmpty()) << "the tooltip says what syncing does";
}
