/*
    MultiScoper - Goniometer (stereo field) screen geometry
*/

#include "rendering/GoniometerGeometry.h"

#include "core/dsp/StereoField.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace multiscoper
{

namespace
{
constexpr float kFrameInset = 0.9f; // Leaves room for the axis labels
} // namespace

GoniometerFrame goniometerFrameFor(juce::Rectangle<float> bounds) noexcept
{
    return {
        .centre = bounds.getCentre(),
        .radius = 0.5f * kFrameInset * std::min(bounds.getWidth(), bounds.getHeight()),
    };
}

juce::Point<float> goniometerPoint(const GoniometerFrame& frame, float left, float right, float scale) noexcept
{
    const auto field = toStereoField(left, right);
    const float x = std::clamp(field.side * scale, -1.0f, 1.0f);
    const float y = std::clamp(field.mid * scale, -1.0f, 1.0f);
    return {frame.centre.x + (x * frame.radius), frame.centre.y - (y * frame.radius)};
}

void buildGoniometerTrace(std::vector<juce::Point<float>>& trace, std::span<const float> left,
                          std::span<const float> right, juce::Rectangle<float> bounds, float scale)
{
    const auto frame = goniometerFrameFor(bounds);
    const std::size_t count = std::min(left.size(), right.size());
    trace.resize(count);
    for (std::size_t i = 0; i < count; ++i)
        trace[i] = goniometerPoint(frame, left[i], right[i], scale);
}

std::vector<GoniometerGridLine> goniometerAxes(const GoniometerFrame& frame)
{
    const auto c = frame.centre;
    const float r = frame.radius;
    const float d = r * std::numbers::sqrt2_v<float> * 0.5f; // 45 degree axes end on the circle
    return {
        {.from = {c.x, c.y - r}, .to = {c.x, c.y + r}, .major = false},        // Mid (mono)
        {.from = {c.x - r, c.y}, .to = {c.x + r, c.y}, .major = false},        // Side (out of phase)
        {.from = {c.x - d, c.y - d}, .to = {c.x + d, c.y + d}, .major = true}, // L axis
        {.from = {c.x + d, c.y - d}, .to = {c.x - d, c.y + d}, .major = true}, // R axis
    };
}

std::vector<juce::Point<float>> goniometerCircle(const GoniometerFrame& frame, int segments)
{
    segments = std::max(8, segments);
    std::vector<juce::Point<float>> points(static_cast<std::size_t>(segments) + 1);
    for (int i = 0; i <= segments; ++i)
    {
        const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(segments);
        points[static_cast<std::size_t>(i)] = {frame.centre.x + (frame.radius * std::cos(angle)),
                                               frame.centre.y + (frame.radius * std::sin(angle))};
    }
    return points;
}

} // namespace multiscoper
