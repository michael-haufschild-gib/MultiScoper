/*
    MultiScoper - Waveform lanes

    The one vertical mapping of a time-domain view. A view draws one lane, or two
    stacked lanes (first channel on top) for a stereo signal. Sample value v at
    vertical scale s sits at centre - v * halfHeight * s, so a lane's edges read
    +-1/s. The trace (software path and every GPU shader), the trigger level line,
    the amplitude axis labels and the crosshair readout all use these functions, so
    a level the scope reports is where the trace draws it.
*/

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>

namespace multiscoper
{

/// One horizontal band a channel is drawn in, in the view's pixel coordinates.
struct WaveformLane
{
    float top = 0.0f;
    float height = 0.0f;

    /// Bottom edge (top + height).
    [[nodiscard]] constexpr float bottom() const noexcept { return top + height; }
    /// Where sample value 0 is drawn.
    [[nodiscard]] constexpr float centre() const noexcept { return top + (height * 0.5f); }
    /// Pixels from the centre to either edge.
    [[nodiscard]] constexpr float halfHeight() const noexcept { return height * 0.5f; }
};

/// The lanes of a time-domain view: one, or two stacked for a stereo signal.
struct WaveformLanes
{
    std::array<WaveformLane, 2> lane{};
    int count = 1;

    /// Lane by index (0 = top); an index past the last lane gives the last lane.
    [[nodiscard]] constexpr const WaveformLane& at(int index) const noexcept
    {
        return lane[static_cast<std::size_t>(index < count ? index : count - 1)];
    }
};

/// Splits a view's vertical extent into its lanes.
[[nodiscard]] constexpr WaveformLanes waveformLanes(float top, float height, bool stereo) noexcept
{
    WaveformLanes lanes;
    lanes.count = stereo ? 2 : 1;
    const float laneHeight = height / static_cast<float>(lanes.count);
    for (int i = 0; i < lanes.count; ++i)
        lanes.lane[static_cast<std::size_t>(i)] = {.top = top + (laneHeight * static_cast<float>(i)),
                                                   .height = laneHeight};
    return lanes;
}

/// Pixels per unit of sample value in a lane at the given vertical scale.
[[nodiscard]] constexpr float laneAmplitude(const WaveformLane& lane, float verticalScale) noexcept
{
    return lane.halfHeight() * verticalScale;
}

/// Where a sample value is drawn in its lane (not clamped to the lane).
[[nodiscard]] constexpr float sampleToLaneY(const WaveformLane& lane, float sample, float verticalScale) noexcept
{
    return lane.centre() - (sample * laneAmplitude(lane, verticalScale));
}

/// Where the trace draws a sample value: sampleToLaneY held inside the lane, so a
/// peak beyond the scale rides the lane edge instead of spilling into the next lane.
[[nodiscard]] constexpr float drawnLaneY(const WaveformLane& lane, float sample, float verticalScale) noexcept
{
    return std::clamp(sampleToLaneY(lane, sample, verticalScale), lane.top, lane.bottom());
}

/// The sample value a y position in a lane stands for (0 for an empty lane or scale).
[[nodiscard]] constexpr float laneYToSample(const WaveformLane& lane, float y, float verticalScale) noexcept
{
    const float amplitude = laneAmplitude(lane, verticalScale);
    return amplitude > 0.0f ? (lane.centre() - y) / amplitude : 0.0f;
}

/// Index of the lane a y position falls in; positions outside the view go to the nearest lane.
[[nodiscard]] constexpr int laneIndexAt(const WaveformLanes& lanes, float y) noexcept
{
    return (lanes.count > 1 && y >= lanes.lane[1].top) ? 1 : 0;
}

} // namespace multiscoper
