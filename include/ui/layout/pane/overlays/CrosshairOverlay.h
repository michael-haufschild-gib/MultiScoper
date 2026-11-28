/*
    MultiScoper - Crosshair Overlay
    Mouse-following crosshair with floating tooltip showing time and amplitude
*/

#pragma once

#include "ui/components/ComponentConstants.h"
#include "ui/components/TestId.h"
#include "ui/components/ThemedComponent.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdint>
#include <optional>
#include <vector>

namespace multiscoper
{

/// What the crosshair reports at the pointer.
struct CrosshairReadout
{
    float timeMs = 0.0f;                  // Time from the left edge of the display window
    std::optional<juce::String> position; // Musical position there ("bar.beat.percent"), in a musical timing mode
    juce::String cursorLane;              // Lane the pointer is in: "L"/"R" in a stereo view, empty in one lane
    float cursorValue = 0.0f;             // Signal value the pointer height stands for (1.0 = 0 dBFS)

    /// One channel of a trace at the pointer's time.
    struct Channel
    {
        juce::String name; // "L"/"R" in a stereo trace, "Amp" in a single-channel one
        float value = 0.0f;
    };
    juce::String source;           // Name of the oscillator whose trace is under the pointer
    juce::String mode;             // Its processing mode as the UI names it
    juce::Colour colour;           // Its trace colour
    std::vector<Channel> channels; // Each drawn channel at the pointer's time; empty until audio arrives
};

/// One line of the crosshair tooltip.
struct CrosshairTooltipRow
{
    enum class Kind : std::uint8_t
    {
        Value,  // label + value (position, time, cursor level, a channel's value)
        Source, // colour swatch + source name (label) + mode (text)
        Note    // one muted line (label): "No data"
    };
    Kind kind = Kind::Value;
    juce::String label{};
    juce::String text{};
    juce::Colour swatch{};   // Source: the trace's colour
    bool inSource = false;   // Value/Note under the source line (indented beneath its swatch)
    bool emphasised = false; // Value: the channel whose lane the pointer is in
};

/// The tooltip's lines: musical position (in a musical timing mode), time, the level
/// at the pointer height, then the source with its mode and each channel's value at
/// that time, the channel under the pointer emphasised.
[[nodiscard]] std::vector<CrosshairTooltipRow> crosshairTooltipRows(const CrosshairReadout& readout);

/// A musical position as the tooltip shows it, "bar.beat.percent" (bar and beat
/// from 1), for a count of beats from the window start; nothing without a meter.
[[nodiscard]] std::optional<juce::String> musicalPositionText(double beats, int beatsPerBar);

/**
 * Crosshair overlay that follows mouse position.
 *
 * Features:
 * - Vertical and horizontal lines crossing at mouse position
 * - Floating tooltip (see CrosshairReadout): the time (and musical position), the
 *   level at the pointer height, and the trace under the pointer with its colour,
 *   name, mode and channel values; lines only where no trace with a time axis is
 *   under it
 * - Tooltip flips position when near edges
 * - Click-through (doesn't block mouse events)
 *
 * Unlike PaneOverlay, this component:
 * - Covers the full body area
 * - Follows mouse position
 * - Has no fade animation (instant show/hide based on mouse hover)
 */
class CrosshairOverlay
    : public ThemedComponent
    , public TestIdSupport
{
public:
    explicit CrosshairOverlay(IThemeService& themeService);
    CrosshairOverlay(IThemeService& themeService, const juce::String& testId);
    ~CrosshairOverlay() override;

    // Mouse position (relative to this component)
    void setMousePosition(juce::Point<int> pos);
    juce::Point<int> getMousePosition() const { return mousePos_; }

    /// What the tooltip reports; nothing shows the lines alone.
    void setReadout(std::optional<CrosshairReadout> readout);
    /// The readout the tooltip shows (nothing when it shows none).
    [[nodiscard]] const std::optional<CrosshairReadout>& getReadout() const noexcept { return readout_; }

    // Enable/disable the crosshair display
    void setCrosshairVisible(bool visible);
    bool isCrosshairVisible() const { return crosshairVisible_; }

    // Component overrides
    void paint(juce::Graphics& g) override;
    bool hitTest(int x, int y) override;

private:
    void paintCrosshairLines(juce::Graphics& g);
    void paintTooltip(juce::Graphics& g);
    juce::Rectangle<int> calculateTooltipBounds(int rowCount) const;

    // Mouse position
    juce::Point<int> mousePos_{-100, -100}; // Start off-screen
    bool crosshairVisible_ = false;

    std::optional<CrosshairReadout> readout_;

    // Tooltip layout
    static constexpr int TOOLTIP_OFFSET_X = 12;
    static constexpr int TOOLTIP_OFFSET_Y = 12;
    static constexpr int TOOLTIP_PADDING = ComponentLayout::SPACING_SM;
    static constexpr int TOOLTIP_ROW_HEIGHT = 16;
    static constexpr int TOOLTIP_LABEL_WIDTH = 48;
    static constexpr int TOOLTIP_VALUE_WIDTH = 124;
    static constexpr int TOOLTIP_INDENT = 12; // Channel rows sit under the source's swatch
    static constexpr int TOOLTIP_SWATCH_SIZE = 8;
    static constexpr int TOOLTIP_MODE_WIDTH = 44; // Room kept for the mode beside the source name
    static constexpr float TOOLTIP_CORNER_RADIUS = ComponentLayout::RADIUS_SM;
    static constexpr float TOOLTIP_BACKGROUND_OPACITY = 0.9f;

    // Crosshair styling
    static constexpr float LINE_OPACITY = 0.6f;

    // TestIdSupport
    MULTISCOPER_TESTABLE();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CrosshairOverlay)
};

} // namespace multiscoper
