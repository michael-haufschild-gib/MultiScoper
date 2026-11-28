/*
    MultiScoper - Frozen Capture Buffer
    A still copy of a capture buffer's history, read as if it were live audio
*/

#pragma once

#include "core/SharedCaptureBuffer.h"
#include "core/interfaces/IAudioBuffer.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace multiscoper
{

/**
 * A still copy of everything a capture buffer held when it was frozen. Reads behave
 * like reads of the live buffer at an earlier moment: they return the newest samples
 * that end viewOffset samples before the moment of freezing, oldest first. Hold and
 * scroll-back show it in place of the live buffer, so the display pipeline
 * (processing modes, trigger, decimation) works on history unchanged.
 *
 * Message thread only: the copy never changes behind a reader's back, so the blocking
 * and snapshot reads are the same read.
 */
class FrozenCaptureBuffer final : public IAudioBuffer
{
public:
    /// Copy everything live holds now (both channels, oldest first) with its metadata.
    explicit FrozenCaptureBuffer(const IAudioBuffer& live);

    /// Samples the copy holds.
    [[nodiscard]] int getFrozenSamples() const { return frozenSamples_; }
    /// Rate of the copied samples (the capture rate), in Hz.
    [[nodiscard]] double getSampleRate() const { return metadata_.sampleRate; }

    /// Move the end of what reads return to samplesBack before the moment of freezing,
    /// clamped to the copy.
    void setViewOffset(int samplesBack);
    [[nodiscard]] int getViewOffset() const { return viewOffset_; }

    /// The newest numSamples of one channel before the view end, oldest first.
    [[nodiscard]] int readBlocking(float* output, int numSamples, int channel = 0) const override;
    /// The newest numSamples of every channel before the view end, oldest first.
    [[nodiscard]] int readBlocking(juce::AudioBuffer<float>& output, int numSamples) const override;
    /// As readBlocking: the copy never changes behind a reader, so a read is never torn.
    [[nodiscard]] std::optional<int> readSnapshot(float* output, int numSamples, int channel = 0) const override;
    /// As readBlocking: the copy never changes behind a reader, so a read is never torn.
    [[nodiscard]] std::optional<int> readSnapshot(juce::AudioBuffer<float>& output, int numSamples) const override;
    /// The frozen metadata, moved back by the view offset so timeline positions match.
    [[nodiscard]] CaptureFrameMetadata getLatestMetadata() const override;
    /// Samples up to the end of the view.
    [[nodiscard]] size_t getAvailableSamples() const override;
    /// Samples the copy holds.
    [[nodiscard]] size_t getCapacity() const override;
    /// Peak |sample| of the newest numSamples of a channel before the view end.
    [[nodiscard]] float getPeakLevel(int channel, int numSamples = 1024) const override;
    /// RMS of the newest numSamples of a channel before the view end.
    [[nodiscard]] float getRMSLevel(int channel, int numSamples = 1024) const override;

private:
    /// The newest min(numSamples, available) samples of a channel before the view end.
    [[nodiscard]] juce::Range<int> viewRange(int numSamples) const;

    juce::AudioBuffer<float> history_;
    int frozenSamples_ = 0;
    int viewOffset_ = 0;
    CaptureFrameMetadata metadata_;
};

} // namespace multiscoper
