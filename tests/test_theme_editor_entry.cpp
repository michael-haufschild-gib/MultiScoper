/*
    MultiScoper - Theme editor entry point

    The theme editor (create, clone, edit, delete, import, export, apply) is opened
    from the Options theme row; what it applies must reach the session and the
    sidebar like a dropdown choice.
*/

#include "ui/components/MultiScoperButton.h"
#include "ui/components/MultiScoperModal.h"
#include "ui/layout/sections/OptionsSection.h"
#include "ui/theme/ThemeEditorComponent.h"

#include "MultiScoperTestFixtures.h"
#include "plugin/PluginEditor.h"

#include <algorithm>
#include <functional>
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

template <typename T>
T* findByTestId(juce::Component& root, const juce::String& testId)
{
    if (auto const* support = dynamic_cast<TestIdSupport*>(&root); support != nullptr && support->getTestId() == testId)
        return dynamic_cast<T*>(&root);
    for (auto* child : root.getChildren())
    {
        if (auto* match = child != nullptr ? findByTestId<T>(*child, testId) : nullptr)
            return match;
    }
    return nullptr;
}

/// Run the message loop until the condition holds or the time runs out (modal springs
/// settle on their own timer, so a fixed sleep would race them).
bool pumpUntil(const std::function<bool()>& condition, int timeoutMs = 3000)
{
    const auto deadline = juce::Time::getMillisecondCounter() + static_cast<juce::uint32>(timeoutMs);
    while (!condition())
    {
        if (juce::Time::getMillisecondCounter() > deadline)
            return false;
        pumpMessageQueue(20);
    }
    return true;
}

bool dropdownLists(OptionsSection& options, const juce::String& themeName)
{
    auto const* dropdown = findByTestId<MultiScoperDropdown>(options, "sidebar_options_themeDropdown");
    if (dropdown == nullptr)
        return false;
    for (int i = 0; i < dropdown->getNumItems(); ++i)
        if (dropdown->getItem(i).id == themeName)
            return true;
    return false;
}

} // namespace

class ThemeEditorEntryTest : public MultiScoperPluginTestFixture
{
protected:
    void SetUp() override
    {
        MultiScoperPluginTestFixture::SetUp();
        createEditor();
        options = findChildOfType<OptionsSection>(*editor);
        ASSERT_NE(options, nullptr);
    }

    ThemeEditorComponent* openThemeEditor()
    {
        auto* button = findByTestId<MultiScoperButton>(*options, "sidebar_options_editThemesButton");
        if (button == nullptr)
            return nullptr;
        button->triggerClick();
        auto* modal = themeEditorModal();
        if (modal == nullptr || !pumpUntil([modal] { return modal->isOpen(); }))
            return nullptr;
        return findChildOfType<ThemeEditorComponent>(*modal);
    }

    /// Close through the editor's own Close button and wait for the modal to finish closing.
    void closeThemeEditor(ThemeEditorComponent& themeEditor)
    {
        click(themeEditor, "themeEditor_closeBtn");
        auto* modal = themeEditorModal();
        ASSERT_NE(modal, nullptr);
        EXPECT_TRUE(pumpUntil([modal] { return !modal->isVisible(); })) << "Close returns to the plugin";
    }

    MultiScoperModal* themeEditorModal() { return findByTestId<MultiScoperModal>(*editor, "themeEditorModal"); }

    void click(juce::Component& root, const juce::String& testId)
    {
        auto* button = findByTestId<MultiScoperButton>(root, testId);
        ASSERT_NE(button, nullptr) << testId.toStdString();
        button->triggerClick();
        pumpMessageQueue(50);
    }

    OptionsSection* options = nullptr;
};

// Bug caught: the theme editor existed but nothing in the product opened it.
TEST_F(ThemeEditorEntryTest, TheOptionsThemeRowOpensTheThemeEditor)
{
    auto* themeEditor = openThemeEditor();
    ASSERT_NE(themeEditor, nullptr) << "the edit-themes button must open the theme editor";
    EXPECT_TRUE(themeEditor->isVisible());
    for (auto* button : themeEditor->getChildren())
    {
        if (auto const* b = dynamic_cast<MultiScoperButton*>(button))
        {
            EXPECT_FALSE(b->isLabelTruncated()) << b->getTestId().toStdString() << " label is cut off";
        }
    }

    closeThemeEditor(*themeEditor);
}

// Bug caught: built-in themes were marked with an unexplained " *" that a screen reader read
// as "star"; the list now says which themes are built in, on screen and to assistive tech.
TEST_F(ThemeEditorEntryTest, TheThemeListSaysWhichThemesAreBuiltIn)
{
    auto& themes = processor->getThemeService();
    ASSERT_TRUE(themes.createTheme("My Theme")) << "a user theme to compare with";

    auto* themeEditor = openThemeEditor();
    ASSERT_NE(themeEditor, nullptr);

    int builtIn = 0;
    bool foundUserTheme = false;
    for (int row = 0; row < themeEditor->getNumRows(); ++row)
    {
        auto const spoken = themeEditor->getNameForRow(row);
        EXPECT_FALSE(spoken.contains("*")) << spoken;
        auto const themeName = spoken.upToFirstOccurrenceOf(",", false, false);
        if (themes.isSystemTheme(themeName))
        {
            ++builtIn;
            EXPECT_EQ(spoken, themeName + ", Built-in, read only");
        }
        else
        {
            foundUserTheme = foundUserTheme || themeName == "My Theme";
            EXPECT_EQ(spoken, themeName) << "a user theme is just its name";
        }
    }
    EXPECT_GT(builtIn, 0);
    EXPECT_TRUE(foundUserTheme);

    closeThemeEditor(*themeEditor);
}

// Bug caught: a theme applied outside the dropdown switched the colours but the
// session kept saving the old name and the dropdown kept showing it.
TEST_F(ThemeEditorEntryTest, ApplyingAThemeInTheEditorIsSavedAndShownInTheSidebar)
{
    auto* themeEditor = openThemeEditor();
    ASSERT_NE(themeEditor, nullptr);
    auto* list = findChildOfType<juce::ListBox>(*themeEditor);
    ASSERT_NE(list, nullptr);
    const auto themes = getThemeManager().getAvailableThemes();
    const auto amber = std::ranges::find(themes, juce::String("Classic Amber"));
    ASSERT_NE(amber, themes.end());
    list->selectRow(static_cast<int>(std::distance(themes.begin(), amber)));

    click(*themeEditor, "themeEditor_applyBtn");

    EXPECT_EQ(getThemeManager().getCurrentTheme().name, "Classic Amber");
    EXPECT_EQ(processor->getState().getThemeName(), "Classic Amber") << "the session saves the applied theme";
    EXPECT_EQ(options->getCurrentThemeName(), "Classic Amber") << "the dropdown shows it";
}

// Bug caught: themes made in the editor were missing from the dropdown until the
// plugin window was reopened.
TEST_F(ThemeEditorEntryTest, AThemeCreatedInTheEditorAppearsInTheDropdownAfterClosing)
{
    auto* themeEditor = openThemeEditor();
    ASSERT_NE(themeEditor, nullptr);
    ASSERT_FALSE(dropdownLists(*options, "Studio Night"));

    // What the editor's New prompt does on confirm
    ASSERT_TRUE(getThemeManager().createTheme("Studio Night", "Dark Professional"));
    closeThemeEditor(*themeEditor);

    EXPECT_TRUE(dropdownLists(*options, "Studio Night"));
}
