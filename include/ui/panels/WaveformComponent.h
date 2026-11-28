/*
    MultiScoper - Waveform Component Header
    Renders waveform visualization for an oscillator
*/

#pragma once

#include "core/FrozenCaptureBuffer.h"
#include "core/Oscillator.h"
#include "core/dsp/TimingConfig.h"
#include "core/interfaces/IAudioBuffer.h"
#include "ui/panels/SoftwareGridRenderer.h"
#include "ui/panels/WaveformPresenter.h"
#include "ui/theme/IThemeService.h"
#include "ui/theme/ThemeManager.h"

#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <atomic>
#include <cstdint>
#include <optional>
#include <vector>

namespace multiscoper
{

// Forward declarations
class WaveformShader;
struct WaveformRenderData;
class SharedCaptureBuffer;
class ShaderRegistry;
class FramePacer;
struct TriggerIndicatorLayout;

class MultiScoperPluginProcessor;

/**
 * Component that renders a waveform visualization for a single oscillator
 */
class WaveformComponent : public juce::Component
{
public:
    WaveformComponent(IThemeService& themeService, ShaderRegistry& shaderRegistry, FramePacer& framePacer);
    ~WaveformComponent() override; // Not default anymore, needs to destroy unique_ptr

    void paint(juce::Graphics& g) override;
    void resized() override;
    void visibilityChanged() override;

    /**
     * Set the capture buffer to read audio data from
     */
    void setCaptureBuffer(std::shared_ptr<IAudioBuffer> buffer);

    /**
     * Set the processing mode for this waveform
     */
    void setProcessingMode(ProcessingMode mode);

    /**
     * Set the waveform color
     */
    void setColour(juce::Colour colour);

    /**
     * Set the opacity
     */
    void setOpacity(float opacity);

    /**
     * Set the line width for waveform rendering
     */
    void setLineWidth(float width);

    /**
     * Set the number of samples to display
     */
    void setDisplaySamples(int samples);
    /// Edge trigger used to pick each frame (see WaveformPresenter::setTrigger).
    void setTrigger(const DisplayTriggerSettings& settings);
    DisplayTriggerSettings getTrigger() const
    {
        return presenter_ ? presenter_->getTrigger() : DisplayTriggerSettings{};
    }
    /// True when the last frame was aligned to a trigger crossing (false = free-running / Auto).
    bool isFrameTriggered() const { return presenter_ != nullptr && presenter_->isFrameTriggered(); }

    /**
     * Set the grid configuration
     */
    void setGridConfig(const GridConfiguration& config);

    /**
     * Set the visual preset: the trace style (shader) and effects, in both render modes.
     * An unknown id draws the default preset.
     */
    void setVisualPresetId(const juce::String& presetId);

    /**
     * Enable/disable GPU shader rendering
     * When enabled and a valid shader is set, uses GPU rendering
     */
    void setGpuRenderingEnabled(bool enabled);

    /**
     * Set unique waveform ID for GL renderer registration
     */
    void setWaveformId(int id);

    /**
     * Get the waveform ID
     */
    int getWaveformId() const { return waveformId_; }

    /**
     * Populate render data for the GL renderer (thread-safe snapshot)
     * Call this from the message thread to prepare data for GL rendering
     * @param data Output struct to fill with current waveform state
     */
    void populateGLRenderData(WaveformRenderData& data) const;

    /**
     * Enable/disable grid rendering
     */
    void setShowGrid(bool show);

    /**
     * Enable/disable auto-scaling of waveform amplitude
     */
    void setAutoScale(bool enabled);

    /**
     * Enable/disable hold display (freeze waveform)
     */
    void setHoldDisplay(bool enabled);

    /**
     * Set input gain in decibels (-60 to +24 dB)
     */
    void setGainDb(float dB);

    /**
     * Request waveform restart aligned to the given timeline sample timestamp.
     */
    void requestRestartAtTimestamp(int64_t timelineSampleTimestamp);

    /**
     * Set highlighted state (draws thicker outline when true)
     */
    void setHighlighted(bool highlighted);

    /**
     * Get current peak level
     */
    float getPeakLevel() const;

    /**
     * Get current RMS level
     */
    float getRMSLevel() const;

    /// Stereo correlation of the last frame (Goniometer mode with signal only).
    std::optional<float> getCorrelation() const;

    /**
     * Process the latest audio now instead of on the next display tick, so callers (tests,
     * the harness) read levels and the trace from the same frame.
     */
    void forceUpdateWaveformData();

    /// Show a frozen copy of the source's history while held (nullptr: live audio). The
    /// frame on screen stays until a scroll or a setting change asks for a new one.
    void setFrozenHistory(std::shared_ptr<FrozenCaptureBuffer> history);

    /// Where a frozen view sits in its history, in seconds.
    struct HistoryView
    {
        double offsetSeconds = 0.0; // the view ends this long before the moment of freezing
        double lengthSeconds = 0.0; // history the frozen copy holds
    };
    /// Nothing while the view shows live audio.
    [[nodiscard]] std::optional<HistoryView> getHistoryView() const;

    /**
     * Produce this view's next frame: process the newest audio (unless the display is held)
     * and report whether anything it shows changed since the frame it last reported, either
     * the trace or a setting such as colour, size or visibility. A software view repaints
     * itself when it changed; a GPU view repaints only its JUCE overlay (axis labels, trigger
     * and correlation readouts) when that changed, and the caller hands the frame to the GL
     * renderer. GpuRenderCoordinator calls this once per display tick; a hidden view skips
     * the audio work.
     */
    bool advanceFrame();

    /// Make the next advanceFrame() report a change, for scene changes outside this view
    /// (a theme switch, a pane layout change) that its trace and settings do not show.
    void requestFrame() { frameRequested_ = true; }

    // Test access - for automated testing only
    bool isGridVisible() const;
    bool isAutoScaleEnabled() const;
    bool isHoldDisplayEnabled() const { return holdDisplay_; }
    float getGainLinear() const;
    /// Pixels per unit of signal per half lane height: where the trace draws a level.
    float getSignalScale() const { return presenter_ != nullptr ? presenter_->getSignalScale() : 1.0f; }
    float getOpacity() const { return opacity_; }
    float getLineWidth() const { return lineWidth_; }
    juce::Colour getColour() const { return colour_; }
    ProcessingMode getProcessingMode() const;
    bool hasWaveformData() const { return presenter_ != nullptr && presenter_->hasData(); }

    /// A level read off the view at some height: the lane the height is in ("L"/"R" in a
    /// stereo view, empty in a single-lane one), and the signal value (before display
    /// gain) that height stands for (1.0 = full scale).
    struct TraceLevel
    {
        juce::String lane;
        float value = 0.0f;
    };
    /// The level at local height y, mapped exactly as the trace is drawn (lanes, gain,
    /// auto-scale; see WaveformLanes). Nothing for a goniometer, which has no level axis.
    [[nodiscard]] std::optional<TraceLevel> traceLevelAt(float localY) const;

    /// The lane whose trigger level line is drawn within tolerance px of local height y, or
    /// nothing where no line is (trigger off, no data yet, goniometer, view too small).
    [[nodiscard]] std::optional<int> triggerLineLaneAt(float localY, float tolerance) const;
    /// The trigger level a line in lane at local height y stands for: the inverse of where
    /// the line is drawn, within [-1, 1].
    [[nodiscard]] float triggerLevelAt(int lane, float localY) const;

    /// One drawn channel of the trace at a time position.
    struct TraceSample
    {
        juce::String channel; // "L"/"R" in a stereo view, "Amp" in a single-channel one
        float value = 0.0f;   // signal value there (display gain removed)
        float y = 0.0f;       // local height the trace draws it at
    };
    /// What the trace shows a fraction (0..1) of the way across: one sample per drawn
    /// channel, as drawn (the frozen frame while held); empty until audio has arrived.
    /// Nothing for a goniometer, which has no time axis.
    [[nodiscard]] std::optional<std::vector<TraceSample>> traceSamplesAt(float across) const;
    /// Peak |sample| of each displayed channel after the processing mode; no secondary
    /// for single-channel modes (Mono, Mid, Side, Left, Right).
    struct DisplayedPeaks
    {
        float primary = 0.0f;
        std::optional<float> secondary;
    };
    DisplayedPeaks getDisplayedPeaks() const;
    int getDisplaySamples() const;
    std::shared_ptr<IAudioBuffer> getCaptureBuffer() const;
    /// The shader the visual preset draws with (software and GPU).
    juce::String getShaderId() const { return shaderId_; }
    juce::String getVisualPresetId() const { return visualPresetId_; }
    bool isGpuRenderingEnabled() const { return gpuRenderingEnabled_; }

    // Accessibility support
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    /// The trigger level line and badge are drawn (paint) and can be grabbed (triggerLineLaneAt).
    [[nodiscard]] bool drawsTriggerIndicator() const;
    /// Where paint draws the trigger indicator in this view.
    [[nodiscard]] TriggerIndicatorLayout triggerIndicatorLayout() const;

    /// What the JUCE overlay drawn over a GPU trace shows; it repaints when this changes.
    struct OverlayState
    {
        float signalScale = 0.0f;
        std::optional<float> correlation;
        bool triggered = false;
        bool hasData = false;

        /// The same overlay, values compared exactly (any change repaints it).
        bool operator==(const OverlayState& other) const
        {
            auto const sameCorrelation = correlation.has_value() == other.correlation.has_value() &&
                                         (!correlation || juce::exactlyEqual(*correlation, *other.correlation));
            return juce::exactlyEqual(signalScale, other.signalScale) && sameCorrelation &&
                   triggered == other.triggered && hasData == other.hasData;
        }
    };

    void drawWaveformWithShader(juce::Graphics& g, juce::Rectangle<int> bounds);
    [[nodiscard]] OverlayState currentOverlayState() const;
    void updateOpaqueness();
    juce::Component* findEditorAncestor() const;

    IThemeService& themeService_;
    ShaderRegistry& shaderRegistry_;
    FramePacer& framePacer_; // Told what each paint() cost
    std::unique_ptr<WaveformPresenter> presenter_;
    std::shared_ptr<FrozenCaptureBuffer> frozenHistory_;
    std::unique_ptr<SoftwareGridRenderer> gridRenderer_;

    juce::Colour colour_{0xFF00FFFF}; // Default, overwritten by oscillator
    float opacity_ = 1.0f;
    float lineWidth_ = Oscillator::DEFAULT_LINE_WIDTH;
    bool holdDisplay_ = false;
    bool highlighted_ = false;

    // Shader rendering: shaderId_ follows the visual preset
    juce::String shaderId_ = "basic";
    juce::String visualPresetId_ = "default"; // Visual preset for advanced rendering
    bool gpuRenderingEnabled_ = false;
    int waveformId_ = 0;                     // Unique ID for GL renderer registration
    static std::atomic<int> nextWaveformId_; // Counter for generating unique IDs

    // Frame presentation (see advanceFrame): the first tick always presents.
    bool frameRequested_ = true;
    std::uint64_t presentedRevision_ = 0;
    OverlayState presentedOverlay_;

    std::vector<juce::Point<float>> goniometerTrace_; // Software goniometer: screen-space XY trace, rebuilt per paint

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WaveformComponent)
};

} // namespace multiscoper
