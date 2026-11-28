/*
    MultiScoper - Global Preferences Implementation
    User-wide preferences stored separately from project state
*/

#include "core/GlobalPreferences.h"

#include "core/MultiScoperState.h"
#include "core/UserDataDirectory.h"

#include <utility>

namespace multiscoper
{

// Sidebar width bounds — must match WindowLayout::MIN/MAX/DEFAULT_SIDEBAR_WIDTH.
// Duplicated here because core/ must not depend on ui/.
static constexpr int SIDEBAR_MIN = 200;
static constexpr int SIDEBAR_MAX = 800;
static constexpr int SIDEBAR_DEFAULT = 300;
// Window size bounds — must match WindowLayout::MIN/MAX_WINDOW_WIDTH/HEIGHT; defaults
// are MultiScoperState's.
static constexpr int EDITOR_MIN_WIDTH = 800;
static constexpr int EDITOR_MAX_WIDTH = 3840;
static constexpr int EDITOR_MIN_HEIGHT = 600;
static constexpr int EDITOR_MAX_HEIGHT = 2160;

GlobalPreferences::GlobalPreferences() : GlobalPreferences(getUserPreferencesFile()) {}

GlobalPreferences::GlobalPreferences(juce::File file) : file_(std::move(file)), preferences_("GlobalPreferences")
{
    load();
}

GlobalPreferences::~GlobalPreferences() = default;

juce::File GlobalPreferences::getUserPreferencesFile() { return userDataDirectory().getChildFile("preferences.xml"); }

void GlobalPreferences::load()
{
    std::scoped_lock const lock(mutex_);
    if (!file_.existsAsFile())
        return;

    auto const xml = juce::XmlDocument::parse(file_);
    if (!xml)
        return; // Malformed XML — keep the default-constructed tree.

    auto const loaded = juce::ValueTree::fromXml(*xml);
    // Only adopt the loaded tree when it matches our canonical root type.
    // A valid-but-wrong-type tree (from format drift or a tampered file) is
    // rejected to prevent persisting with the wrong root on the next save().
    if (loaded.isValid() && loaded.hasType("GlobalPreferences"))
    {
        preferences_ = loaded;
        clampPersistedValues();
    }
}

void GlobalPreferences::save()
{
    std::scoped_lock const lock(mutex_);
    saveUnlocked();
}

void GlobalPreferences::saveUnlocked()
{
    if (file_ == juce::File{})
        return; // Kept in memory only

    auto const parentDir = file_.getParentDirectory();
    if (!parentDir.exists())
    {
        auto const result = parentDir.createDirectory();
        if (result.failed())
        {
            DBG("GlobalPreferences::save() - Failed to create directory: " << result.getErrorMessage());
            return;
        }
    }

    if (auto xml = preferences_.createXml())
    {
        if (!xml->writeTo(file_))
        {
            DBG("GlobalPreferences::save() - Failed to write preferences to: " << file_.getFullPathName());
        }
    }
    else
    {
        DBG("GlobalPreferences::save() - Failed to create XML from preferences");
    }
}

juce::String GlobalPreferences::getDefaultTheme() const
{
    return getPref<juce::String>("defaultTheme", "Dark Professional");
}
void GlobalPreferences::setDefaultTheme(const juce::String& themeName) { setPref("defaultTheme", themeName); }

int GlobalPreferences::getDefaultColumnLayout() const { return juce::jlimit(1, 3, getPref<int>("defaultColumns", 1)); }
void GlobalPreferences::setDefaultColumnLayout(int columns) { setPref("defaultColumns", juce::jlimit(1, 3, columns)); }

bool GlobalPreferences::getShowStatusBar() const { return getPref<bool>("showStatusBar", true); }
void GlobalPreferences::setShowStatusBar(bool show) { setPref("showStatusBar", show); }

bool GlobalPreferences::getTooltipsEnabled() const { return getPref<bool>("tooltipsEnabled", true); }
void GlobalPreferences::setTooltipsEnabled(bool enabled) { setPref("tooltipsEnabled", enabled); }

int GlobalPreferences::getDefaultEditorWidth() const
{
    return juce::jlimit(EDITOR_MIN_WIDTH, EDITOR_MAX_WIDTH,
                        getPref<int>("defaultEditorWidth", MultiScoperState::DEFAULT_EDITOR_WIDTH));
}

int GlobalPreferences::getDefaultEditorHeight() const
{
    return juce::jlimit(EDITOR_MIN_HEIGHT, EDITOR_MAX_HEIGHT,
                        getPref<int>("defaultEditorHeight", MultiScoperState::DEFAULT_EDITOR_HEIGHT));
}

void GlobalPreferences::setDefaultEditorSize(int width, int height)
{
    setPref("defaultEditorWidth", juce::jlimit(EDITOR_MIN_WIDTH, EDITOR_MAX_WIDTH, width));
    setPref("defaultEditorHeight", juce::jlimit(EDITOR_MIN_HEIGHT, EDITOR_MAX_HEIGHT, height));
}

void GlobalPreferences::resetToDefaults()
{
    {
        std::scoped_lock const lock(mutex_);
        if (preferences_.getNumProperties() == 0)
            return;
        preferences_.removeAllProperties(nullptr);
        saveUnlocked();
    }
    listeners_.call([](Listener& listener) { listener.globalPreferencesChanged(); });
}

int GlobalPreferences::getDefaultSidebarWidth() const
{
    return juce::jlimit(SIDEBAR_MIN, SIDEBAR_MAX, getPref<int>("defaultSidebarWidth", SIDEBAR_DEFAULT));
}
void GlobalPreferences::setDefaultSidebarWidth(int width)
{
    setPref("defaultSidebarWidth", juce::jlimit(SIDEBAR_MIN, SIDEBAR_MAX, width));
}

void GlobalPreferences::clampPersistedValues()
{
    // Sanitize values loaded from disk so out-of-range data from older versions
    // or manual edits cannot propagate through the rest of the application.
    auto const clampInt = [this](const juce::Identifier& key, int lo, int hi, int fallback) {
        int const raw = static_cast<int>(preferences_.getProperty(key, fallback));
        int const clamped = juce::jlimit(lo, hi, raw);
        if (clamped != raw)
            preferences_.setProperty(key, clamped, nullptr);
    };

    clampInt("defaultColumns", 1, 3, 1);
    clampInt("defaultSidebarWidth", SIDEBAR_MIN, SIDEBAR_MAX, SIDEBAR_DEFAULT);
    clampInt("defaultEditorWidth", EDITOR_MIN_WIDTH, EDITOR_MAX_WIDTH, MultiScoperState::DEFAULT_EDITOR_WIDTH);
    clampInt("defaultEditorHeight", EDITOR_MIN_HEIGHT, EDITOR_MAX_HEIGHT, MultiScoperState::DEFAULT_EDITOR_HEIGHT);
}

} // namespace multiscoper
