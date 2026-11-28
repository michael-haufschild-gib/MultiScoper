/*
    MultiScoper - Interface preferences
    Hovering a control shows its tooltip until the user turns tooltips off; the status
    bar shows until the user hides it. Every open window follows such a choice and new
    windows remember it. A new instance opens with the column layout and sidebar width
    the user last chose, at the size the last window was closed at; a saved project
    opens as it was left. Controls animate unless the system asks to reduce motion.
*/

#include "core/GlobalPreferences.h"
#include "ui/components/AnimationSettings.h"
#include "ui/components/MultiScoperButton.h"
#include "ui/components/MultiScoperDropdown.h"
#include "ui/components/MultiScoperToggle.h"
#include "ui/layout/PluginEditorLayout.h"
#include "ui/layout/SidebarComponent.h"
#include "ui/layout/WindowLayout.h"
#include "ui/layout/sections/OptionsSection.h"

#include "MultiScoperTestFixtures.h"
#include "helpers/MockServices.h"
#include "plugin/PluginEditor.h"

#include <gtest/gtest.h>
#include <initializer_list>
#include <memory>
#include <utility>
#include <vector>

using namespace multiscoper;
using namespace multiscoper::test;

namespace
{

template <typename T>
void collect(juce::Component& root, std::vector<T*>& found)
{
    if (auto* match = dynamic_cast<T*>(&root))
        found.push_back(match);
    for (auto* child : root.getChildren())
        if (child != nullptr)
            collect(*child, found);
}

template <typename T>
std::vector<T*> findAll(juce::Component& root)
{
    std::vector<T*> found;
    collect(root, found);
    return found;
}

/// The text a TooltipWindow shows while the mouse rests on `component`.
juce::String hoverText(juce::Component& component)
{
    auto* client = dynamic_cast<juce::TooltipClient*>(&component);
    return client != nullptr ? client->getTooltip() : juce::String();
}

MultiScoperToggle* findToggle(MultiScoperPluginEditor& editor, const juce::String& testId)
{
    for (auto* toggle : findAll<MultiScoperToggle>(editor))
        if (toggle->getTestId() == testId)
            return toggle;
    return nullptr;
}

MultiScoperToggle* tooltipsToggle(MultiScoperPluginEditor& editor)
{
    return findToggle(editor, "sidebar_options_tooltipsToggle");
}

template <typename T>
T* findById(MultiScoperPluginEditor& editor, const juce::String& testId)
{
    for (auto* component : findAll<T>(editor))
        if (component->getTestId() == testId)
            return component;
    return nullptr;
}

/// The user drags the sidebar's resize handle `deltaX` px (negative widens it) and lets go.
void dragSidebarHandle(MultiScoperPluginEditor& editor, std::initializer_list<int> steps)
{
    auto handles = findAll<SidebarResizeHandle>(editor);
    ASSERT_EQ(handles.size(), 1u);
    auto const* handle = handles.front();
    handle->onResizeStart();
    for (int const deltaX : steps)
        handle->onResizeDrag(deltaX);
    handle->onResizeEnd();
}

struct PreferenceChangeCounter : GlobalPreferences::Listener
{
    void globalPreferencesChanged() override { ++changes; }
    int changes = 0;
};

/// A second instance sharing the fixture's services and preferences, as in one host.
struct OtherInstance
{
    explicit OtherInstance(std::unique_ptr<MultiScoperPluginProcessor> p) : processor(std::move(p))
    {
        processor->getState().setGpuRenderingEnabled(false);
        processor->prepareToPlay(44100.0, 512);
        editor = std::make_unique<MultiScoperPluginEditor>(*processor);
    }

    ~OtherInstance()
    {
        editor = nullptr;
        processor->releaseResources();
        processor = nullptr;
        pumpMessageQueue(20);
    }

    OtherInstance(const OtherInstance&) = delete;
    OtherInstance& operator=(const OtherInstance&) = delete;

    std::unique_ptr<MultiScoperPluginProcessor> processor;
    std::unique_ptr<MultiScoperPluginEditor> editor;
};

} // namespace

// Bug caught: buttons and dropdowns kept their tooltip text where no TooltipWindow
// could find it, so hovering them showed nothing.
TEST(Tooltips, ButtonsAndDropdownsShowTheirTooltipWhenHovered)
{
    MockThemeService themes;
    MultiScoperButton button(themes, "Hold");
    button.setTooltip("Hold/Pause display for this pane");
    EXPECT_EQ(hoverText(button), juce::String("Hold/Pause display for this pane"));
    EXPECT_EQ(button.getHelpText(), juce::String("Hold/Pause display for this pane")) << "screen readers read it too";

    MultiScoperDropdown dropdown(themes);
    dropdown.setTooltip("Changing preset resets any per-oscillator visual overrides");
    EXPECT_EQ(hoverText(dropdown), juce::String("Changing preset resets any per-oscillator visual overrides"));
}

// Bug caught: the editor never created a TooltipWindow, so no tooltip anywhere in the
// plugin appeared, including the ones that name keyboard shortcuts.
TEST_F(MultiScoperPluginTestFixture, HoveringAControlInTheEditorShowsItsTooltip)
{
    createEditor();
    pumpMessageQueue(20);

    auto const windows = findAll<juce::TooltipWindow>(*editor);
    ASSERT_EQ(windows.size(), 1u) << "with none no tooltip shows; with two each one shows twice";
    EXPECT_EQ(windows.front()->getParentComponent(), editor.get())
        << "a plugin's tooltips belong to its editor, not to a native window of their own";

    bool holdButtonExplainsItself = false;
    for (auto* button : findAll<MultiScoperButton>(*editor))
        holdButtonExplainsItself |= hoverText(*button) == "Hold/Pause display for this pane";
    EXPECT_TRUE(holdButtonExplainsItself) << "the pane's hold button shows its tooltip";
}

// Bug caught: the Tooltips preference was stored but nothing read it.
TEST_F(MultiScoperPluginTestFixture, TurningTooltipsOffInOneWindowTurnsThemOffInEveryWindow)
{
    createEditor();
    OtherInstance other{makeProcessor(*registry_, *themeManager_, *shaderRegistry_, *presetManager_,
                                      *memoryBudgetManager_, *preferences_)};
    auto& otherEditor = other.editor;
    pumpMessageQueue(20);

    auto* toggle = tooltipsToggle(*editor);
    ASSERT_NE(toggle, nullptr);
    ASSERT_TRUE(toggle->getValue()) << "tooltips start on";
    toggle->toggle();

    EXPECT_FALSE(preferences_->getTooltipsEnabled()) << "the choice is the user's, for every instance";
    EXPECT_FALSE(editor->areTooltipsShown());
    EXPECT_FALSE(otherEditor->areTooltipsShown()) << "the other instance's open window follows";
    EXPECT_TRUE(findAll<juce::TooltipWindow>(*otherEditor).empty());
    auto* otherToggle = tooltipsToggle(*otherEditor);
    ASSERT_NE(otherToggle, nullptr);
    EXPECT_FALSE(otherToggle->getValue()) << "and its Options toggle shows the choice";

    {
        MultiScoperPluginEditor const reopened(*other.processor);
        EXPECT_FALSE(reopened.areTooltipsShown()) << "a window opened later remembers the choice";
    }

    otherToggle->toggle();
    EXPECT_TRUE(preferences_->getTooltipsEnabled());
    EXPECT_TRUE(editor->areTooltipsShown());
    EXPECT_TRUE(otherEditor->areTooltipsShown());
    EXPECT_TRUE(tooltipsToggle(*editor)->getValue());
}

// Bug caught: the status bar could not be hidden (PRD OP011); its stored preference
// was never read, so a scope in a small window always lost 24 px to it.
TEST_F(MultiScoperPluginTestFixture, HidingTheStatusBarGivesItsRoomToThePanesInEveryWindow)
{
    createEditor();
    OtherInstance other{makeProcessor(*registry_, *themeManager_, *shaderRegistry_, *presetManager_,
                                      *memoryBudgetManager_, *preferences_)};
    pumpMessageQueue(20);
    ASSERT_TRUE(editor->isStatusBarShown()) << "the status bar starts shown";
    auto const withBar = editor->getPaneArea();
    auto* toggle = findToggle(*editor, "sidebar_options_statusBarToggle");
    ASSERT_NE(toggle, nullptr);
    ASSERT_TRUE(toggle->getValue());

    toggle->toggle();

    EXPECT_FALSE(preferences_->getShowStatusBar()) << "the choice is the user's, for every instance";
    EXPECT_FALSE(editor->isStatusBarShown());
    EXPECT_EQ(editor->getPaneArea().getHeight(), withBar.getHeight() + PluginEditorLayout::STATUS_BAR_HEIGHT)
        << "the panes take the bar's height";
    EXPECT_EQ(editor->getPaneArea().getWidth(), withBar.getWidth());
    EXPECT_FALSE(other.editor->isStatusBarShown()) << "the other instance's open window follows";
    EXPECT_FALSE(findToggle(*other.editor, "sidebar_options_statusBarToggle")->getValue());
    {
        MultiScoperPluginEditor const reopened(*other.processor);
        EXPECT_FALSE(reopened.isStatusBarShown()) << "a window opened later remembers the choice";
    }

    findToggle(*other.editor, "sidebar_options_statusBarToggle")->toggle();
    EXPECT_TRUE(editor->isStatusBarShown());
    EXPECT_EQ(editor->getPaneArea(), withBar) << "showing it again gives the room back";
}

// Bug caught: GlobalPreferences kept a default layout and sidebar width that nothing
// read or wrote, so every new instance opened at 1 column and 300 px.
TEST_F(MultiScoperPluginTestFixture, ANewInstanceOpensWithTheLayoutAndSidebarWidthTheUserLastChose)
{
    createEditor();
    pumpMessageQueue(20);
    auto* layout = findById<MultiScoperDropdown>(*editor, "sidebar_options_layoutDropdown");
    ASSERT_NE(layout, nullptr);
    layout->setSelectedIndex(1); // 2 Columns
    dragSidebarHandle(*editor, {-40, -120});
    ASSERT_EQ(processor->getState().getColumnLayout(), ColumnLayout::Double);
    ASSERT_EQ(processor->getState().getSidebarWidth(), 420);

    OtherInstance fresh{makeProcessor(*registry_, *themeManager_, *shaderRegistry_, *presetManager_,
                                      *memoryBudgetManager_, *preferences_)};

    EXPECT_EQ(fresh.processor->getState().getColumnLayout(), ColumnLayout::Double);
    EXPECT_EQ(fresh.processor->getState().getSidebarWidth(), 420);
    auto const* sidebar = findAll<SidebarComponent>(*fresh.editor).front();
    EXPECT_EQ(sidebar->getSidebarWidth(), 420) << "its window opens with that sidebar";
    EXPECT_EQ(findById<MultiScoperDropdown>(*fresh.editor, "sidebar_options_layoutDropdown")->getSelectedIndex(), 1);
}

// Bug caught: the sidebar width and collapsed state were saved with the project but
// never read back, so a reopened window or a reloaded session always showed a 300 px
// expanded sidebar.
TEST_F(MultiScoperPluginTestFixture, ASavedProjectOpensWithItsOwnSidebarAndLayout)
{
    preferences_->setDefaultColumnLayout(3);
    preferences_->setDefaultSidebarWidth(500);
    auto saved = makeProcessor(*registry_, *themeManager_, *shaderRegistry_, *presetManager_, *memoryBudgetManager_,
                               *preferences_);
    saved->getState().setColumnLayout(ColumnLayout::Single);
    saved->getState().setSidebarWidth(250);
    saved->getState().setSidebarCollapsed(true);
    pumpMessageQueue(20);
    juce::MemoryBlock session;
    saved->getStateInformation(session);
    saved = nullptr; // One live instance per saved track identity

    processor->setStateInformation(session.getData(), static_cast<int>(session.getSize()));
    createEditor();
    pumpMessageQueue(20);

    EXPECT_EQ(processor->getState().getColumnLayout(), ColumnLayout::Single) << "the project's layout, not the default";
    auto const* sidebar = findAll<SidebarComponent>(*editor).front();
    EXPECT_TRUE(sidebar->isCollapsed()) << "left collapsed, opens collapsed";
    EXPECT_EQ(sidebar->getSidebarWidth(), 250) << "and expands to the width it had";
    EXPECT_EQ(sidebar->getEffectiveWidth(), WindowLayout::COLLAPSED_SIDEBAR_WIDTH) << "without animating there";

    {
        MultiScoperPluginEditor reopened(*processor);
        EXPECT_TRUE(findAll<SidebarComponent>(reopened).front()->isCollapsed()) << "a reopened window too";
    }
}

// Bug caught: every window opened at 1200 × 800, whatever size the user left the last one at.
TEST_F(MultiScoperPluginTestFixture, ANewInstanceOpensAtTheSizeTheUserLastClosedOneAt)
{
    createEditor();
    editor->setSize(1500, 950);
    destroyEditor();

    OtherInstance fresh{makeProcessor(*registry_, *themeManager_, *shaderRegistry_, *presetManager_,
                                      *memoryBudgetManager_, *preferences_)};

    EXPECT_EQ(fresh.editor->getWidth(), 1500);
    EXPECT_EQ(fresh.editor->getHeight(), 950);
}

// Bug caught: the window size was never saved with the project, so a reloaded session
// opened every MultiScoper window at the default size.
TEST_F(MultiScoperPluginTestFixture, ASavedProjectReopensItsWindowAtTheSizeItWasLeftAt)
{
    juce::MemoryBlock session;
    {
        OtherInstance saved{makeProcessor(*registry_, *themeManager_, *shaderRegistry_, *presetManager_,
                                          *memoryBudgetManager_, *preferences_)};
        saved.editor->setSize(1400, 900);
        saved.processor->getStateInformation(session);
    } // One live instance per saved track identity
    preferences_->setDefaultEditorSize(1000, 700); // Another window closed at this size since

    processor->setStateInformation(session.getData(), static_cast<int>(session.getSize()));
    pumpMessageQueue(20);
    createEditor();
    EXPECT_EQ(editor->getWidth(), 1400) << "the project's size, not the new-instance default";
    EXPECT_EQ(editor->getHeight(), 900);

    editor->setSize(1300, 850);
    destroyEditor();
    createEditor();
    EXPECT_EQ(editor->getWidth(), 1300) << "a reopened window keeps the size it was resized to";
    EXPECT_EQ(editor->getHeight(), 850);
}

// Bug caught: recalling a session with the window open kept the window at its old size.
TEST_F(MultiScoperPluginTestFixture, RecallingASessionWithTheWindowOpenResizesItToTheSessionsSize)
{
    createEditor();
    editor->setSize(1400, 900);
    juce::MemoryBlock session;
    processor->getStateInformation(session);
    editor->setSize(1000, 700);

    processor->setStateInformation(session.getData(), static_cast<int>(session.getSize()));
    pumpMessageQueue(50);

    EXPECT_EQ(editor->getWidth(), 1400);
    EXPECT_EQ(editor->getHeight(), 900);
}

// A size from a hand-edited or foreign session must not open an unusable window.
TEST_F(MultiScoperPluginTestFixture, AWindowSizeOutsideTheLimitsOpensAtTheNearestAllowedSize)
{
    processor->getState().setEditorSize(50, 99999);
    createEditor();

    EXPECT_EQ(editor->getWidth(), WindowLayout::MIN_WINDOW_WIDTH);
    EXPECT_EQ(editor->getHeight(), WindowLayout::MAX_WINDOW_HEIGHT);
}

// Each drag step would otherwise rewrite preferences.xml on the message thread.
TEST_F(MultiScoperPluginTestFixture, ResizingTheSidebarRecordsTheDefaultOnceWhenTheDragEnds)
{
    createEditor();
    pumpMessageQueue(20);
    PreferenceChangeCounter counter;
    preferences_->addListener(&counter);

    dragSidebarHandle(*editor, {-10, -30, -60});
    EXPECT_EQ(counter.changes, 1);
    EXPECT_EQ(preferences_->getDefaultSidebarWidth(), 360);

    dragSidebarHandle(*editor, {-20, 0}); // Back where it started
    EXPECT_EQ(counter.changes, 1) << "a drag that ends where it began changes nothing";

    preferences_->removeListener(&counter);
}

#if JUCE_MAC || JUCE_WINDOWS
// Bug caught: the system's reduce-motion setting was never read, so controls kept
// sliding and springing for users who asked the OS to reduce motion.
TEST_F(MultiScoperPluginTestFixture, OpeningTheEditorFollowsTheSystemReduceMotionSetting)
{
    AnimationSettings::updateFromSystem();
    bool const system = AnimationSettings::prefersReducedMotion();
    AnimationSettings::setAppPreference(!system);

    createEditor();
    EXPECT_EQ(AnimationSettings::prefersReducedMotion(), system);
    EXPECT_EQ(AnimationSettings::shouldUseSpringAnimations(), !system);

    AnimationSettings::setAppPreference(false);
}
#endif
