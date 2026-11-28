/*
    MultiScoper - Crosshair Overlay Implementation
*/

#include "ui/layout/pane/overlays/CrosshairOverlay.h"

#include "ui/theme/Typography.h"

#include <cmath>

namespace multiscoper
{

namespace
{
constexpr float kSilenceFloor = 1.0e-5f; // -100 dBFS: below this a value reads as silent

/// A signal value and its level: "+0.500 (-6.0 dBFS)", "0.000 (silent)".
juce::String levelText(float value)
{
    const float magnitude = std::abs(value);
    if (magnitude < kSilenceFloor)
        return "0.000 (silent)";
    return juce::String(value > 0.0f ? "+" : "") + juce::String(value, 3) + " (" +
           juce::String(20.0f * std::log10(magnitude), 1) + " dBFS)";
}

juce::String timeText(float timeMs)
{
    return timeMs >= 1000.0f ? juce::String(timeMs / 1000.0f, 3) + " s" : juce::String(timeMs, 2) + " ms";
}
} // namespace

std::optional<juce::String> musicalPositionText(double beats, int beatsPerBar)
{
    if (beatsPerBar <= 0 || !std::isfinite(beats) || beats < 0.0)
        return std::nullopt;

    // Round to a whole percent of a beat first, so 1.4.99x reads 2.1.00, not 1.4.100
    auto const hundredths = std::llround(beats * 100.0);
    auto const wholeBeats = hundredths / 100;
    auto const percent = static_cast<int>(hundredths % 100);
    auto const bar = (wholeBeats / beatsPerBar) + 1;
    auto const beat = (wholeBeats % beatsPerBar) + 1;
    return juce::String(bar) + "." + juce::String(beat) + "." + juce::String(percent).paddedLeft('0', 2);
}

std::vector<CrosshairTooltipRow> crosshairTooltipRows(const CrosshairReadout& readout)
{
    using Kind = CrosshairTooltipRow::Kind;
    std::vector<CrosshairTooltipRow> rows;
    if (readout.position)
        rows.push_back({.label = "Pos", .text = *readout.position});
    rows.push_back({.label = "Time", .text = timeText(readout.timeMs)});
    rows.push_back({.label = readout.cursorLane.isEmpty() ? juce::String("Cursor") : "Cursor " + readout.cursorLane,
                    .text = levelText(readout.cursorValue)});

    rows.push_back({.kind = Kind::Source, .label = readout.source, .text = readout.mode, .swatch = readout.colour});
    if (readout.channels.empty())
        rows.push_back({.kind = Kind::Note, .label = "No data", .inSource = true});
    for (const auto& channel : readout.channels)
        rows.push_back({.label = channel.name,
                        .text = levelText(channel.value),
                        .inSource = true,
                        .emphasised = readout.channels.size() > 1 && channel.name == readout.cursorLane});
    return rows;
}

CrosshairOverlay::CrosshairOverlay(IThemeService& themeService) : ThemedComponent(themeService)
{
    setOpaque(false);
    setInterceptsMouseClicks(false, false); // Always click-through
}

CrosshairOverlay::CrosshairOverlay(IThemeService& themeService, const juce::String& testId)
    : CrosshairOverlay(themeService)
{
#if defined(TEST_HARNESS) || defined(MULTISCOPER_ENABLE_TEST_IDS)
    MULTISCOPER_REGISTER_TEST_ID(testId.toRawUTF8());
#else
    juce::ignoreUnused(testId);
#endif
}

CrosshairOverlay::~CrosshairOverlay() = default;

void CrosshairOverlay::setMousePosition(juce::Point<int> pos)
{
    if (mousePos_ != pos)
    {
        mousePos_ = pos;
        if (crosshairVisible_)
            repaint();
    }
}

void CrosshairOverlay::setReadout(std::optional<CrosshairReadout> readout)
{
    readout_ = std::move(readout);
    if (crosshairVisible_)
        repaint();
}

void CrosshairOverlay::setCrosshairVisible(bool visible)
{
    if (crosshairVisible_ != visible)
    {
        crosshairVisible_ = visible;
        repaint();
    }
}

void CrosshairOverlay::paint(juce::Graphics& g)
{
    if (!crosshairVisible_)
        return;

    paintCrosshairLines(g);
    paintTooltip(g);
}

void CrosshairOverlay::paintCrosshairLines(juce::Graphics& g)
{
    const auto& theme = getThemeService().getCurrentTheme();
    auto const bounds = getLocalBounds();

    g.setColour(theme.crosshairLine.withAlpha(LINE_OPACITY));

    // Vertical line
    g.drawVerticalLine(mousePos_.x, 0.0f, static_cast<float>(bounds.getHeight()));

    // Horizontal line
    g.drawHorizontalLine(mousePos_.y, 0.0f, static_cast<float>(bounds.getWidth()));
}

void CrosshairOverlay::paintTooltip(juce::Graphics& g)
{
    if (!readout_)
        return;

    using Kind = CrosshairTooltipRow::Kind;
    const auto rows = crosshairTooltipRows(*readout_);
    const auto& theme = getThemeService().getCurrentTheme();
    auto const tooltipBounds = calculateTooltipBounds(static_cast<int>(rows.size()));

    // Background
    g.setColour(theme.backgroundSecondary.withAlpha(TOOLTIP_BACKGROUND_OPACITY));
    g.fillRoundedRectangle(tooltipBounds.toFloat(), TOOLTIP_CORNER_RADIUS);

    // Border
    g.setColour(theme.controlBorder);
    g.drawRoundedRectangle(tooltipBounds.toFloat().reduced(0.5f), TOOLTIP_CORNER_RADIUS, 1.0f);

    auto contentBounds = tooltipBounds.reduced(TOOLTIP_PADDING);
    for (const auto& row : rows)
    {
        auto rowBounds = contentBounds.removeFromTop(TOOLTIP_ROW_HEIGHT);
        if (row.kind == Kind::Source)
        {
            // A divider sets the source block apart from the pointer's time and level
            g.setColour(theme.controlBorder.withAlpha(0.6f));
            g.drawHorizontalLine(rowBounds.getY(), static_cast<float>(rowBounds.getX()),
                                 static_cast<float>(rowBounds.getRight()));

            auto const swatch = rowBounds.removeFromLeft(TOOLTIP_INDENT)
                                    .toFloat()
                                    .withSizeKeepingCentre(static_cast<float>(TOOLTIP_SWATCH_SIZE),
                                                           static_cast<float>(TOOLTIP_SWATCH_SIZE));
            g.setColour(row.swatch);
            g.fillRoundedRectangle(swatch, 2.0f);

            g.setColour(theme.textSecondary);
            g.setFont(Typography::small());
            g.drawText(row.text, rowBounds, juce::Justification::centredRight);
            g.setColour(theme.textPrimary);
            g.setFont(Typography::smallBold());
            g.drawText(row.label, rowBounds.withTrimmedRight(TOOLTIP_MODE_WIDTH), juce::Justification::centredLeft,
                       true);
            continue;
        }

        if (row.inSource)
            rowBounds.removeFromLeft(TOOLTIP_INDENT);
        g.setColour(row.emphasised ? theme.textPrimary : theme.textSecondary);
        g.setFont(row.emphasised ? Typography::smallBold() : Typography::small());
        if (row.kind == Kind::Note)
        {
            g.drawText(row.label, rowBounds, juce::Justification::centredLeft);
            continue;
        }
        g.drawText(row.label, rowBounds.removeFromLeft(TOOLTIP_LABEL_WIDTH - (row.inSource ? TOOLTIP_INDENT : 0)),
                   juce::Justification::centredLeft);
        g.setColour(theme.textPrimary);
        g.setFont(row.inSource && !row.emphasised ? Typography::small() : Typography::smallBold());
        g.drawText(row.text, rowBounds, juce::Justification::centredRight);
    }
}

juce::Rectangle<int> CrosshairOverlay::calculateTooltipBounds(int rowCount) const
{
    int const tooltipWidth = TOOLTIP_LABEL_WIDTH + TOOLTIP_VALUE_WIDTH + (2 * TOOLTIP_PADDING);
    int const tooltipHeight = (rowCount * TOOLTIP_ROW_HEIGHT) + (2 * TOOLTIP_PADDING);

    auto const bounds = getLocalBounds();

    // Default position: offset to the right and below cursor
    int x = mousePos_.x + TOOLTIP_OFFSET_X;
    int y = mousePos_.y + TOOLTIP_OFFSET_Y;

    // Flip horizontally if would go off right edge
    if (x + tooltipWidth > bounds.getRight())
    {
        x = mousePos_.x - TOOLTIP_OFFSET_X - tooltipWidth;
    }

    // Flip vertically if would go off bottom edge
    if (y + tooltipHeight > bounds.getBottom())
    {
        y = mousePos_.y - TOOLTIP_OFFSET_Y - tooltipHeight;
    }

    // Clamp to bounds
    x = juce::jmax(bounds.getX(), juce::jmin(x, bounds.getRight() - tooltipWidth));
    y = juce::jmax(bounds.getY(), juce::jmin(y, bounds.getBottom() - tooltipHeight));

    return {x, y, tooltipWidth, tooltipHeight};
}

bool CrosshairOverlay::hitTest(int /*x*/, int /*y*/)
{
    // Always click-through
    return false;
}

} // namespace multiscoper
