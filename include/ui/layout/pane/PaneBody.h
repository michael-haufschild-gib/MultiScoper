/*
    MultiScoper - Pane Body
    Body component for pane containing waveforms and overlays
*/

#pragma once

#include "core/Oscillator.h"
#include "core/dsp/TimingConfig.h"
#include "ui/components/TestId.h"
#include "ui/layout/pane/WaveformStack.h"
#include "ui/layout/pane/overlays/CrosshairOverlay.h"
#include "ui/layout/pane/overlays/HistoryTimeline.h"
#include "ui/layout/pane/overlays/StatsOverlay.h"
#include "ui/theme/IThemeService.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

namespace multiscoper
{

// Forward declarations
class IAudioDataProvider;
class IInstanceRegistry;
class ShaderRegistry;

/**
 * Body component for a pane.
 *
 * Contains:
 * - WaveformStack (manages waveform components)
 * - CrosshairOverlay (mouse-following crosshair with tooltip)
 * - StatsOverlay (statistics display)
 * - HistoryTimeline (scrubber bar under the traces while held)
 *
 * While held, the traces show a frozen copy of their history; scrolling sideways over
 * the body (or Shift + wheel) and the timeline move the view through it. Scrolling
 * back while live asks the owner to hold first (onHoldChangeRequested).
 */
class PaneBody
    : public juce::Component
    , public TestIdSupport
    , private juce::Timer
{
public:
    PaneBody(IAudioDataProvider& dataProvider, IInstanceRegistry& instanceRegistry, IThemeService& themeService,
             ShaderRegistry& shaderRegistry, FramePacer& framePacer);
    ~PaneBody() override;

    // Component overrides
    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseMove(const juce::MouseEvent& event) override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    void mouseEnter(const juce::MouseEvent& event) override;
    void mouseExit(const juce::MouseEvent& event) override;
    void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;

    /// The body asks its owner to hold (scrolling back while live) or release (Live).
    /// The owner applies it through setHoldDisplay, keeping its hold button in step.
    std::function<void(bool held)> onHoldChangeRequested;

    /// Dragging a trace's trigger level line asks the owner for that level. The owner (the
    /// sidebar's trigger level) applies it to every pane, which moves the line.
    std::function<void(float level)> onTriggerLevelDragged;

    // Oscillator management (delegates to WaveformStack)
    void addOscillator(const Oscillator& oscillator);
    void removeOscillator(const OscillatorId& oscillatorId);
    void clearOscillators();
    void updateOscillatorSource(const OscillatorId& oscillatorId, const SourceId& newSourceId);
    void updateOscillator(const OscillatorId& oscillatorId, ProcessingMode mode, bool visible);
    void updateOscillatorName(const OscillatorId& oscillatorId, const juce::String& name);
    void updateOscillatorColor(const OscillatorId& oscillatorId, juce::Colour color);
    void updateOscillatorFull(const Oscillator& oscillator);
    size_t getOscillatorCount() const;

    // Display settings (delegates to WaveformStack)
    void setShowGrid(bool enabled);
    void setGridConfig(const GridConfiguration& config);
    void setAutoScale(bool enabled);
    void setHoldDisplay(bool enabled);
    /// This body's frozen view (see WaveformStack::HeldHistory); nothing while live.
    [[nodiscard]] std::optional<WaveformStack::HeldHistory> getHeldHistory() const;
    /// Hold on a previous body's frozen view (see WaveformStack::holdWith).
    void holdWith(WaveformStack::HeldHistory history);
    /// While held: move the view to end this long before the moment of freezing (clamped).
    void setHistoryOffsetSeconds(double secondsBack);
    void setGainDb(float dB);
    void setDisplaySamples(int samples);
    void setSampleRate(int sampleRate);
    void setTrigger(const DisplayTriggerSettings& settings);
    void requestWaveformRestartAtTimestamp(int64_t timelineSampleTimestamp);

    // Highlight oscillator
    void highlightOscillator(const OscillatorId& oscillatorId);

    // Overlay control
    void setStatsVisible(bool visible);
    bool isStatsVisible() const;

    // Access for testing
    WaveformStack* getWaveformStack() { return waveformStack_.get(); }
    CrosshairOverlay* getCrosshairOverlay() { return crosshairOverlay_.get(); }
    StatsOverlay* getStatsOverlay() { return statsOverlay_.get(); }
    HistoryTimeline* getHistoryTimeline() { return historyTimeline_.get(); }

private:
    void updateCrosshairPosition(juce::Point<int> pos);

    /// A trace's trigger level line under a point, and the lane it is drawn in.
    struct TriggerLineGrab
    {
        juce::Component::SafePointer<WaveformComponent> waveform;
        int lane = 0;
    };
    [[nodiscard]] std::optional<TriggerLineGrab> triggerLineAt(juce::Point<int> pos) const;
    /// How far from a trigger level line (px, either side) the pointer still grabs it.
    static constexpr float TRIGGER_GRAB_TOLERANCE = 5.0f;
    std::optional<TriggerLineGrab> triggerDrag_;
    /// What the crosshair reports for a point in this body: the time across the display
    /// window and the level of the shown trace under the point; nothing where no trace
    /// with a level axis is under it.
    [[nodiscard]] std::optional<CrosshairReadout> readoutAt(juce::Point<int> pos) const;
    void timerCallback() override;
    void visibilityChanged() override;
    void updateStats();
    void resetStats();
    /// Show the timeline while held with history to show, in step with the stack.
    void updateHistoryTimeline();

    IAudioDataProvider& dataProvider_;
    IInstanceRegistry& instanceRegistry_;
    IThemeService& themeService_;

    // Child components
    std::unique_ptr<WaveformStack> waveformStack_;
    std::unique_ptr<CrosshairOverlay> crosshairOverlay_;
    std::unique_ptr<StatsOverlay> statsOverlay_;
    std::unique_ptr<HistoryTimeline> historyTimeline_;

    // Display parameters for crosshair calculation
    int displaySamples_ = 1024;
    int sampleRate_ = 44100;
    GridConfiguration gridConfig_; // Timing mode, tempo and meter, for the readout's musical position

    static constexpr int PADDING = 4;
    static constexpr int STATS_UPDATE_HZ = 15;            // Approx 66ms
    static constexpr double WHEEL_WINDOWS_PER_UNIT = 2.0; // one wheel notch (~0.1) moves a fifth of a window

    // TestIdSupport: setTestId registers through this override
    void registerTestId() override;
    MULTISCOPER_TESTABLE();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PaneBody)
};

} // namespace multiscoper
