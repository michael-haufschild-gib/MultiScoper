/*
    MultiScoper - Stereo correlation meter
*/

#include "ui/panels/CorrelationMeter.h"

#include "ui/theme/Typography.h"

#include <algorithm>

namespace multiscoper
{

namespace
{
constexpr float kTrackHeight = 4.0f;
constexpr float kBottomMargin = 10.0f;
constexpr float kLabelWidth = 36.0f;
constexpr float kMaxTrackWidth = 240.0f;
constexpr float kWarningBelow = 0.3f;
} // namespace

CorrelationMeterLayout layoutCorrelationMeter(juce::Rectangle<float> bounds, float correlation) noexcept
{
    const float trackWidth = std::min(kMaxTrackWidth, bounds.getWidth() * 0.5f);
    const float trackX = bounds.getCentreX() - (trackWidth * 0.5f);
    const float trackY = bounds.getBottom() - kBottomMargin - kTrackHeight;
    const juce::Rectangle<float> track{trackX, trackY, trackWidth, kTrackHeight};

    const float clamped = std::clamp(correlation, -1.0f, 1.0f);
    const float markerX = track.getX() + ((clamped + 1.0f) * 0.5f * track.getWidth());
    const juce::Rectangle<float> label{track.getRight() + 6.0f, trackY - 5.0f, kLabelWidth, kTrackHeight + 10.0f};
    return {.track = track, .markerX = markerX, .label = label};
}

juce::Colour correlationColour(float correlation, const ColorTheme& theme) noexcept
{
    if (correlation < 0.0f)
        return theme.statusError;
    if (correlation < kWarningBelow)
        return theme.statusWarning;
    return theme.statusActive;
}

void drawCorrelationMeter(juce::Graphics& g, juce::Rectangle<float> bounds, float correlation, const ColorTheme& theme)
{
    const auto layout = layoutCorrelationMeter(bounds, correlation);
    const auto colour = correlationColour(correlation, theme);

    g.setColour(theme.gridMajor);
    g.fillRoundedRectangle(layout.track, kTrackHeight * 0.5f);
    g.setColour(theme.gridZeroLine);
    g.fillRect(juce::Rectangle<float>(1.0f, kTrackHeight + 4.0f).withCentre(layout.track.getCentre()));

    g.setColour(colour);
    g.fillRoundedRectangle(
        juce::Rectangle<float>(3.0f, kTrackHeight + 6.0f).withCentre({layout.markerX, layout.track.getCentreY()}),
        1.5f);

    g.setFont(Typography::caption().withHeight(9.0f));
    g.drawText((correlation >= 0.0f ? "+" : "") + juce::String(std::clamp(correlation, -1.0f, 1.0f), 2), layout.label,
               juce::Justification::centredLeft, false);
}

} // namespace multiscoper
