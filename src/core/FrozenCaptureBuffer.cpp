/*
    MultiScoper - Frozen Capture Buffer Implementation
*/

#include "core/FrozenCaptureBuffer.h"

#include <algorithm>
#include <cmath>

namespace multiscoper
{

FrozenCaptureBuffer::FrozenCaptureBuffer(const IAudioBuffer& live) : metadata_(live.getLatestMetadata())
{
    auto const available = static_cast<int>(live.getAvailableSamples());
    history_.setSize(2, std::max(available, 1));
    history_.clear();
    frozenSamples_ = available > 0 ? live.readBlocking(history_, available) : 0;
}

void FrozenCaptureBuffer::setViewOffset(int samplesBack) { viewOffset_ = std::clamp(samplesBack, 0, frozenSamples_); }

juce::Range<int> FrozenCaptureBuffer::viewRange(int numSamples) const
{
    int const end = frozenSamples_ - viewOffset_;
    int const count = std::clamp(numSamples, 0, end);
    return {end - count, end};
}

int FrozenCaptureBuffer::readBlocking(float* output, int numSamples, int channel) const
{
    if (output == nullptr || channel < 0 || channel >= history_.getNumChannels())
        return 0;
    auto const range = viewRange(numSamples);
    std::copy_n(history_.getReadPointer(channel, range.getStart()), range.getLength(), output);
    return range.getLength();
}

int FrozenCaptureBuffer::readBlocking(juce::AudioBuffer<float>& output, int numSamples) const
{
    auto const range = viewRange(std::min(numSamples, output.getNumSamples()));
    int const channels = std::min(output.getNumChannels(), history_.getNumChannels());
    for (int ch = 0; ch < channels; ++ch)
        output.copyFrom(ch, 0, history_, ch, range.getStart(), range.getLength());
    return range.getLength();
}

std::optional<int> FrozenCaptureBuffer::readSnapshot(float* output, int numSamples, int channel) const
{
    return readBlocking(output, numSamples, channel);
}

std::optional<int> FrozenCaptureBuffer::readSnapshot(juce::AudioBuffer<float>& output, int numSamples) const
{
    return readBlocking(output, numSamples);
}

CaptureFrameMetadata FrozenCaptureBuffer::getLatestMetadata() const
{
    auto metadata = metadata_;
    metadata.timestamp -= viewOffset_;
    return metadata;
}

size_t FrozenCaptureBuffer::getAvailableSamples() const { return static_cast<size_t>(frozenSamples_ - viewOffset_); }

size_t FrozenCaptureBuffer::getCapacity() const { return static_cast<size_t>(frozenSamples_); }

float FrozenCaptureBuffer::getPeakLevel(int channel, int numSamples) const
{
    if (channel < 0 || channel >= history_.getNumChannels())
        return 0.0f;
    auto const range = viewRange(numSamples);
    return range.isEmpty() ? 0.0f : history_.getMagnitude(channel, range.getStart(), range.getLength());
}

float FrozenCaptureBuffer::getRMSLevel(int channel, int numSamples) const
{
    if (channel < 0 || channel >= history_.getNumChannels())
        return 0.0f;
    auto const range = viewRange(numSamples);
    return range.isEmpty() ? 0.0f : history_.getRMSLevel(channel, range.getStart(), range.getLength());
}

} // namespace multiscoper
