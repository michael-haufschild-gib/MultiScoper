/*
    MultiScoper - Pane Header Implementation
*/

#include "ui/layout/pane/PaneHeader.h"

#include "ui/components/ListItemIcons.h"
#include "ui/theme/ColorTheme.h"
#include "ui/theme/ThemeManager.h"
#include "ui/theme/Typography.h"

#include <cmath>
#include <utility>
#include <vector>

namespace multiscoper
{

namespace
{
// The header's tint over the pane background (PaneHeader::paint()).
constexpr float kHeaderTintAlpha = 0.08f;

// Keep in lockstep with PaneComponent's PANE_CORNER_RADIUS. Square corners
// per design.
constexpr float kPaneCornerRadius = 0.0f;
} // namespace

PaneHeader::PaneHeader(IThemeService& themeService) : themeService_(themeService) { setupComponents(); }

void PaneHeader::setupComponents()
{
    // Name label (inline editable)
    nameLabel_ = std::make_unique<InlineEditLabel>(themeService_, "pane_nameLabel");
    nameLabel_->setText("Pane", false);
    nameLabel_->setPlaceholder("Pane name...");
    nameLabel_->setFont(Typography::smallBold());
    nameLabel_->setTextJustification(juce::Justification::centredLeft);
    nameLabel_->onTextChanged = [this](const juce::String& newName) {
        // The legend starts where the name ends — re-flow.
        resized();
        repaint();
        if (onNameChanged)
            onNameChanged(newName);
    };
    addAndMakeVisible(*nameLabel_);

    // Action bar
    actionBar_ = std::make_unique<PaneActionBar>(themeService_);
    actionBar_->onActionTriggered = [this](PaneAction action, bool state) {
        if (onActionTriggered)
            onActionTriggered(action, state);
    };
    addAndMakeVisible(*actionBar_);

    // Close button
    closeButton_ = std::make_unique<MultiScoperButton>(themeService_, "", "pane_closeBtn");
    closeButton_->setVariant(ButtonVariant::Icon);
    closeButton_->setIconPath(ListItemIcons::createCloseIcon(14.0f));
    closeButton_->setIconPadding(7.0f); // +2px icon vs SPACING_SM default
    closeButton_->setTooltip("Close pane");
    closeButton_->onClick = [this] {
        if (onCloseRequested)
            onCloseRequested();
    };
    addAndMakeVisible(*closeButton_);
}

void PaneHeader::paintDragHandle(juce::Graphics& g, const juce::Rectangle<int>& handleBounds)
{
    int const totalIconHeight = (3 * DRAG_HANDLE_LINE_HEIGHT) + (2 * DRAG_HANDLE_LINE_SPACING);
    int const startY = handleBounds.getCentreY() - (totalIconHeight / 2);

    for (int i = 0; i < 3; ++i)
    {
        g.fillRect(handleBounds.getX() + DRAG_HANDLE_LEFT_MARGIN,
                   startY + (i * (DRAG_HANDLE_LINE_HEIGHT + DRAG_HANDLE_LINE_SPACING)), DRAG_HANDLE_LINE_WIDTH,
                   DRAG_HANDLE_LINE_HEIGHT);
    }
}

namespace
{
constexpr int kLegendDot = 7;       // Colour dot diameter
constexpr int kLegendDotGap = 4;    // Dot to name
constexpr int kLegendModeGap = 4;   // Name to mode
constexpr int kLegendGap = 12;      // Between entries
constexpr int kLegendMaxName = 140; // Longer names are cut with an ellipsis

int textWidth(const juce::Font& font, const juce::String& text)
{
    return static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(font, text)));
}

int nameWidth(const PaneHeader::LegendEntry& entry)
{
    return juce::jmin(kLegendMaxName, textWidth(Typography::smallBold(), entry.name));
}

int entryWidth(const PaneHeader::LegendEntry& entry)
{
    return kLegendDot + kLegendDotGap + nameWidth(entry) + kLegendModeGap +
           textWidth(Typography::caption(), processingModeLabel(entry.mode));
}

juce::String moreText(size_t hidden) { return "+" + juce::String(static_cast<int>(hidden)) + " more"; }
} // namespace

juce::Rectangle<int> PaneHeader::legendArea() const
{
    int const left = (nameLabel_ != nullptr ? nameLabel_->getRight() : DRAG_HANDLE_WIDTH) + (2 * PADDING);
    int const right = (actionBar_ != nullptr ? actionBar_->getX() : getWidth()) - PADDING;
    return {left, 0, juce::jmax(0, right - left), HEIGHT};
}

int PaneHeader::getShownLegendCount() const
{
    int const available = legendArea().getWidth();
    int all = 0;
    for (size_t i = 0; i < legend_.size(); ++i)
        all += entryWidth(legend_[i]) + (i > 0 ? kLegendGap : 0);
    if (all <= available)
        return static_cast<int>(legend_.size());

    // Not all fit: name as many as leave room for "+N more"
    int used = 0;
    int shown = 0;
    for (size_t i = 0; i < legend_.size(); ++i)
    {
        int const width = entryWidth(legend_[i]);
        if (used + width + kLegendGap + textWidth(Typography::caption(), moreText(legend_.size() - i - 1)) > available)
            break;
        used += width + kLegendGap;
        ++shown;
    }
    return shown;
}

void PaneHeader::paintLegend(juce::Graphics& g, const ColorTheme& theme) const
{
    auto area = legendArea();
    auto const shown = static_cast<size_t>(getShownLegendCount());
    for (size_t i = 0; i < shown; ++i)
    {
        auto const& entry = legend_[i];
        // A hidden trace stays listed, faded, so its colour can still be matched to its name
        float const alpha = entry.visible ? 1.0f : 0.4f;

        auto const dot = area.removeFromLeft(kLegendDot).withSizeKeepingCentre(kLegendDot, kLegendDot).toFloat();
        g.setColour(entry.colour.withMultipliedAlpha(alpha));
        g.fillEllipse(dot);
        area.removeFromLeft(kLegendDotGap);

        g.setFont(Typography::smallBold());
        g.setColour((entry.visible ? theme.textPrimary : theme.textMuted));
        g.drawText(entry.name, area.removeFromLeft(nameWidth(entry)), juce::Justification::centredLeft, true);
        area.removeFromLeft(kLegendModeGap);

        auto const mode = processingModeLabel(entry.mode);
        g.setFont(Typography::caption());
        g.setColour(theme.textSecondary.withMultipliedAlpha(alpha));
        g.drawText(mode, area.removeFromLeft(textWidth(Typography::caption(), mode)), juce::Justification::centredLeft,
                   false);
        area.removeFromLeft(kLegendGap);
    }

    if (shown < legend_.size())
    {
        g.setFont(Typography::caption());
        g.setColour(theme.textSecondary);
        g.drawText(moreText(legend_.size() - shown), area, juce::Justification::centredLeft, false);
    }
}

void PaneHeader::paint(juce::Graphics& g)
{
    const auto& theme = themeService_.getCurrentTheme();
    auto const boundsF = getLocalBounds().toFloat();

    // Tinted header background. Top corners are rounded to match the pane's
    // outline; bottom corners stay square because the body continues below.
    juce::Path headerPath;
    headerPath.addRoundedRectangle(boundsF.getX(), boundsF.getY(), boundsF.getWidth(), boundsF.getHeight(),
                                   kPaneCornerRadius, kPaneCornerRadius,
                                   /*curveTopLeft=*/true, /*curveTopRight=*/true,
                                   /*curveBottomLeft=*/false, /*curveBottomRight=*/false);
    g.setColour(theme.textPrimary.withAlpha(kHeaderTintAlpha));
    g.fillPath(headerPath);

    auto const handleBounds = getLocalBounds().removeFromLeft(DRAG_HANDLE_WIDTH);
    g.setColour(theme.textSecondary.withAlpha(0.5f));
    paintDragHandle(g, handleBounds);

    // The legend follows the name label (sized to its text in resized())
    paintLegend(g, theme);

    // Bottom hairline — straight line, safe because bottom corners are square.
    g.setColour(theme.textPrimary.withAlpha(0.12f));
    g.drawHorizontalLine(getHeight() - 1, 0.0f, static_cast<float>(getWidth()));
}

void PaneHeader::resized()
{
    // Close button (right side)
    closeButton_->setBounds(getWidth() - CLOSE_BUTTON_SIZE - 2, (HEIGHT - CLOSE_BUTTON_SIZE) / 2, CLOSE_BUTTON_SIZE,
                            CLOSE_BUTTON_SIZE);

    // Action bar (before close button)
    int const actionBarWidth = actionBar_->getPreferredWidth();
    actionBar_->setBounds(getWidth() - CLOSE_BUTTON_SIZE - 2 - PADDING - actionBarWidth, 0, actionBarWidth, HEIGHT);

    // Name label sized tightly to its rendered text width so the legend
    // follows the title rather than floating in mid-header. Capped at
    // NAME_LABEL_WIDTH for very long names.
    int const labelX = DRAG_HANDLE_WIDTH + PADDING;
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText(Typography::smallBold(), nameLabel_->getText(), 0.0f, 0.0f);
    auto const textWidth = static_cast<int>(std::ceil(glyphs.getBoundingBox(0, -1, true).getWidth())) + 2;
    int const reservedRight = actionBarWidth + CLOSE_BUTTON_SIZE + MIN_LEGEND_WIDTH + (PADDING * 4);
    int labelWidth = juce::jmin(NAME_LABEL_WIDTH, juce::jmax(0, getWidth() - labelX - reservedRight));
    labelWidth = juce::jmin(labelWidth, juce::jmax(0, textWidth));
    nameLabel_->setBounds(labelX, (HEIGHT - nameLabel_->getPreferredHeight()) / 2, labelWidth,
                          nameLabel_->getPreferredHeight());
}

void PaneHeader::mouseDown(const juce::MouseEvent& event)
{
    dragStartPos_ = event.getPosition();
    dragStartedForGesture_ = false;
}

void PaneHeader::mouseDrag(const juce::MouseEvent& event)
{
    if (dragStartedForGesture_ || !isInDragZone(dragStartPos_))
        return;

    const auto distance = event.getPosition().getDistanceFrom(dragStartPos_);
    if (distance <= DRAG_START_THRESHOLD_PX)
        return;

    dragStartedForGesture_ = true;
    if (onDragStarted)
        onDragStarted(event);
}

void PaneHeader::mouseMove(const juce::MouseEvent& event)
{
    if (isInDragZone(event.getPosition()))
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    else
        setMouseCursor(juce::MouseCursor::NormalCursor);
}

void PaneHeader::setPaneName(const juce::String& name)
{
    if (nameLabel_)
    {
        nameLabel_->setText(name, false);
        // The legend starts where the name ends — re-flow.
        resized();
        repaint();
    }
}

juce::String PaneHeader::getPaneName() const { return nameLabel_ ? nameLabel_->getText() : juce::String(); }

void PaneHeader::setLegend(std::vector<LegendEntry> entries)
{
    if (entries == legend_)
        return;
    legend_ = std::move(entries);

    juce::StringArray lines;
    for (auto const& entry : legend_)
        lines.add(entry.name + " - " + processingModeLabel(entry.mode) + (entry.visible ? "" : " (hidden)"));
    auto const summary = lines.joinIntoString("\n");
    setTooltip(summary);
    setDescription(summary); // What a screen reader announces for the header
    repaint();
}

bool PaneHeader::isInDragZone(juce::Point<int> pos) const
{
    // Drag zone is ONLY the drag handle area (left side)
    // Excludes the name label to allow clicking it for editing
    return pos.x >= 0 && pos.x < DRAG_HANDLE_WIDTH;
}

} // namespace multiscoper
