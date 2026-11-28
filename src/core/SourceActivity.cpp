/*
    MultiScoper - Source activity
*/

#include "core/SourceActivity.h"

#include "core/SharedCaptureBuffer.h"
#include "core/interfaces/IAudioBuffer.h"
#include "core/interfaces/IInstanceRegistry.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>

namespace multiscoper
{

SourceActivity measureSourceActivity(const IAudioBuffer& buffer, std::uint32_t nowMs)
{
    using namespace SourceActivityRules;

    auto const metadata = buffer.getLatestMetadata();
    // Signed difference: a write stamped after nowMs was read (another thread) is recent, not 49 days old.
    auto const sinceWriteMs = static_cast<std::int32_t>(nowMs - metadata.writtenAtMs);
    if (metadata.writtenAtMs == 0 || sinceWriteMs > kIdleAfterMs)
        return SourceActivity::Idle;

    int const lookBack = std::max(1, juce::roundToInt(metadata.sampleRate * kLookBackSeconds));
    int const channels = std::clamp(metadata.numChannels, 1, static_cast<int>(SharedCaptureBuffer::MAX_CHANNELS));
    float peak = 0.0f;
    for (int channel = 0; channel < channels; ++channel)
        peak = std::max(peak, buffer.getPeakLevel(channel, lookBack));

    return peak >= juce::Decibels::decibelsToGain(kSignalFloorDb) ? SourceActivity::Signal : SourceActivity::Silent;
}

SourceActivity measureSourceActivity(const SourceInfo& source)
{
    if (auto const buffer = source.buffer.lock())
        return measureSourceActivity(*buffer, juce::Time::getMillisecondCounter());
    return SourceActivity::Idle;
}

juce::String toString(SourceActivity activity)
{
    switch (activity)
    {
        case SourceActivity::Signal:
            return "signal";
        case SourceActivity::Silent:
            return "silent";
        case SourceActivity::Idle:
            return "idle";
    }
    return "idle";
}

} // namespace multiscoper
