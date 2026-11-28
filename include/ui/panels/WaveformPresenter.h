/*
    MultiScoper - Waveform Presenter
    Handles audio processing and auto-scaling logic for waveform visualization.
    Separates logic from View (WaveformComponent).
*/

#pragma once

#include "core/Oscillator.h"
#include "core/dsp/SignalProcessor.h"
#include "core/dsp/StereoField.h"
#include "core/dsp/TriggerLocator.h"
#include "core/interfaces/IAudioBuffer.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace multiscoper
{

class SharedCaptureBuffer; // Forward declare just in case

class WaveformPresenter
{
public:
    WaveformPresenter();
    virtual ~WaveformPresenter() = default;

    /**
     * Set the capture buffer to read audio data from.
     */
    void setCaptureBuffer(std::shared_ptr<IAudioBuffer> buffer);

    /**
     * Show a frozen copy of the capture history (hold and scroll-back) in place of the
     * live buffer; nullptr returns to live audio. The live buffer stays set meanwhile.
     * Takes effect on the next process().
     */
    void setFrozenSource(std::shared_ptr<IAudioBuffer> frozen);
    [[nodiscard]] bool isFrozen() const { return frozenSource_ != nullptr; }

    /**
     * Set the processing mode (Stereo, Mono, L, R, etc.).
     */
    void setProcessingMode(ProcessingMode mode);

    /**
     * Set the number of samples to display (read window size).
     */
    void setDisplaySamples(int samples);

    /**
     * Set input gain in decibels.
     */
    void setGainDb(float dB);

    /**
     * Enable or disable auto-scaling of amplitude.
     */
    void setAutoScale(bool enabled);

    /**
     * Set the width of the display in pixels (for decimation).
     */
    void setDisplayWidth(int width);

    /**
     * Process audio data from the capture buffer.
     * Reads samples, applies processing, decimates, and updates levels. A frame that
     * differs from the previous one in anything a view draws starts a new frame revision.
     */
    void process();

    /// Counts the distinct frames process() produced. It moves when the trace, its scale,
    /// the trigger state or the correlation changed, and stays put while the input repeats
    /// (silence, a stopped host, a steady triggered tone), so views redraw only when there
    /// is something new to show.
    std::uint64_t getFrameRevision() const { return frameRevision_; }

    /**
     * Request display restart from a specific timeline sample timestamp.
     * Subsequent process() calls keep a fixed display window and zero-fill
     * the not-yet-captured tail until the restart window is fully populated.
     */
    void requestRestartAtTimestamp(int64_t timelineSampleTimestamp);

    /**
     * Configure the display edge trigger. When enabled, each frame starts at the
     * latest crossing that leaves a full window after it; frames without a
     * crossing fall back to the newest samples (hardware-scope "Auto" mode).
     * A pending restart (restart on play / note) takes precedence.
     */
    void setTrigger(const DisplayTriggerSettings& settings);
    const DisplayTriggerSettings& getTrigger() const { return trigger_; }

    /// True when the last processed frame was aligned to a trigger crossing.
    bool isFrameTriggered() const { return frameTriggered_; }

    /// Stereo correlation (-1 out of phase ... +1 mono) of the last frame. Measured in
    /// Goniometer mode only, and empty while the frame is silent.
    std::optional<float> getCorrelation() const { return correlation_; }

    // Accessors
    const std::vector<float>& getDisplayBuffer1() const { return displayBuffer1_; }
    const std::vector<float>& getDisplayBuffer2() const { return displayBuffer2_; }
    float getPeakLevel() const { return currentPeak_; }
    float getRMSLevel() const { return currentRMS_; }
    float getEffectiveScale() const { return effectiveScale_; }
    /// Scale from signal (pre-gain) value to the view: the trace draws input value v where
    /// WaveformLanes puts v at this scale. Readouts, axis labels and the trigger line use it,
    /// so they report the signal, not the display gain.
    float getSignalScale() const { return effectiveScale_ * gainLinear_; }
    bool isStereo() const { return processedSignal_.isStereo; }
    ProcessingMode getProcessingMode() const { return processingMode_; }
    bool hasData() const { return !displayBuffer1_.empty(); }

    // Configuration Accessors
    bool isAutoScaleEnabled() const { return autoScale_; }
    float getGainLinear() const { return gainLinear_; }
    int getDisplaySamples() const { return displaySamples_; }
    std::shared_ptr<IAudioBuffer> getCaptureBuffer() const { return captureBuffer_; }

private:
    std::shared_ptr<IAudioBuffer> captureBuffer_;
    std::shared_ptr<IAudioBuffer> frozenSource_;
    /// What process() reads: the frozen copy while there is one, else the live buffer.
    [[nodiscard]] IAudioBuffer* source() const { return frozenSource_ ? frozenSource_.get() : captureBuffer_.get(); }
    ProcessingMode processingMode_ = ProcessingMode::FullStereo;
    int displaySamples_ = 2048;
    float gainLinear_ = 1.0f;
    bool autoScale_ = true;

    SignalProcessor signalProcessor_;
    AdaptiveDecimator decimator_;
    ProcessedSignal processedSignal_;

    std::vector<float> displayBuffer1_;
    std::vector<float> displayBuffer2_;

    // Scratch buffers to avoid re-allocation in process loop
    std::vector<float> scratchBufferLeft_;
    std::vector<float> scratchBufferRight_;

    // Stereo scratch for the cross-channel-consistent buffer read.
    // Kept as a member and grown-only so readAndPadSamples doesn't
    // allocate a fresh juce::AudioBuffer on every process() call
    // (was once-per-waveform-per-frame).
    juce::AudioBuffer<float> stereoScratch_{2, 2048};

    float currentPeak_ = 0.0f;
    float currentRMS_ = 0.0f;
    float effectiveScale_ = 1.0f;
    std::optional<int64_t> restartTimelineSample_;

    DisplayTriggerSettings trigger_;
    bool frameTriggered_ = false;
    std::optional<float> correlation_;
    // Display window aligned to the trigger crossing.
    std::vector<float> windowChannel1_;
    std::vector<float> windowChannel2_;

    /// History read in front of the display window so a crossing can be found.
    static constexpr int kMinTriggerSearchSamples = 1024;
    static constexpr int kMaxTriggerSearchSamples = 16384;

    /// What the last frame showed, to tell a new frame from a repeat.
    struct ShownFrame
    {
        std::vector<float> channel1;
        std::vector<float> channel2;
        float effectiveScale = 1.0f;
        float gainLinear = 1.0f;
        bool stereo = false;
        bool triggered = false;
        std::optional<float> correlation;
        ProcessingMode mode = ProcessingMode::FullStereo;
    };
    ShownFrame shownFrame_;
    std::uint64_t frameRevision_ = 0;

    /// Read, process and decimate the newest audio into the display buffers.
    void processFrame();
    /// Start a new frame revision when the frame just processed differs from the last one.
    void noteFrameShown();

    /**
     * Calculate how many samples to request, considering restart mode.
     * Returns {requestedSamples, padTrailingSilence}, or {0, false} to skip.
     */
    std::pair<int, bool> resolveRequestedSamples();

    /**
     * Result of reading samples from the capture buffer.
     */
    struct ReadResult
    {
        int samplesRead = 0;
        int rightChannelRead = 0;
    };

    /**
     * Read samples from capture buffer into scratch buffers.
     * Returns number of valid samples read per channel, or 0 on failure.
     */
    ReadResult readAndPadSamples(int requestedSamples, bool padTrailingSilence);

    /**
     * Apply signal processing to the samples read into the scratch buffers.
     */
    void processSamples(int samplesRead, int samplesReadRight);

    /**
     * Number of samples to read for a triggered frame: the window plus search
     * history plus one sample for interpolation, bounded by buffer capacity.
     */
    int resolveTriggeredReadSize() const;

    /**
     * Copy the trigger-aligned window out of processedSignal_ into
     * windowChannel1_/2_. Returns false when no crossing was found.
     */
    bool alignWindowToTrigger();

    /**
     * Decimate the given channels for display and measure peak/RMS on channel 1.
     */
    void decimateAndMeasure(std::span<const float> channel1, std::span<const float> channel2);
    /// Goniometer frame: paired decimation (an XY trace needs both channels from the
    /// same instant), peak over both channels, and stereo correlation.
    void measureStereoField(std::span<const float> left, std::span<const float> right);

    /**
     * Update auto-scale smoothing from current peak level.
     */
    void updateAutoScale();
};

} // namespace multiscoper
