/*
    MultiScoper - Oscillator List Item
    Compact list item that expands when selected to show controls
*/

#pragma once

#include "core/Oscillator.h"
#include "ui/components/InlineEditLabel.h"
#include "ui/components/MultiScoperButton.h"
#include "ui/components/MultiScoperToggle.h"
#include "ui/components/SegmentedButtonBar.h"
#include "ui/components/TestId.h"
#include "ui/components/ThemedComponent.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace multiscoper
{

class IInstanceRegistry;

/**
 * Oscillator list item component
 * Shows compact view for non-selected items, expands when selected to show mode/visibility controls
 */
class OscillatorListItemComponent
    : public ThemedComponent
    , public TestIdSupport
{
public:
    /**
     * Listener interface for item actions
     */
    class Listener
    {
    public:
        virtual ~Listener() = default;
        virtual void oscillatorSelected(const OscillatorId& /*id*/) {}
        virtual void oscillatorVisibilityChanged(const OscillatorId& /*id*/, bool /*visible*/) {}
        virtual void oscillatorModeChanged(const OscillatorId& /*id*/, ProcessingMode /*mode*/) {}
        virtual void oscillatorConfigRequested(const OscillatorId& /*id*/) {}
        virtual void oscillatorColorConfigRequested(const OscillatorId& /*id*/) {}
        virtual void oscillatorDeleteRequested(const OscillatorId& /*id*/) {}
        virtual void oscillatorDragStarted(const OscillatorId& /*id*/) {}
        virtual void oscillatorMoveRequested(const OscillatorId& /*id*/, int /*direction*/) {}
        /**
         * Called when user tries to set an oscillator visible but it has no valid pane assignment.
         * Parent should show a pane selection dialog.
         */
        virtual void oscillatorPaneSelectionRequested(const OscillatorId& /*id*/) {}
        /**
         * Called when user edits the oscillator name inline.
         */
        virtual void oscillatorNameChanged(const OscillatorId& /*id*/, const juce::String& /*newName*/) {}
    };

    /// Construct a list item representing the given oscillator.
    OscillatorListItemComponent(const Oscillator& oscillator, IInstanceRegistry& instanceRegistry,
                                IThemeService& themeService);
    ~OscillatorListItemComponent() override;

    void paint(juce::Graphics& g) override;
    /// Draws a translucent tile overlay when the oscillator is hidden so the
    /// whole row (background + child labels/buttons) reads as dimmed.
    void paintOverChildren(juce::Graphics& g) override;
    void resized() override;
    void mouseEnter(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    bool keyPressed(const juce::KeyPress& key) override;
    void focusGained(FocusChangeType cause) override;
    void focusLost(FocusChangeType cause) override;

    /// Apply updated theme colors to labels and child components.
    void onThemeChanged(const ColorTheme& newTheme) override;

    // State management
    void setSelected(bool selected);
    bool isSelected() const { return selected_; }

    /// Refresh all displayed properties (name, colour, mode) from the oscillator model.
    void updateFromOscillator(const Oscillator& oscillator);

    /// Reassign test IDs based on position in the displayed (potentially filtered) list.
    void setListIndex(int index);

    OscillatorId getOscillatorId() const { return oscillatorId_; }
    bool isOscillatorVisible() const { return isVisible_; }

    void addListener(Listener* listener);
    void removeListener(Listener* listener);

    // Height depends on selected state
    int getPreferredHeight() const { return selected_ ? EXPANDED_HEIGHT : COMPACT_HEIGHT; }

    static constexpr int COMPACT_HEIGHT = 56;
    static constexpr int EXPANDED_HEIGHT = 100;
    static constexpr int PREFERRED_HEIGHT = COMPACT_HEIGHT; // Default for layout calculations

private:
    void setupComponents();
    void setupLabels();
    void setupActionButtons();
    void setupModeButtons();
    void updateVisibility();

    // Resolve and apply label colours for the current (isVisible_, selected_)
    // state against the given theme. Called from both updateVisibility() and
    // onThemeChanged() so theme swaps and visibility toggles never disagree.
    void applyLabelColours(const ColorTheme& theme);

    bool isInDragZone(const juce::Point<int>& pos) const;

    // Data
    OscillatorId oscillatorId_;
    IInstanceRegistry& instanceRegistry_;
    juce::String displayName_;
    juce::String trackName_;
    juce::Colour colour_;
    ProcessingMode processingMode_ = ProcessingMode::FullStereo;
    bool isVisible_ = true;
    PaneId paneId_; // For checking if oscillator has valid pane assignment

    // UI state
    bool selected_ = false;
    bool isHovered_ = false;
    bool isDragging_ = false;
    bool hasFocus_ = false;
    bool dragHandleHovered_ = false;
    juce::Point<int> dragStartPos_;

    // Child components
    std::unique_ptr<InlineEditLabel> nameLabel_;
    std::unique_ptr<juce::Label> trackLabel_;
    std::unique_ptr<MultiScoperButton> deleteButton_;
    std::unique_ptr<MultiScoperButton> settingsButton_;
    std::unique_ptr<MultiScoperButton> visibilityButton_; // Used for icon-only visibility toggle
    std::unique_ptr<SegmentedButtonBar> modeButtons_;

    juce::ListenerList<Listener> listeners_;

    // Layout constants
    static constexpr int DRAG_HANDLE_WIDTH = 24;
    static constexpr int MODE_CHIP_WIDTH = 34; // Per mode chip when the sidebar has room; chips shrink to fit
    static constexpr int COLOR_INDICATOR_SIZE = 14;
    static constexpr int ICON_BUTTON_SIZE = 24;
    static constexpr int ROW_PADDING = 8;

    // TestIdSupport
    void registerTestId() override;
    MULTISCOPER_TESTABLE();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OscillatorListItemComponent)
};

} // namespace multiscoper
