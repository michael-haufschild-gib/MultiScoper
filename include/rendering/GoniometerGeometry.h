/*
    MultiScoper - Goniometer (stereo field) screen geometry

    Shared by the software and OpenGL paths so both draw the same picture: the
    plotting circle, where each L/R pair lands, and the grid axes.
*/

#pragma once

#include <juce_graphics/juce_graphics.h>

#include <span>
#include <vector>

namespace multiscoper
{

/// The circular plotting area of a goniometer, centred in its bounds.
struct GoniometerFrame
{
    juce::Point<float> centre;
    float radius = 0.0f; // Full-scale mono reaches centre.y - radius
};

/// The largest circle that fits the bounds, inset so traces and labels stay inside.
[[nodiscard]] GoniometerFrame goniometerFrameFor(juce::Rectangle<float> bounds) noexcept;

/// Screen position of one L/R pair. scale is the display gain (auto-scale included);
/// the result is clamped to the frame's square so overloads stay on screen.
[[nodiscard]] juce::Point<float> goniometerPoint(const GoniometerFrame& frame, float left, float right,
                                                 float scale) noexcept;

/// Screen-space XY trace through the pairs (shorter channel's length).
void buildGoniometerTrace(std::vector<juce::Point<float>>& trace, std::span<const float> left,
                          std::span<const float> right, juce::Rectangle<float> bounds, float scale);

/// One grid line in screen space.
struct GoniometerGridLine
{
    juce::Point<float> from;
    juce::Point<float> to;
    bool major = false; // The L and R axes; mid/side axes and the circle are minor
};

/// Mid (vertical) and side (horizontal) axes plus the L and R diagonals.
[[nodiscard]] std::vector<GoniometerGridLine> goniometerAxes(const GoniometerFrame& frame);

/// The full-scale circle as a closed polyline with the given number of segments.
[[nodiscard]] std::vector<juce::Point<float>> goniometerCircle(const GoniometerFrame& frame, int segments);

} // namespace multiscoper
