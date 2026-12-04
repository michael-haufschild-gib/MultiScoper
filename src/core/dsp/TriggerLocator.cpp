/*
    MultiScoper - Trigger Locator Implementation
*/

#include "core/dsp/TriggerLocator.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace multiscoper
{

namespace
{

/// Fraction of the way from a to b at which the line through them reaches level.
float crossingFraction(float a, float b, float level)
{
    const float delta = b - a;
    if (juce::exactlyEqual(delta, 0.0f))
        return 0.0f;
    return std::clamp((level - a) / delta, 0.0f, 1.0f);
}

/// Edge detector with separate arming for rising and falling crossings.
class EdgeDetector
{
public:
    explicit EdgeDetector(const DisplayTriggerSettings& settings)
        : level_(settings.level)
        , armBelow_(settings.level - std::max(0.0f, settings.hysteresis))
        , armAbove_(settings.level + std::max(0.0f, settings.hysteresis))
        , detectRising_(settings.edge != TriggerEdge::Falling)
        , detectFalling_(settings.edge != TriggerEdge::Rising)
    {
    }

    /// Feed sample i (with its predecessor); returns true when an edge fires between them.
    bool step(float previous, float current)
    {
        bool fired = false;

        if (detectRising_)
        {
            if (risingArmed_ && previous < level_ && current >= level_)
            {
                risingArmed_ = false;
                fired = true;
            }
            if (current < armBelow_)
                risingArmed_ = true;
        }

        if (detectFalling_)
        {
            if (fallingArmed_ && previous > level_ && current <= level_)
            {
                fallingArmed_ = false;
                fired = true;
            }
            if (current > armAbove_)
                fallingArmed_ = true;
        }

        return fired;
    }

    /// Arm from the very first sample so a crossing at index 1 can still fire.
    void prime(float first)
    {
        risingArmed_ = detectRising_ && first < armBelow_;
        fallingArmed_ = detectFalling_ && first > armAbove_;
    }

private:
    float level_;
    float armBelow_;
    float armAbove_;
    bool detectRising_;
    bool detectFalling_;
    bool risingArmed_ = false;
    bool fallingArmed_ = false;
};

} // namespace

std::optional<TriggerPoint> findLatestTrigger(std::span<const float> samples, int windowLength,
                                              const DisplayTriggerSettings& settings)
{
    if (windowLength <= 0 || samples.size() < 2)
        return std::nullopt;

    // The window starts between index and index + 1 and its last interpolated
    // sample reads samples[index + windowLength], so index + windowLength must be
    // a valid position.
    const auto total = static_cast<std::ptrdiff_t>(samples.size());
    const std::ptrdiff_t maxIndex = total - 1 - windowLength;
    if (maxIndex < 0)
        return std::nullopt;

    EdgeDetector detector(settings);
    detector.prime(samples[0]);

    std::optional<TriggerPoint> latest;
    for (std::ptrdiff_t i = 1; i <= maxIndex + 1; ++i)
    {
        const float previous = samples[static_cast<size_t>(i - 1)];
        const float current = samples[static_cast<size_t>(i)];
        if (detector.step(previous, current))
            latest = TriggerPoint{
                .index = static_cast<int>(i - 1),
                .fraction = crossingFraction(previous, current, settings.level),
            };
    }

    return latest;
}

void copyFromTrigger(std::span<const float> samples, TriggerPoint trigger, std::span<float> output)
{
    const auto start = static_cast<size_t>(std::max(0, trigger.index));
    const float fraction = std::clamp(trigger.fraction, 0.0f, 1.0f);

    jassert(start + output.size() < samples.size());
    const size_t count = std::min(output.size(), samples.size() - std::min(samples.size(), start + 1));

    for (size_t k = 0; k < count; ++k)
    {
        const float a = samples[start + k];
        const float b = samples[start + k + 1];
        output[k] = a + (fraction * (b - a));
    }
    std::fill(output.begin() + static_cast<std::ptrdiff_t>(count), output.end(), 0.0f);
}

} // namespace multiscoper
