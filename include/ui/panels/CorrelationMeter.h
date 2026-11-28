/*
    MultiScoper - Stereo correlation meter

    The bar drawn under a goniometer: -1 (out of phase) on the left, 0 (unrelated) in
    the middle, +1 (mono) on the right. Negative readings mean mono playback will lose
    level, so they are drawn in the error colour.
*/

#pragma once

#include "ui/theme/ColorTheme.h"

#include <juce_graphics/juce_graphics.h>

namespace multiscoper
{

struct CorrelationMeterLayout
{
    juce::Rectangle<float> track; // The -1 ... +1 bar
    float markerX = 0.0f;         // Where the reading sits on the track
    juce::Rectangle<float> label; // Numeric reading, right of the track
};

/// Places the meter along the bottom of bounds; correlation is clamped to [-1, 1].
[[nodiscard]] CorrelationMeterLayout layoutCorrelationMeter(juce::Rectangle<float> bounds, float correlation) noexcept;

/// Colour of a reading: error below 0, warning below 0.3, active otherwise.
[[nodiscard]] juce::Colour correlationColour(float correlation, const ColorTheme& theme) noexcept;

/// Paints the track, centre tick, marker and numeric reading along the bottom of bounds.
void drawCorrelationMeter(juce::Graphics& g, juce::Rectangle<float> bounds, float correlation, const ColorTheme& theme);

} // namespace multiscoper
