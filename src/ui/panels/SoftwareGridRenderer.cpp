/*
    MultiScoper - Software Grid Renderer Implementation
    CPU-based grid rendering extracted from WaveformComponent
*/

#include "ui/panels/SoftwareGridRenderer.h"

#include "ui/theme/ThemeManager.h"
#include "ui/theme/Typography.h"

#include "rendering/GoniometerGeometry.h"

#include <cmath>

namespace multiscoper
{

SoftwareGridRenderer::SoftwareGridRenderer(IThemeService& themeService) : themeService_(themeService) {}

void SoftwareGridRenderer::setShowGrid(bool show)
{
    showGrid_ = show;
    gridConfig_.enabled = show;
}

void SoftwareGridRenderer::setGridConfig(const GridConfiguration& config)
{
    gridConfig_ = config;
    showGrid_ = config.enabled;
}

SoftwareGridRenderer::GridDivisions SoftwareGridRenderer::resolveGridDivisions(NoteInterval interval, int beatsPerBar)
{
    GridDivisions result;

    switch (interval)
    {
        case NoteInterval::WHOLE:
            result.count = beatsPerBar;
            result.barBased = true;
            break;
        case NoteInterval::TWO_BARS:
            result.count = 2;
            result.barBased = true;
            break;
        case NoteInterval::THREE_BARS:
            result.count = 3;
            result.barBased = true;
            break;
        case NoteInterval::FOUR_BARS:
            result.count = 4;
            result.barBased = true;
            break;
        case NoteInterval::EIGHT_BARS:
            result.count = 8;
            result.barBased = true;
            break;
        default:
            result.count = 4;
            result.barBased = false;
            break;
    }

    if (result.count <= 0)
        result.count = 1;
    return result;
}

void SoftwareGridRenderer::render(juce::Graphics& g, juce::Rectangle<int> bounds, ProcessingMode processingMode)
{
    if (!showGrid_)
        return;

    const auto& theme = themeService_.getCurrentTheme();

    if (processingMode == ProcessingMode::Goniometer)
    {
        drawGoniometerGrid(g, bounds);
        return;
    }

    if (processingMode == ProcessingMode::FullStereo)
    {
        int const halfHeight = bounds.getHeight() / 2;
        auto topBounds = bounds.removeFromTop(halfHeight);
        auto bottomBounds = bounds;

        drawChannelGrid(g, topBounds);
        drawChannelGrid(g, bottomBounds);

        g.setColour(theme.gridMajor);
        g.drawHorizontalLine(topBounds.getBottom(), static_cast<float>(bounds.getX()),
                             static_cast<float>(bounds.getRight()));

        g.setColour(theme.textSecondary.withAlpha(0.6f));
        // 10pt preserved — channel marker box is 20x14; upsize risks clipping.
        g.setFont(Typography::captionBold().withHeight(10.0f));
        g.drawText("L", topBounds.removeFromLeft(20).removeFromTop(14).translated(4, 2),
                   juce::Justification::centredLeft);
        g.drawText("R", bottomBounds.removeFromLeft(20).removeFromTop(14).translated(4, 2),
                   juce::Justification::centredLeft);
    }
    else
    {
        drawChannelGrid(g, bounds);
    }
}

void SoftwareGridRenderer::drawChannelGrid(juce::Graphics& g, juce::Rectangle<int> area)
{
    const auto& theme = themeService_.getCurrentTheme();
    int const height = area.getHeight();
    auto const centerY = static_cast<float>(area.getCentreY());

    // Minor horizontal lines (8 divisions)
    g.setColour(theme.gridMinor);
    const int numMinorLines = 8;
    for (int i = 1; i < numMinorLines; ++i)
    {
        float const y = static_cast<float>(area.getY()) +
                        ((static_cast<float>(i) / static_cast<float>(numMinorLines)) * static_cast<float>(height));
        if (std::abs(y - centerY) > 1.0f)
            // NOLINTNEXTLINE(bugprone-swapped-arguments)
            g.drawHorizontalLine(static_cast<int>(y), static_cast<float>(area.getX()),
                                 static_cast<float>(area.getRight()));
    }

    // Major horizontal lines (top/bottom quarters)
    g.setColour(theme.gridMajor);
    // NOLINTNEXTLINE(bugprone-swapped-arguments)
    g.drawHorizontalLine(static_cast<int>(static_cast<float>(area.getY()) + static_cast<float>(height) * 0.25f),
                         static_cast<float>(area.getX()), static_cast<float>(area.getRight()));
    // NOLINTNEXTLINE(bugprone-swapped-arguments)
    g.drawHorizontalLine(static_cast<int>(static_cast<float>(area.getY()) + static_cast<float>(height) * 0.75f),
                         static_cast<float>(area.getX()), static_cast<float>(area.getRight()));

    // Zero line
    g.setColour(theme.gridZeroLine);
    // NOLINTNEXTLINE(bugprone-swapped-arguments)
    g.drawHorizontalLine(static_cast<int>(centerY), static_cast<float>(area.getX()),
                         static_cast<float>(area.getRight()));

    // Vertical lines
    if (gridConfig_.timingMode == TimingMode::TIME)
        drawTimeVerticalLines(g, area);
    else
        drawMelodicVerticalLines(g, area);
}

void SoftwareGridRenderer::drawTimeVerticalLines(juce::Graphics& g, juce::Rectangle<int> area) const
{
    const auto& theme = themeService_.getCurrentTheme();
    int const width = area.getWidth();

    float durationMs = gridConfig_.visibleDurationMs;
    if (durationMs <= 0.0001f)
        durationMs = 1.0f;

    float targetStep = durationMs / 8.0f;
    if (targetStep <= 0.0f)
        targetStep = 1.0f;
    float magnitude = std::pow(10.0f, std::floor(std::log10(targetStep)));
    if (magnitude <= 0.0f || !std::isfinite(magnitude))
        magnitude = 1.0f;
    float const normalizedStep = targetStep / magnitude;

    float stepSize = NAN;
    if (normalizedStep < 2.0f)
        stepSize = 1.0f * magnitude;
    else if (normalizedStep < 5.0f)
        stepSize = 2.0f * magnitude;
    else
        stepSize = 5.0f * magnitude;

    g.setColour(theme.gridMajor.withAlpha(0.5f));

    int const numSteps = static_cast<int>(durationMs / stepSize);
    for (int step = 1; step <= numSteps; ++step)
    {
        float const t = static_cast<float>(step) * stepSize;
        float const x = static_cast<float>(area.getX()) + ((t / durationMs) * static_cast<float>(width));
        // NOLINTNEXTLINE(bugprone-swapped-arguments)
        g.drawVerticalLine(static_cast<int>(x), static_cast<float>(area.getY()), static_cast<float>(area.getBottom()));
    }
}

void SoftwareGridRenderer::drawMelodicVerticalLines(juce::Graphics& g, juce::Rectangle<int> area) const
{
    const auto& theme = themeService_.getCurrentTheme();
    int const width = area.getWidth();

    auto const div = resolveGridDivisions(gridConfig_.noteInterval, gridConfig_.timeSigNumerator);
    float const widthPerDiv = static_cast<float>(width) / static_cast<float>(div.count);

    // Major division lines
    for (int i = 1; i < div.count; ++i)
    {
        float const x = static_cast<float>(area.getX()) + (static_cast<float>(i) * widthPerDiv);
        g.setColour(div.barBased ? theme.gridMajor : theme.gridMajor.withAlpha(0.6f));
        // NOLINTNEXTLINE(bugprone-swapped-arguments)
        g.drawVerticalLine(static_cast<int>(x), static_cast<float>(area.getY()), static_cast<float>(area.getBottom()));
    }

    // Sub-beat lines within each bar for multi-bar modes
    if (div.barBased && gridConfig_.noteInterval >= NoteInterval::TWO_BARS && widthPerDiv > 40.0f)
    {
        int const subBeatsPerDiv = std::max(1, gridConfig_.timeSigNumerator);
        float const subBeatWidth = widthPerDiv / static_cast<float>(subBeatsPerDiv);
        g.setColour(theme.gridMinor.withAlpha(0.3f));

        for (int i = 0; i < div.count; ++i)
        {
            float const baseX = static_cast<float>(area.getX()) + (static_cast<float>(i) * widthPerDiv);
            for (int j = 1; j < subBeatsPerDiv; ++j)
            {
                float const x = baseX + (static_cast<float>(j) * subBeatWidth);
                // NOLINTNEXTLINE(bugprone-swapped-arguments)
                g.drawVerticalLine(static_cast<int>(x), static_cast<float>(area.getY()),
                                   static_cast<float>(area.getBottom()));
            }
        }
    }
}

juce::String SoftwareGridRenderer::formatTimeLabel(float ms)
{
    if (ms >= 1000.0f)
    {
        float const seconds = ms / 1000.0f;
        if (seconds >= 10.0f)
            return juce::String(static_cast<int>(seconds)) + "s";
        return juce::String(seconds, 1) + "s";
    }

    if (ms >= 1.0f)
    {
        if (ms >= 100.0f)
            return juce::String(static_cast<int>(ms)) + "ms";
        if (ms >= 10.0f)
            return juce::String(ms, 0) + "ms";
        return juce::String(ms, 1) + "ms";
    }

    return juce::String(ms * 1000.0f, 0) + "us";
}

float SoftwareGridRenderer::calculateGridStepSize(float totalDuration, int targetDivisions)
{
    if (totalDuration <= 0.0f || targetDivisions <= 0)
        return totalDuration;

    float const targetStep = totalDuration / static_cast<float>(targetDivisions);

    float const magnitude = std::pow(10.0f, std::floor(std::log10(targetStep)));
    if (magnitude <= 0.0f || !std::isfinite(magnitude))
        return targetStep;

    float const normalizedStep = targetStep / magnitude;

    float niceStep = NAN;
    if (normalizedStep < 1.5f)
        niceStep = 1.0f * magnitude;
    else if (normalizedStep < 3.5f)
        niceStep = 2.0f * magnitude;
    else if (normalizedStep < 7.5f)
        niceStep = 5.0f * magnitude;
    else
        niceStep = 10.0f * magnitude;

    return niceStep;
}

juce::String amplitudeAxisLabel(float value)
{
    if (std::abs(value) < 0.005f)
        return "0";
    auto text = juce::String(std::abs(value), 2);
    while (text.endsWithChar('0'))
        text = text.dropLastCharacters(1);
    if (text.endsWithChar('.'))
        text = text.dropLastCharacters(1);
    return (value > 0.0f ? "+" : "-") + text;
}

void SoftwareGridRenderer::renderLabels(juce::Graphics& g, juce::Rectangle<int> bounds, ProcessingMode processingMode,
                                        float verticalScale)
{
    const auto& theme = themeService_.getCurrentTheme();

    // 9pt axis labels preserved — grid label boxes tuned for this size.
    g.setFont(Typography::caption().withHeight(9.0f));
    g.setColour(theme.textSecondary.withAlpha(0.7f));

    if (processingMode == ProcessingMode::Goniometer)
    {
        drawGoniometerLabels(g, bounds);
        return;
    }

    int const height = bounds.getHeight();
    bool const isStereo = (processingMode == ProcessingMode::FullStereo);
    const int leftMargin = 22;

    // Time/beat axis labels
    if (gridConfig_.timingMode == TimingMode::TIME)
        drawTimeAxisLabels(g, bounds, leftMargin);
    else
        drawMelodicAxisLabels(g, bounds, leftMargin);

    // Amplitude axis labels
    g.setColour(theme.textSecondary.withAlpha(0.6f));

    if (isStereo)
    {
        int const halfHeight = height / 2;
        auto const topBounds = bounds.withHeight(halfHeight);
        auto const bottomBounds = bounds.withTrimmedTop(halfHeight);

        drawAmplitudeLabels(g, topBounds, true, "L", verticalScale);
        drawAmplitudeLabels(g, bottomBounds, true, "R", verticalScale);
    }
    else
    {
        drawAmplitudeLabels(g, bounds, false, "", verticalScale);
    }
}

void SoftwareGridRenderer::drawGoniometerGrid(juce::Graphics& g, juce::Rectangle<int> bounds) const
{
    const auto& theme = themeService_.getCurrentTheme();
    const auto frame = goniometerFrameFor(bounds.toFloat());

    for (const auto& line : goniometerAxes(frame))
    {
        g.setColour(line.major ? theme.gridMajor : theme.gridMinor);
        g.drawLine({line.from, line.to}, 1.0f);
    }

    g.setColour(theme.gridMajor);
    const float diameter = frame.radius * 2.0f;
    g.drawEllipse(juce::Rectangle<float>(diameter, diameter).withCentre(frame.centre), 1.0f);
}

void SoftwareGridRenderer::drawGoniometerLabels(juce::Graphics& g, juce::Rectangle<int> bounds) const
{
    const auto frame = goniometerFrameFor(bounds.toFloat());
    const auto axes = goniometerAxes(frame);
    constexpr float kBox = 14.0f;

    // Each label sits just outside the upper end of its axis.
    auto const labelAt = [&](juce::Point<float> anchor, juce::Point<float> outward, const char* text) {
        const auto centre = anchor + (outward * (kBox * 0.6f));
        g.drawText(text, juce::Rectangle<float>(kBox, kBox).withCentre(centre), juce::Justification::centred, false);
    };
    labelAt(axes[0].from, {0.0f, -1.0f}, "M");
    labelAt(axes[2].from, {-0.7f, -0.7f}, "L");
    labelAt(axes[3].from, {0.7f, -0.7f}, "R");
    labelAt(axes[1].to, {1.0f, 0.0f}, "S");
}

void SoftwareGridRenderer::drawTimeAxisLabels(juce::Graphics& g, juce::Rectangle<int> bounds, int leftMargin) const
{
    int const width = bounds.getWidth();
    float durationMs = gridConfig_.visibleDurationMs;
    if (durationMs <= 0.0001f)
        durationMs = 500.0f;

    float const stepSize = calculateGridStepSize(durationMs, 6);

    g.drawText("0", bounds.getX() + leftMargin, bounds.getBottom() - 14, 30, 12, juce::Justification::centredLeft);

    int const numLabelSteps = static_cast<int>((durationMs - (stepSize * 0.1f)) / stepSize);
    for (int step = 1; step <= numLabelSteps; ++step)
    {
        float const t = static_cast<float>(step) * stepSize;
        float const xRatio = t / durationMs;
        int const x = bounds.getX() + static_cast<int>(xRatio * static_cast<float>(width));

        juce::String const label = formatTimeLabel(t);
        int const labelWidth = 40;
        g.drawText(label, x - (labelWidth / 2), bounds.getBottom() - 14, labelWidth, 12, juce::Justification::centred);
    }

    juce::String const totalLabel = formatTimeLabel(durationMs);
    int const totalLabelWidth = 50;
    g.drawText(totalLabel, bounds.getRight() - totalLabelWidth - 2, bounds.getBottom() - 14, totalLabelWidth, 12,
               juce::Justification::centredRight);
}

void SoftwareGridRenderer::drawMelodicAxisLabels(juce::Graphics& g, juce::Rectangle<int> bounds, int leftMargin) const
{
    int const width = bounds.getWidth();
    auto const div = resolveGridDivisions(gridConfig_.noteInterval, gridConfig_.timeSigNumerator);
    float const widthPerDiv = static_cast<float>(width) / static_cast<float>(div.count);

    if (widthPerDiv >= 25.0f)
    {
        for (int i = 0; i < div.count; ++i)
        {
            int const x = bounds.getX() + static_cast<int>(static_cast<float>(i) * widthPerDiv);
            juce::String const label = juce::String(i + 1);

            int const labelWidth = 20;
            int const xPos = (i == 0) ? x + leftMargin : x - (labelWidth / 2);
            auto const justify = (i == 0) ? juce::Justification::centredLeft : juce::Justification::centred;

            g.drawText(label, xPos, bounds.getBottom() - 14, labelWidth, 12, justify);
        }
    }
}

void SoftwareGridRenderer::drawAmplitudeLabels(juce::Graphics& g, juce::Rectangle<int> area, bool showChannelLabel,
                                               const juce::String& channelLabel, float verticalScale)
{
    int const centerY = area.getCentreY();
    constexpr int labelWidth = 32;
    // The lane edges stand for +-1/scale: with gain or auto-scale applied, the labels
    // say what the trace is showing, not the unscaled full scale.
    float const edgeValue = verticalScale > 0.0f ? 1.0f / verticalScale : 1.0f;

    g.drawText(amplitudeAxisLabel(edgeValue), area.getX() + 2, area.getY() + 2, labelWidth, 12,
               juce::Justification::centredLeft);
    g.drawText("0", area.getX() + 2, centerY - 6, labelWidth, 12, juce::Justification::centredLeft);
    g.drawText(amplitudeAxisLabel(-edgeValue), area.getX() + 2, area.getBottom() - 26, labelWidth, 12,
               juce::Justification::centredLeft);

    if (showChannelLabel && !channelLabel.isEmpty())
    {
        g.setFont(Typography::captionBold().withHeight(10.0f));
        g.drawText(channelLabel, area.getRight() - 18, area.getY() + 2, 14, 12, juce::Justification::centredRight);
        // Reset back to axis label size for remaining draws in caller.
        g.setFont(Typography::caption().withHeight(9.0f));
    }
}

} // namespace multiscoper
