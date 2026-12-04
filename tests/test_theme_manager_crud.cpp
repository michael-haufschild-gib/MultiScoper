/*
    MultiScoper - Theme Manager CRUD Tests
    Tests for creating, reading, updating, and deleting themes
*/

#include "ui/theme/ThemeManager.h"

#include <gtest/gtest.h>

using namespace multiscoper;

class ThemeManagerCRUDTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        tempDir_ = juce::File::getSpecialLocation(juce::File::tempDirectory)
                       .getChildFile("multiscoper_theme_crud_" + juce::Uuid().toString());
        ASSERT_TRUE(tempDir_.createDirectory())
            << "Failed to create temp theme directory: " << tempDir_.getFullPathName();
        themeManager_ = std::make_unique<ThemeManager>(tempDir_);
    }

    void TearDown() override
    {
        themeManager_.reset();
        tempDir_.deleteRecursively();
    }

    ThemeManager& getThemeManager() { return *themeManager_; }

private:
    juce::File tempDir_;
    std::unique_ptr<ThemeManager> themeManager_;
};

// =============================================================================
// Basic CRUD Operations
// =============================================================================

// Test: System themes exist
TEST_F(ThemeManagerCRUDTest, SystemThemesExist)
{
    auto const themes = getThemeManager().getAvailableThemes();

    EXPECT_GE(themes.size(), 5); // At least 5 system themes

    bool hasDarkPro = false;
    bool hasClassicGreen = false;

    for (const auto& name : themes)
    {
        if (name == "Dark Professional")
            hasDarkPro = true;
        if (name == "Classic Green")
            hasClassicGreen = true;
    }

    EXPECT_TRUE(hasDarkPro);
    EXPECT_TRUE(hasClassicGreen);
}

// Test: System themes are immutable
TEST_F(ThemeManagerCRUDTest, SystemThemesImmutable)
{
    EXPECT_TRUE(getThemeManager().isSystemTheme("Dark Professional"));
    EXPECT_TRUE(getThemeManager().isSystemTheme("Classic Green"));

    // Attempt to delete system theme should fail
    EXPECT_FALSE(getThemeManager().deleteTheme("Dark Professional"));
}

// Test: Set current theme
TEST_F(ThemeManagerCRUDTest, SetCurrentTheme)
{
    EXPECT_TRUE(getThemeManager().setCurrentTheme("Classic Green"));

    const auto& current = getThemeManager().getCurrentTheme();
    EXPECT_EQ(current.name, "Classic Green");
}

// Test: Get theme by name
TEST_F(ThemeManagerCRUDTest, GetThemeByName)
{
    const auto* theme = getThemeManager().getTheme("Dark Professional");

    ASSERT_NE(theme, nullptr);
    EXPECT_EQ(theme->name, "Dark Professional");
    EXPECT_TRUE(theme->isSystemTheme);
}

// Test: Get nonexistent theme returns nullptr
TEST_F(ThemeManagerCRUDTest, GetNonexistentTheme)
{
    const auto* theme = getThemeManager().getTheme("Nonexistent Theme");
    EXPECT_EQ(theme, nullptr);
}

// Test: Create custom theme
TEST_F(ThemeManagerCRUDTest, CreateCustomTheme)
{
    EXPECT_TRUE(getThemeManager().createTheme("My Custom Theme", "Dark Professional"));

    const auto* theme = getThemeManager().getTheme("My Custom Theme");
    ASSERT_NE(theme, nullptr);
    EXPECT_FALSE(theme->isSystemTheme);

    // Clean up
    getThemeManager().deleteTheme("My Custom Theme");
}

// Test: Clone theme
TEST_F(ThemeManagerCRUDTest, CloneTheme)
{
    EXPECT_TRUE(getThemeManager().cloneTheme("Classic Amber", "My Amber Clone"));

    const auto* original = getThemeManager().getTheme("Classic Amber");
    const auto* clone = getThemeManager().getTheme("My Amber Clone");

    ASSERT_NE(original, nullptr);
    ASSERT_NE(clone, nullptr);

    // Clone should have same colors
    EXPECT_EQ(clone->backgroundPrimary.getARGB(), original->backgroundPrimary.getARGB());
    EXPECT_EQ(clone->textPrimary.getARGB(), original->textPrimary.getARGB());

    // But clone should not be system theme
    EXPECT_FALSE(clone->isSystemTheme);

    // Clean up
    getThemeManager().deleteTheme("My Amber Clone");
}

// Test: Delete custom theme
TEST_F(ThemeManagerCRUDTest, DeleteCustomTheme)
{
    getThemeManager().createTheme("Temp Theme");
    EXPECT_NE(getThemeManager().getTheme("Temp Theme"), nullptr);

    EXPECT_TRUE(getThemeManager().deleteTheme("Temp Theme"));
    EXPECT_EQ(getThemeManager().getTheme("Temp Theme"), nullptr);
}

// =============================================================================
// Edge Case Tests - Theme Names
// =============================================================================

// Test: Create theme with empty name
TEST_F(ThemeManagerCRUDTest, CreateThemeEmptyName)
{
    auto const initialCount = getThemeManager().getAvailableThemes().size();
    bool const result = getThemeManager().createTheme("");

    if (result)
    {
        // If accepted, count should have increased
        EXPECT_EQ(getThemeManager().getAvailableThemes().size(), initialCount + 1);
        getThemeManager().deleteTheme("");
    }
    else
    {
        // If rejected, count should be unchanged
        EXPECT_EQ(getThemeManager().getAvailableThemes().size(), initialCount);
    }
}

// Test: Create theme with unicode name
TEST_F(ThemeManagerCRUDTest, CreateThemeUnicodeName)
{
    bool const result = getThemeManager().createTheme(u8"日本語テーマ");

    EXPECT_TRUE(result);

    const auto* theme = getThemeManager().getTheme(u8"日本語テーマ");
    ASSERT_NE(theme, nullptr);
    EXPECT_EQ(theme->name, u8"日本語テーマ");

    getThemeManager().deleteTheme(u8"日本語テーマ");
}

// Test: Create theme with filesystem-unsafe characters is rejected
TEST_F(ThemeManagerCRUDTest, CreateThemeSpecialChars)
{
    // Path-unsafe characters (<, >, /, \, etc.) are rejected to prevent filesystem traversal
    EXPECT_FALSE(getThemeManager().createTheme("Theme <with> special/chars!"));
    EXPECT_EQ(getThemeManager().getTheme("Theme <with> special/chars!"), nullptr);

    // Safe special characters (spaces, parentheses, hyphens) are allowed
    EXPECT_TRUE(getThemeManager().createTheme("Theme (with) safe-chars!"));
    EXPECT_NE(getThemeManager().getTheme("Theme (with) safe-chars!"), nullptr);
    getThemeManager().deleteTheme("Theme (with) safe-chars!");
}

// Test: Create theme with very long name is rejected
TEST_F(ThemeManagerCRUDTest, CreateThemeLongNameRejected)
{
    juce::String longName;
    for (int i = 0; i < 1000; ++i)
        longName += "a";

    EXPECT_FALSE(getThemeManager().createTheme(longName));
    EXPECT_EQ(getThemeManager().getTheme(longName), nullptr);
}

// Test: Create theme at the 255-char boundary
TEST_F(ThemeManagerCRUDTest, CreateThemeMaxLengthName)
{
    juce::String maxName;
    for (int i = 0; i < 255; ++i)
        maxName += "a";

    EXPECT_TRUE(getThemeManager().createTheme(maxName));
    EXPECT_NE(getThemeManager().getTheme(maxName), nullptr);

    getThemeManager().deleteTheme(maxName);

    // 256 chars should be rejected
    juce::String const tooLong = maxName + "a";
    EXPECT_FALSE(getThemeManager().createTheme(tooLong));
}

// Test: Create duplicate theme
TEST_F(ThemeManagerCRUDTest, CreateDuplicateTheme)
{
    EXPECT_TRUE(getThemeManager().createTheme("DuplicateTest"));

    // Creating with same name should fail
    EXPECT_FALSE(getThemeManager().createTheme("DuplicateTest"));

    getThemeManager().deleteTheme("DuplicateTest");
}

// =============================================================================
// Edge Case Tests - Non-existent Themes
// =============================================================================

// Test: Create theme from non-existent source
TEST_F(ThemeManagerCRUDTest, CreateThemeFromNonexistentSource)
{
    bool const result = getThemeManager().createTheme("NewTheme", "NonExistentSource");

    // Should fail or create a default theme
    if (result)
    {
        getThemeManager().deleteTheme("NewTheme");
    }
    else
    {
        EXPECT_FALSE(result);
    }
}

// Test: Clone non-existent theme
TEST_F(ThemeManagerCRUDTest, CloneNonexistentTheme)
{
    bool const result = getThemeManager().cloneTheme("DoesNotExist", "ClonedTheme");

    EXPECT_FALSE(result);
    EXPECT_EQ(getThemeManager().getTheme("ClonedTheme"), nullptr);
}

// Test: Clone to existing name
TEST_F(ThemeManagerCRUDTest, CloneToExistingName)
{
    // Can't clone to a name that already exists
    bool const result = getThemeManager().cloneTheme("Dark Professional", "Classic Green");

    EXPECT_FALSE(result);
}

// Test: Delete non-existent theme
TEST_F(ThemeManagerCRUDTest, DeleteNonexistentTheme)
{
    bool const result = getThemeManager().deleteTheme("ThisThemeDoesNotExist");

    EXPECT_FALSE(result);
}

// Test: Set non-existent theme as current
TEST_F(ThemeManagerCRUDTest, SetNonexistentCurrentTheme)
{
    juce::String const previousTheme = getThemeManager().getCurrentTheme().name;

    bool const result = getThemeManager().setCurrentTheme("NonExistentTheme");

    EXPECT_FALSE(result);
    // Current theme should remain unchanged
    EXPECT_EQ(getThemeManager().getCurrentTheme().name, previousTheme);
}

// =============================================================================
// Edge Case Tests - System Theme Modifications
// =============================================================================

// Test: Update system theme (should fail)
TEST_F(ThemeManagerCRUDTest, UpdateSystemThemeFails)
{
    ColorTheme modifiedTheme;
    modifiedTheme.name = "Dark Professional";
    modifiedTheme.backgroundPrimary = juce::Colour(0xFFFF0000);

    bool const result = getThemeManager().updateTheme("Dark Professional", modifiedTheme);

    EXPECT_FALSE(result);

    // Original should be unchanged
    const auto* theme = getThemeManager().getTheme("Dark Professional");
    ASSERT_NE(theme, nullptr);
    EXPECT_NE(theme->backgroundPrimary.getARGB(), 0xFFFF0000u);
}

// Test: Update non-existent theme
TEST_F(ThemeManagerCRUDTest, UpdateNonexistentTheme)
{
    ColorTheme theme;
    theme.name = "DoesNotExist";

    bool const result = getThemeManager().updateTheme("DoesNotExist", theme);

    EXPECT_FALSE(result);
}

// Test: Update custom theme successfully
TEST_F(ThemeManagerCRUDTest, UpdateCustomThemeSuccess)
{
    getThemeManager().createTheme("UpdateTest");

    ColorTheme modifiedTheme;
    modifiedTheme.name = "UpdateTest";
    modifiedTheme.backgroundPrimary = juce::Colour(0xFFABCDEF);

    bool const result = getThemeManager().updateTheme("UpdateTest", modifiedTheme);

    EXPECT_TRUE(result);

    const auto* theme = getThemeManager().getTheme("UpdateTest");
    ASSERT_NE(theme, nullptr);
    EXPECT_EQ(theme->backgroundPrimary.getARGB(), 0xFFABCDEFu);

    getThemeManager().deleteTheme("UpdateTest");
}

// =============================================================================
// Edge Case Tests - Available Themes
// =============================================================================

// Test: Get available themes is non-empty
TEST_F(ThemeManagerCRUDTest, AvailableThemesNonEmpty)
{
    auto const themes = getThemeManager().getAvailableThemes();

    EXPECT_GT(themes.size(), 0u);
}

// Test: All available themes can be retrieved
TEST_F(ThemeManagerCRUDTest, AllAvailableThemesRetrievable)
{
    auto const themeNames = getThemeManager().getAvailableThemes();
    ASSERT_GT(themeNames.size(), 0u);

    for (const auto& name : themeNames)
    {
        const auto* theme = getThemeManager().getTheme(name);
        EXPECT_NE(theme, nullptr) << "Theme '" << name.toStdString() << "' not retrievable";
        if (theme != nullptr)
        {
            EXPECT_FALSE(theme->name.isEmpty());
        }
    }
}

// Test: Current theme is always in available themes
TEST_F(ThemeManagerCRUDTest, CurrentThemeInAvailable)
{
    const auto& current = getThemeManager().getCurrentTheme();
    auto const available = getThemeManager().getAvailableThemes();

    bool found = false;
    for (const auto& name : available)
    {
        if (name == current.name)
        {
            found = true;
            break;
        }
    }

    EXPECT_TRUE(found);
}

// Test: Delete current theme switches to another
TEST_F(ThemeManagerCRUDTest, DeleteCurrentThemeSwitchesTheme)
{
    getThemeManager().createTheme("TempCurrent");
    getThemeManager().setCurrentTheme("TempCurrent");

    EXPECT_EQ(getThemeManager().getCurrentTheme().name, "TempCurrent");

    // Delete it - should switch to a system theme first
    bool const deleted = getThemeManager().deleteTheme("TempCurrent");

    EXPECT_TRUE(deleted);

    // Theme should be deleted
    EXPECT_EQ(getThemeManager().getTheme("TempCurrent"), nullptr);

    // Current should now be a different (system) theme
    EXPECT_NE(getThemeManager().getCurrentTheme().name, "TempCurrent");
    EXPECT_TRUE(getThemeManager().isSystemTheme(getThemeManager().getCurrentTheme().name));
}

// =============================================================================
// Rename Tests
// =============================================================================

TEST_F(ThemeManagerCRUDTest, RenameCustomTheme)
{
    getThemeManager().createTheme("OriginalName");

    EXPECT_TRUE(getThemeManager().renameTheme("OriginalName", "NewName"));

    EXPECT_EQ(getThemeManager().getTheme("OriginalName"), nullptr);
    EXPECT_NE(getThemeManager().getTheme("NewName"), nullptr);
    EXPECT_EQ(getThemeManager().getTheme("NewName")->name, "NewName");

    getThemeManager().deleteTheme("NewName");
}

TEST_F(ThemeManagerCRUDTest, RenameSystemThemeFails)
{
    EXPECT_FALSE(getThemeManager().renameTheme("Dark Professional", "My Dark Theme"));
    EXPECT_NE(getThemeManager().getTheme("Dark Professional"), nullptr);
}

TEST_F(ThemeManagerCRUDTest, RenameToExistingNameFails)
{
    getThemeManager().createTheme("ThemeA");
    getThemeManager().createTheme("ThemeB");

    EXPECT_FALSE(getThemeManager().renameTheme("ThemeA", "ThemeB"));

    // Both should still exist unchanged
    EXPECT_NE(getThemeManager().getTheme("ThemeA"), nullptr);
    EXPECT_NE(getThemeManager().getTheme("ThemeB"), nullptr);

    getThemeManager().deleteTheme("ThemeA");
    getThemeManager().deleteTheme("ThemeB");
}

TEST_F(ThemeManagerCRUDTest, RenameToSameNameSucceeds)
{
    getThemeManager().createTheme("SameName");

    EXPECT_TRUE(getThemeManager().renameTheme("SameName", "SameName"));
    EXPECT_NE(getThemeManager().getTheme("SameName"), nullptr);

    getThemeManager().deleteTheme("SameName");
}

TEST_F(ThemeManagerCRUDTest, RenameNonexistentThemeFails)
{
    EXPECT_FALSE(getThemeManager().renameTheme("DoesNotExist", "NewName"));
}

TEST_F(ThemeManagerCRUDTest, RenameCurrentThemeUpdatesCurrentName)
{
    getThemeManager().createTheme("ActiveTheme");
    getThemeManager().setCurrentTheme("ActiveTheme");

    EXPECT_TRUE(getThemeManager().renameTheme("ActiveTheme", "RenamedActive"));
    EXPECT_EQ(getThemeManager().getCurrentTheme().name, "RenamedActive");

    getThemeManager().deleteTheme("RenamedActive");
}
