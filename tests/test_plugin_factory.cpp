/*
    MultiScoper - Plugin factory data location
    A host keeps the user's preferences, themes and presets in the user's MultiScoper
    folder; a test host gives the factory a folder of its own and leaves the user's alone.
*/

#include "core/GlobalPreferences.h"
#include "core/UserDataDirectory.h"
#include "ui/theme/ThemeManager.h"

#include "plugin/PluginFactory.h"
#include "rendering/PresetManager.h"
#include "rendering/VisualConfiguration.h"

#include <gtest/gtest.h>

using namespace multiscoper;

namespace
{

struct FolderState
{
    juce::Time preferencesModified;
    int themeFiles = 0;
    int presetFiles = 0;

    bool operator==(const FolderState&) const = default;
};

FolderState stateOf(const juce::File& dataDirectory)
{
    auto const count = [](const juce::File& dir) {
        return dir.isDirectory() ? dir.getNumberOfChildFiles(juce::File::findFiles) : 0;
    };
    return {.preferencesModified = dataDirectory.getChildFile("preferences.xml").getLastModificationTime(),
            .themeFiles = count(dataDirectory.getChildFile("themes")),
            .presetFiles = count(dataDirectory.getChildFile("presets"))};
}

} // namespace

TEST(PluginFactoryData, TheUsersDataLivesInTheirMultiScoperFolder)
{
    auto const folder = userDataDirectory();
    EXPECT_EQ(folder.getFileName(), juce::String("MultiScoper"));
    EXPECT_EQ(GlobalPreferences::getUserPreferencesFile(), folder.getChildFile("preferences.xml"));
}

// Bug caught: the e2e harness used the user's own folder, so every run rewrote their
// default theme and tooltip choice and left test themes and presets among theirs.
TEST(PluginFactoryData, AFactoryGivenAFolderKeepsEverythingThereAndLeavesTheUsersAlone)
{
    auto const folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
                            .getChildFile("multiscoper_factory_" + juce::Uuid().toString());
    auto const usersBefore = stateOf(userDataDirectory());

    {
        PluginFactory factory{folder};
        ASSERT_TRUE(factory.getThemeManager().setCurrentTheme("Classic Amber"));
        ASSERT_TRUE(factory.getThemeManager().createTheme("Factory Test Theme", "Classic Amber"));
        factory.getGlobalPreferences().setTooltipsEnabled(false);
        ASSERT_TRUE(factory.getPresetManager()
                        .saveUserPreset("Factory Test Preset", VisualConfiguration::getPreset("default"))
                        .has_value());
    }

    auto const saved = stateOf(folder);
    EXPECT_GT(saved.themeFiles, 0) << "the created theme is saved in the given folder";
    EXPECT_GT(saved.presetFiles, 0) << "the saved preset is in the given folder";
    GlobalPreferences const preferences{folder.getChildFile("preferences.xml")};
    EXPECT_EQ(preferences.getDefaultTheme(), juce::String("Classic Amber"));
    EXPECT_FALSE(preferences.getTooltipsEnabled());

    PluginFactory reopened{folder};
    EXPECT_EQ(reopened.getThemeManager().getCurrentTheme().name, juce::String("Classic Amber"))
        << "a factory on the same folder picks up where the last one left off";

    EXPECT_EQ(stateOf(userDataDirectory()), usersBefore) << "the user's own folder is untouched";
    folder.deleteRecursively();
}
