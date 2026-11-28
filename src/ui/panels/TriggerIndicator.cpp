/*
    MultiScoper - Trigger indicator
*/

#include "ui/panels/TriggerIndicator.h"

#include "ui/theme/Typography.h"

#include "rendering/WaveformLanes.h"

#include <algorithm>

namespace multiscoper
{

namespace
{
constexpr float kBadgeWidth = 44.0f;
constexpr float kBadgeHeight = 16.0f;
constexpr float kBadgeMargin = 6.0f;
constexpr float kMarkerWidth = 6.0f;
constexpr float kMarkerHalfHeight = 4.0f;
constexpr float kLineAlpha = 0.45f;
} // namespace

TriggerIndicatorLayout layoutTriggerIndicator(juce::Rectangle<float> bounds, float level, float verticalScale,
                                              bool stereoLanes) noexcept
{
    TriggerIndicatorLayout layout;
    layout.area = bounds;
    const auto lanes = waveformLanes(bounds.getY(), bounds.getHeight(), stereoLanes);
    layout.lanes = lanes.count;
    for (int i = 0; i < lanes.count; ++i)
    {
        const auto& lane = lanes.at(i);
        layout.levelY[static_cast<size_t>(i)] = drawnLaneY(lane, level, verticalScale);
    }
    layout.badge = {bounds.getRight() - kBadgeMargin - kBadgeWidth, bounds.getY() + kBadgeMargin, kBadgeWidth,
                    kBadgeHeight};
    return layout;
}

const char* triggerStatusText(bool frameTriggered) noexcept { return frameTriggered ? "TRIG'D" : "AUTO"; }

juce::Colour triggerStatusColour(bool frameTriggered, const ColorTheme& theme) noexcept
{
    return frameTriggered ? theme.controlActive : theme.statusWarning;
}

void drawTriggerIndicator(juce::Graphics& g, const TriggerIndicatorLayout& layout, bool frameTriggered,
                          const ColorTheme& theme)
{
    const auto& bounds = layout.area;
    const float dashes[] = {4.0f, 4.0f};
    for (int lane = 0; lane < layout.lanes; ++lane)
    {
        const float y = layout.levelY[static_cast<size_t>(lane)];
        g.setColour(theme.controlActive.withAlpha(kLineAlpha));
        g.drawDashedLine(juce::Line<float>(bounds.getX(), y, bounds.getRight(), y), dashes, 2, 1.0f);

        juce::Path marker;
        marker.addTriangle(bounds.getX(), y - kMarkerHalfHeight, bounds.getX() + kMarkerWidth, y, bounds.getX(),
                           y + kMarkerHalfHeight);
        g.setColour(theme.controlActive);
        g.fillPath(marker);
    }

    const auto colour = triggerStatusColour(frameTriggered, theme);
    g.setColour(theme.backgroundPane.withAlpha(0.75f));
    g.fillRoundedRectangle(layout.badge, 3.0f);
    g.setColour(colour.withAlpha(0.6f));
    g.drawRoundedRectangle(layout.badge.reduced(0.5f), 3.0f, 1.0f);
    g.setColour(colour);
    g.setFont(Typography::caption().withHeight(9.0f));
    g.drawText(triggerStatusText(frameTriggered), layout.badge, juce::Justification::centred, false);
}

} // namespace multiscoper
