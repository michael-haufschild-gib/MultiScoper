/*
    MultiScoper - Scripted capture buffer for presenter tests
*/

#pragma once

#include "core/SharedCaptureBuffer.h"

#include <algorithm>
#include <optional>
#include <vector>

namespace multiscoper::test
{

// Mock SharedCaptureBuffer to control input data.
// Overrides both the per-channel and multi-channel read APIs so the
// presenter's epoch-consistent multi-channel path is exercised.
class MockCaptureBuffer : public SharedCaptureBuffer
{
public:
    std::vector<float> leftData;
    std::vector<float> rightData;
    mutable int lastRequestedSamplesLeft = 0;
    mutable int lastRequestedSamplesRight = 0;
    CaptureFrameMetadata metadata;

    MockCaptureBuffer() : SharedCaptureBuffer(4096) {} // dummy size

    using SharedCaptureBuffer::readBlocking;
    using SharedCaptureBuffer::readSnapshot;

    int readBlocking(float* dest, int numSamples, int channel) const override
    {
        if (channel == 0)
            lastRequestedSamplesLeft = numSamples;
        else if (channel == 1)
            lastRequestedSamplesRight = numSamples;

        const auto& source = (channel == 0) ? leftData : rightData;
        int count = std::min(numSamples, static_cast<int>(source.size()));
        for (int i = 0; i < count; ++i)
        {
            dest[static_cast<size_t>(i)] = source[static_cast<size_t>(i)];
        }
        for (int i = count; i < numSamples; ++i)
        {
            dest[i] = 0.0f;
        }
        return count;
    }

    int readBlocking(juce::AudioBuffer<float>& output, int numSamples) const override
    {
        lastRequestedSamplesLeft = numSamples;
        lastRequestedSamplesRight = numSamples;

        int numChannels = std::min(output.getNumChannels(), 2);
        const std::vector<float>* sources[] = {&leftData, &rightData};

        int samplesRead = 0;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const auto& source = *sources[ch];
            int count = std::min(numSamples, static_cast<int>(source.size()));
            samplesRead = std::max(samplesRead, count);

            float* dest = output.getWritePointer(ch);
            for (int i = 0; i < count; ++i)
                dest[static_cast<size_t>(i)] = source[static_cast<size_t>(i)];
            for (int i = count; i < numSamples; ++i)
                dest[i] = 0.0f;
        }
        return samplesRead;
    }

    std::optional<int> readSnapshot(float* dest, int numSamples, int channel) const override
    {
        return readBlocking(dest, numSamples, channel);
    }

    std::optional<int> readSnapshot(juce::AudioBuffer<float>& output, int numSamples) const override
    {
        return readBlocking(output, numSamples);
    }

    CaptureFrameMetadata getLatestMetadata() const override { return metadata; }
};

} // namespace multiscoper::test
