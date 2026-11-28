/*
    MultiScoper - Trigger indicator

    Drawn over a triggered waveform: a dashed line and an edge marker at the trigger
    level in every displayed lane (the level applies to each channel), and a status
    badge — TRIG'D when the frame is aligned to a crossing, AUTO when no crossing was
    found and the frame free-runs on the newest samples.
*/

#pragma once

#include "ui/theme/ColorTheme.h"

#include <juce_graphics/juce_graphics.h>

#include <array>

namespace multiscoper
{

struct TriggerIndicatorLayout
{
    juce::Rectangle<float> area;   // Plot area the lines span
    std::array<float, 2> levelY{}; // Level line per lane, top lane first
    int lanes = 1;                 // 1 single-channel, 2 stacked stereo
    juce::Rectangle<float> badge;  // Status badge, top-right corner
};

/// Places the level where the trace draws that sample value (the shared WaveformLanes
/// mapping), clamped to the lane.
[[nodiscard]] TriggerIndicatorLayout layoutTriggerIndicator(juce::Rectangle<float> bounds, float level,
                                                            float verticalScale, bool stereoLanes) noexcept;

/// Badge text for a frame's trigger state.
[[nodiscard]] const char* triggerStatusText(bool frameTriggered) noexcept;

/// Badge colour: active when triggered, warning while free-running.
[[nodiscard]] juce::Colour triggerStatusColour(bool frameTriggered, const ColorTheme& theme) noexcept;

void drawTriggerIndicator(juce::Graphics& g, const TriggerIndicatorLayout& layout, bool frameTriggered,
                          const ColorTheme& theme);

} // namespace multiscoper
