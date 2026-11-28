/*
    MultiScoper - Source activity
    Whether a source is sending audio right now, read from its capture buffer (decision D29).
*/

#pragma once

#include <juce_core/juce_core.h>

#include <cstdint>

namespace multiscoper
{

class IAudioBuffer;
struct SourceInfo;

/// What a source's audio looks like right now.
enum class SourceActivity : std::uint8_t
{
    Signal, ///< Written recently and audible
    Silent, ///< Written recently, below the signal floor
    Idle,   ///< Not written recently: the host is not processing the track, the plugin is bypassed, or it is gone
};

namespace SourceActivityRules
{
/// No write for this long means the host has stopped calling the instance.
inline constexpr std::int32_t kIdleAfterMs = 500;
/// The newest stretch of captured audio the level is taken from.
inline constexpr double kLookBackSeconds = 0.1;
/// Peaks below this read as silence.
inline constexpr float kSignalFloorDb = -60.0f;
} // namespace SourceActivityRules

/// Classify @p buffer as of @p nowMs (juce::Time::getMillisecondCounter() domain). Any thread but the audio thread.
[[nodiscard]] SourceActivity measureSourceActivity(const IAudioBuffer& buffer, std::uint32_t nowMs);

/// Classify a registered source now; Idle when its buffer is gone. Any thread but the audio thread.
[[nodiscard]] SourceActivity measureSourceActivity(const SourceInfo& source);

/// Stable lowercase name ("signal", "silent", "idle") for JSON.
[[nodiscard]] juce::String toString(SourceActivity activity);

} // namespace multiscoper
