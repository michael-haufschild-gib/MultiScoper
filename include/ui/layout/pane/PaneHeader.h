/*
    MultiScoper - Pane Header
    Header component for pane containing title, badges, actions, and close button
*/

#pragma once

#include "core/Oscillator.h"
#include "ui/components/InlineEditLabel.h"
#include "ui/components/MultiScoperButton.h"
#include "ui/components/TestId.h"
#include "ui/layout/pane/PaneActionBar.h"
#include "ui/theme/IThemeService.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace multiscoper
{

/**
 * Header component for a pane.
 *
 * Contains:
 * - Drag handle (painted, for initiating pane drag)
 * - Title (InlineEditLabel for editable name)
 * - Legend: each trace's colour, name and processing mode, as many as fit, then "+N more"
 * - Action bar (stats toggle, etc.)
 * - Close button
 */
class PaneHeader
    : public juce::Component
    , public juce::SettableTooltipClient
    , public TestIdSupport
{
public:
    explicit PaneHeader(IThemeService& themeService);
    ~PaneHeader() override = default;

    // Component overrides
    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseMove(const juce::MouseEvent& event) override;

    // Name
    void setPaneName(const juce::String& name);
    juce::String getPaneName() const;

    /// One trace in the pane's legend.
    struct LegendEntry
    {
        juce::String name;
        juce::Colour colour;
        ProcessingMode mode = ProcessingMode::FullStereo;
        bool visible = true;

        bool operator==(const LegendEntry&) const = default;
    };

    /// The pane's traces in drawing order. The header names as many as fit and counts the
    /// rest; its tooltip lists them all.
    void setLegend(std::vector<LegendEntry> entries);
    [[nodiscard]] const std::vector<LegendEntry>& getLegend() const { return legend_; }
    /// How many legend entries the header names at its current width.
    [[nodiscard]] int getShownLegendCount() const;

    // Callbacks
    std::function<void(const juce::String& newName)> onNameChanged;
    std::function<void()> onCloseRequested;
    std::function<void(PaneAction action, bool state)> onActionTriggered;
    std::function<void(const juce::MouseEvent& event)> onDragStarted;

    // Action bar access
    PaneActionBar* getActionBar() { return actionBar_.get(); }

    /// Test whether the given local point falls within the drag-to-reorder region.
    bool isInDragZone(juce::Point<int> pos) const;

    // Height
    static constexpr int HEIGHT = 24;

private:
    void setupComponents();
    void paintDragHandle(juce::Graphics& g, const juce::Rectangle<int>& handleBounds);
    void paintLegend(juce::Graphics& g, const ColorTheme& theme) const;
    /// Where the legend may draw: after the pane's name, before the action bar.
    [[nodiscard]] juce::Rectangle<int> legendArea() const;

    IThemeService& themeService_;

    // Components
    std::unique_ptr<InlineEditLabel> nameLabel_;
    std::unique_ptr<PaneActionBar> actionBar_;
    std::unique_ptr<MultiScoperButton> closeButton_;

    std::vector<LegendEntry> legend_;

    // Drag state
    juce::Point<int> dragStartPos_;
    bool dragStartedForGesture_ = false;

    // Layout constants
    static constexpr int DRAG_HANDLE_WIDTH = 20;
    static constexpr int DRAG_HANDLE_LINE_WIDTH = 10;
    static constexpr int DRAG_HANDLE_LINE_HEIGHT = 2;
    static constexpr int DRAG_HANDLE_LINE_SPACING = 4;
    static constexpr int DRAG_HANDLE_LEFT_MARGIN = 4;
    static constexpr int NAME_LABEL_WIDTH = 120;
    static constexpr int CLOSE_BUTTON_SIZE = 20;
    static constexpr int PADDING = 4;
    static constexpr int MIN_LEGEND_WIDTH = 100; // Kept free for the legend when sizing the name
    static constexpr int DRAG_START_THRESHOLD_PX = 5;

    // TestIdSupport
    MULTISCOPER_TESTABLE();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PaneHeader)
};

} // namespace multiscoper
