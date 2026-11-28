/*
    MultiScoper - Trigger Locator
    Finds the display trigger point (level crossing) in captured audio so that
    successive frames of a periodic waveform line up like on a hardware scope.
*/

#pragma once

#include "core/dsp/TriggerTypes.h"

#include <juce_core/juce_core.h>

#include <optional>
#include <span>

namespace multiscoper
{

/**
 * Edge-trigger settings applied when a frame is chosen for display.
 *
 * The trigger runs on the message thread against already-captured samples, so
 * it can pick the latest crossing that still has a full window after it.
 */
struct DisplayTriggerSettings
{
    bool enabled = false;
    TriggerEdge edge = TriggerEdge::Rising;
    /// Crossing level in linear full-scale units, clamped to [-1, 1] by owners.
    float level = 0.0f;
    /// The signal must move this far back past level before the next edge can fire,
    /// so noise riding on a slow crossing does not produce several triggers.
    float hysteresis = 0.01f;

    /// The same settings, levels compared exactly (a changed level is a change).
    bool operator==(const DisplayTriggerSettings& other) const
    {
        return enabled == other.enabled && edge == other.edge && juce::exactlyEqual(level, other.level) &&
               juce::exactlyEqual(hysteresis, other.hysteresis);
    }
};

/**
 * Sub-sample position of a crossing: samples[index] is the last sample before
 * the level is reached, which happens fraction (in [0, 1]) of the way to
 * samples[index + 1].
 */
struct TriggerPoint
{
    int index = 0;
    float fraction = 0.0f;
};

/**
 * Find the most recent crossing in samples that still leaves windowLength
 * samples (plus the one needed for interpolation) after it.
 *
 * Returns std::nullopt when the edge never arms and fires inside the searchable
 * range: silence, DC, a level outside the signal's swing, or a window as long as
 * the input. Callers then show an untriggered (free-running) frame.
 */
[[nodiscard]] std::optional<TriggerPoint> findLatestTrigger(std::span<const float> samples, int windowLength,
                                                            const DisplayTriggerSettings& settings);

/**
 * Fill output with samples starting at the sub-sample trigger position using
 * linear interpolation, so the crossing lands exactly on output[0].
 *
 * Requires trigger.index + output.size() < samples.size(); findLatestTrigger()
 * only returns points that satisfy this for windowLength == output.size().
 */
void copyFromTrigger(std::span<const float> samples, TriggerPoint trigger, std::span<float> output);

} // namespace multiscoper
