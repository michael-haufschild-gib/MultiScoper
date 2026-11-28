/*
    MultiScoper - Segmented Button Bar Component
    Reusable segmented control for exclusive selection (radio-button style)
    Now uses MultiScoperButton internally for consistent styling and animations
*/

#pragma once

#include "ui/components/MultiScoperButton.h"
#include "ui/components/SpringAnimation.h"
#include "ui/components/ThemedComponent.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

namespace multiscoper
{

/**
 * Segmented button bar for exclusive selection
 * Used for: TIME/MELODIC toggle, Processing Mode selection, Filter tabs
 *
 * Now uses MultiScoperButton internally with toggleable and segment position support
 * for consistent styling, animations, and accessibility across the UI.
 */
class SegmentedButtonBar
    : public ThemedComponent
    , private juce::Timer
{
public:
    explicit SegmentedButtonBar(IThemeService& themeService);
    ~SegmentedButtonBar() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    // Keyboard navigation
    bool keyPressed(const juce::KeyPress& key) override;

    void focusGained(FocusChangeType cause) override;
    void focusLost(FocusChangeType cause) override;

    /**
     * Add a button to the bar with text label
     * @param label Display text for the button
     * @param id Unique identifier for the button
     * @param testId Optional test ID for the button
     * @param tooltip Optional tooltip text for the button
     */
    void addButton(const juce::String& label, int id, const juce::String& testId = {},
                   const juce::String& tooltip = {});

    /**
     * Add a button to the bar with a path-based icon
     * @param iconPath Path to render as the button icon (uses theme colors)
     * @param id Unique identifier for the button
     * @param testId Optional test ID for the button
     * @param tooltip Optional tooltip text for the button
     */
    void addButtonWithPath(const juce::Path& iconPath, int id, const juce::String& testId = {},
                           const juce::String& tooltip = {});

    /**
     * Set the tooltip for a specific button by ID
     * @param id The button ID
     * @param tooltip The tooltip text
     */
    void setButtonTooltip(int id, const juce::String& tooltip);

    /**
     * Remove all buttons
     */
    void clearButtons();

    /**
     * Select the button with this ID. User input (clicks, arrow keys) notifies
     * onSelectionChanged; callers mirroring a model into the bar pass
     * dontSendNotification so the sync is not mistaken for a user choice.
     */
    void setSelectedId(int id, juce::NotificationType notification);

    /**
     * Get the currently selected button ID
     * Returns -1 if no button is selected
     */
    int getSelectedId() const { return selectedId_; }

    /**
     * Enable or disable the entire bar
     */
    void setEnabled(bool enabled);
    bool isEnabled() const { return enabled_; }

    /**
     * Callback when selection changes
     */
    std::function<void(int)> onSelectionChanged;

    // Preferred height for layout
    static constexpr int PREFERRED_HEIGHT = 28;

private:
    void handleButtonClick(int id);
    void updateButtonStates();
    void updateIndicatorTarget(bool animate = true);
    int getSelectedIndex() const;
    void timerCallback() override;

    std::vector<std::unique_ptr<MultiScoperButton>> buttons_;
    int selectedId_ = -1;
    bool enabled_ = true;

    // Sliding indicator spring for active button position
    SpringAnimation indicatorSpring_ = SpringPresets::springIndicator();
    float indicatorWidth_ = 0.0f;
    bool indicatorInitialized_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SegmentedButtonBar)
};

} // namespace multiscoper
