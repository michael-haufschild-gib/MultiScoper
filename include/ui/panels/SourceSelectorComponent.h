/*
    MultiScoper - Source Selector Component Header
    Rich dropdown for selecting signal sources with search, icons, badges
*/

#pragma once

#include "core/InstanceRegistry.h"
#include "core/SourceActivity.h"
#include "ui/components/MultiScoperTextField.h"
#include "ui/components/SectionHeader.h"
#include "ui/components/ThemedComponent.h"
#include "ui/theme/ThemeManager.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace multiscoper
{

// Forward declarations
class IInstanceRegistry;

/**
 * Individual source item in the selector popup
 */
class SourceListItem
    : public juce::Component
    , public juce::SettableTooltipClient
{
public:
    SourceListItem(IThemeService& themeService, const SourceInfo& source);

    /// Re-read whether the source is sending audio as of @p nowMs (juce::Time::getMillisecondCounter()).
    void refreshActivity(std::uint32_t nowMs);
    SourceActivity getActivity() const { return activity_; }

    void paint(juce::Graphics& g) override;
    void mouseEnter(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    void setSelected(bool selected);
    void setFilterMatch(bool matches);
    /// Test whether this source item's name matches the given search filter text.
    bool matchesFilter(const juce::String& filter) const;

    const SourceId& getSourceId() const { return sourceId_; }
    std::function<void(const SourceId&)> onClick;

    static constexpr int ITEM_HEIGHT = 36;

private:
    IThemeService& themeService_;
    SourceId sourceId_;
    juce::String name_;
    int channelCount_;
    std::weak_ptr<IAudioBuffer> buffer_; // Non-owning: the source may go away while the popup is open
    SourceActivity activity_;
    bool selected_ = false;
    bool hovered_ = false;
    bool matchesFilter_ = true;

    void drawSourceIcon(juce::Graphics& g, juce::Rectangle<float> bounds);
    void drawActivityIndicator(juce::Graphics& g, juce::Rectangle<float> bounds) const;
    juce::String getIconForSource() const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SourceListItem)
};

/**
 * "No Source (Disconnect)" option item
 */
class NoSourceItem : public juce::Component
{
public:
    explicit NoSourceItem(IThemeService& themeService);

    void paint(juce::Graphics& g) override;
    void mouseEnter(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    std::function<void()> onClick;

    static constexpr int ITEM_HEIGHT = 32;

private:
    IThemeService& themeService_;
    bool hovered_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NoSourceItem)
};

/**
 * Popup content for source selection with search and rich list
 */
class SourceSelectorPopup
    : public ThemedComponent
    , public InstanceRegistryListener
    , private juce::Timer
{
public:
    SourceSelectorPopup(IThemeService& themeService, IInstanceRegistry& instanceRegistry);
    ~SourceSelectorPopup() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    void setSelectedSourceId(const SourceId& sourceId);
    /// Rebuild the source list items from the current instance registry state.
    void refreshSources();
    /// Re-read every row's activity; the open popup's timer runs this a few times a second.
    void refreshActivity();

    std::function<void(const SourceId&)> onSourceSelected;
    std::function<void()> onDisconnect;

    // InstanceRegistryListener
    void sourceAdded(const SourceId& sourceId) override;
    void sourceRemoved(const SourceId& sourceId) override;
    void sourceUpdated(const SourceId& sourceId) override;

    /// Update label colors when the active theme changes.
    void onThemeChanged(const ColorTheme& newTheme) override;

    int getPreferredHeight() const;

private:
    IInstanceRegistry& instanceRegistry_; // Dependency

    void timerCallback() override { refreshActivity(); }
    void handleFilterChange();
    void applyFilter();

    std::unique_ptr<MultiScoperTextField> searchInput_;
    std::unique_ptr<SectionHeader> sectionHeader_;
    std::unique_ptr<juce::Viewport> listViewport_;
    std::unique_ptr<juce::Component> listContainer_;
    std::vector<std::unique_ptr<SourceListItem>> sourceItems_;
    std::unique_ptr<NoSourceItem> noSourceItem_;

    SourceId selectedSourceId_;
    juce::String currentFilter_;

    // Private helpers to avoid virtual calls in constructor
    void layoutContent();
    void updateThemeColors(const ColorTheme& theme);

    static constexpr int SEARCH_HEIGHT = 32;
    static constexpr int HEADER_HEIGHT = 24;
    static constexpr int ACTIVITY_REFRESH_HZ = 5;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SourceSelectorPopup)
};

/**
 * Dropdown button component for selecting a signal source.
 * Shows current selection and opens rich popup on click.
 */
class SourceSelectorComponent
    : public juce::Component
    , public InstanceRegistryListener
{
public:
    explicit SourceSelectorComponent(IThemeService& themeService, IInstanceRegistry& instanceRegistry);
    ~SourceSelectorComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseUp(const juce::MouseEvent& e) override;

    /**
     * Get the currently selected source ID
     */
    SourceId getSelectedSourceId() const { return selectedSourceId_; }

    /**
     * Set the selected source by ID
     */
    void setSelectedSourceId(const SourceId& sourceId);

    /**
     * Set callback for when selection changes
     */
    void onSelectionChanged(std::function<void(const SourceId&)> callback)
    {
        selectionChangedCallback_ = std::move(callback);
    }

    /**
     * Refresh the source list from registry
     */
    void refreshSources();

    // InstanceRegistryListener interface
    void sourceAdded(const SourceId& sourceId) override;
    void sourceRemoved(const SourceId& sourceId) override;
    void sourceUpdated(const SourceId& sourceId) override;

    // Preferred height for layout
    static constexpr int PREFERRED_HEIGHT = 28;

private:
    void showPopup();
    void updateDisplayText();

    IThemeService& themeService_;         // Dependency
    IInstanceRegistry& instanceRegistry_; // Dependency
    SourceId selectedSourceId_;
    juce::String displayText_;
    int channelCount_ = 0;
    std::function<void(const SourceId&)> selectionChangedCallback_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SourceSelectorComponent)
};

} // namespace multiscoper
