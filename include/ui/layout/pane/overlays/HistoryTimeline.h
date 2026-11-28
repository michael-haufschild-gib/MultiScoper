/*
    MultiScoper - History Timeline
    Scrubber bar under a held pane: where the view sits in the frozen history
*/

#pragma once

#include "ui/components/MultiScoperButton.h"
#include "ui/components/TestId.h"
#include "ui/components/ThemedComponent.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

namespace multiscoper
{

/// Where a held pane's view sits in its frozen history, in seconds before the moment
/// of freezing ("now").
struct HistoryTimelineState
{
    double lengthSeconds = 0.0; // history the frozen copy holds
    double windowSeconds = 0.0; // one display window
    double offsetSeconds = 0.0; // the view ends this long before now

    /// Largest offset that keeps a full window inside the history.
    [[nodiscard]] double maxOffsetSeconds() const;
};

/// The offset readout: "now" at the moment of freezing, else "-1.25 s".
[[nodiscard]] juce::String historyOffsetText(double offsetSeconds);

/**
 * Scrubber bar shown under a held pane (PRD 003). The track spans the frozen history,
 * oldest on the left and "now" (the moment of freezing) on the right; a highlighted
 * span marks the window the traces show. Clicking or dragging the track moves the view
 * (a click outside the span centres it there), arrow keys step a quarter window, Home
 * and End go to the oldest audio and to now, and Live releases the hold.
 */
class HistoryTimeline
    : public ThemedComponent
    , public TestIdSupport
    , public juce::SettableTooltipClient
{
public:
    explicit HistoryTimeline(IThemeService& themeService);
    ~HistoryTimeline() override;

    void setState(const HistoryTimelineState& state);
    [[nodiscard]] const HistoryTimelineState& getState() const { return state_; }

    /// The user moved the view: the offset (seconds before now) they asked for, unclamped.
    std::function<void(double offsetSeconds)> onScrub;
    /// The user asked to go back to live audio.
    std::function<void()> onLive;

    /// Seconds before now at a local x, along the track (0 at its right end).
    [[nodiscard]] double secondsBeforeNowAt(float x) const;
    /// The track's area, in local coordinates.
    [[nodiscard]] juce::Rectangle<float> getTrackBounds() const;

    static constexpr int HEIGHT = 22;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    bool keyPressed(const juce::KeyPress& key) override;
    void focusGained(FocusChangeType cause) override;
    void focusLost(FocusChangeType cause) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    void scrubTo(double offsetSeconds) const;

    HistoryTimelineState state_;
    double grabFromViewEnd_ = 0.0; // seconds between the pointer and the view end while dragging
    std::unique_ptr<MultiScoperButton> liveButton_;

    // TestIdSupport: setTestId registers through this override
    void registerTestId() override;

    static constexpr int READOUT_WIDTH = 56;
    static constexpr int LIVE_WIDTH = 44;

    // TestIdSupport
    MULTISCOPER_TESTABLE();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HistoryTimeline)
};

} // namespace multiscoper
