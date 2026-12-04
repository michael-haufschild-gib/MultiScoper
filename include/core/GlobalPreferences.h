/*
    MultiScoper - Global Preferences
    User preferences stored separately from per-project plugin state
*/

#pragma once

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>

#include <mutex>
#include <type_traits>

namespace multiscoper
{

/**
 * Global user preferences (stored separately from project state).
 * Persisted to a user-level file so that settings survive across DAW sessions,
 * and shared by every plugin instance in the host process.
 *
 * Thread safety: reads and writes acquire mutex_ internally and are safe from
 * any thread. A change notifies listeners synchronously on the thread that made
 * it; the plugin changes preferences, and adds and removes listeners, only on the
 * message thread.
 */
class GlobalPreferences
{
public:
    /// Told after a preference changes value.
    class Listener
    {
    public:
        virtual ~Listener() = default;
        virtual void globalPreferencesChanged() = 0;
    };

    /// Preferences in the user's file (getUserPreferencesFile()), loaded now.
    GlobalPreferences();
    /// Preferences kept in `file`, loaded now. An empty File keeps them in memory only.
    explicit GlobalPreferences(juce::File file);
    ~GlobalPreferences();

    /// preferences.xml in userDataDirectory().
    [[nodiscard]] static juce::File getUserPreferencesFile();

    /// The file these preferences load from and save to; empty when kept in memory.
    [[nodiscard]] juce::File getPreferencesFile() const { return file_; }

    /**
     * Load preferences from disk
     */
    void load();

    /**
     * Save preferences to disk
     */
    void save();

    // Preference accessors
    [[nodiscard]] juce::String getDefaultTheme() const;
    void setDefaultTheme(const juce::String& themeName);

    [[nodiscard]] int getDefaultColumnLayout() const;
    void setDefaultColumnLayout(int columns);

    [[nodiscard]] bool getShowStatusBar() const;
    void setShowStatusBar(bool show);

    /// Hover tooltips on controls (on by default).
    [[nodiscard]] bool getTooltipsEnabled() const;
    void setTooltipsEnabled(bool enabled);

    [[nodiscard]] int getDefaultSidebarWidth() const;
    void setDefaultSidebarWidth(int width);

    /// The window size a new instance opens with: the size the user last closed one at.
    [[nodiscard]] int getDefaultEditorWidth() const;
    [[nodiscard]] int getDefaultEditorHeight() const;
    /// Remember the size a window closed at, kept within the window limits.
    void setDefaultEditorSize(int width, int height);

    /// Forget every choice the user made: each preference reads its default again.
    void resetToDefaults();

    void addListener(Listener* listener) { listeners_.add(listener); }
    void removeListener(Listener* listener) { listeners_.remove(listener); }

    GlobalPreferences(const GlobalPreferences&) = delete;
    GlobalPreferences& operator=(const GlobalPreferences&) = delete;

private:
    /** Persist preferences to disk without acquiring mutex_ (caller must hold it). */
    void saveUnlocked();

    /** Thread-safe preference getter. */
    template <typename T>
    T getPref(const juce::Identifier& key, const juce::var& defaultValue) const
    {
        std::scoped_lock const lock(mutex_);
        juce::var const value = preferences_.getProperty(key, defaultValue);
        // MSVC rejects static_cast<juce::String>(var) as ambiguous: String has
        // constructors from several of the types var converts to.
        if constexpr (std::is_same_v<T, juce::String>)
            return value.toString();
        else
            return static_cast<T>(value);
    }

    /** Thread-safe preference setter: saves and notifies listeners when the value changes. */
    template <typename T>
    void setPref(const juce::Identifier& key, const T& value)
    {
        {
            std::scoped_lock const lock(mutex_);
            if (preferences_.getProperty(key) == juce::var(value))
                return;
            preferences_.setProperty(key, value, nullptr);
            saveUnlocked();
        }
        listeners_.call([](Listener& listener) { listener.globalPreferencesChanged(); });
    }

    /** Clamp all persisted values to valid ranges after loading from disk. */
    void clampPersistedValues();

    juce::File const file_;
    mutable std::mutex mutex_; // Thread safety for multi-instance access
    juce::ValueTree preferences_;
    juce::ListenerList<Listener> listeners_;
};

} // namespace multiscoper
