/*
    MultiScoper - Source List Item Implementation
    Rich source item rendering for SourceSelectorComponent
*/

#include "ui/components/SurfaceStyle.h"
#include "ui/panels/SourceSelectorComponent.h"
#include "ui/theme/Typography.h"

namespace multiscoper
{

namespace
{

juce::String describeActivity(SourceActivity activity)
{
    switch (activity)
    {
        case SourceActivity::Signal:
            return "Sending audio";
        case SourceActivity::Silent:
            return "Silent";
        case SourceActivity::Idle:
            break;
    }
    return "Not processing (track stopped, bypassed or removed)";
}

} // namespace

SourceListItem::SourceListItem(IThemeService& themeService, const SourceInfo& source)
    : themeService_(themeService)
    , sourceId_(source.sourceId)
    , name_(source.name.isEmpty() ? source.sourceId.id : source.name)
    , channelCount_(source.channelCount)
    , buffer_(source.buffer)
    , activity_(measureSourceActivity(source))
{
    setName(name_);
    setTooltip(describeActivity(activity_));
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void SourceListItem::refreshActivity(std::uint32_t nowMs)
{
    auto const buffer = buffer_.lock();
    auto const activity = buffer != nullptr ? measureSourceActivity(*buffer, nowMs) : SourceActivity::Idle;
    if (activity == activity_)
        return;
    activity_ = activity;
    setTooltip(describeActivity(activity_));
    repaint();
}

void SourceListItem::drawActivityIndicator(juce::Graphics& g, juce::Rectangle<float> bounds) const
{
    // Filled accent dot: sending audio. Dim dot: running but silent. Hollow ring: not processing.
    const auto& theme = themeService_.getCurrentTheme();
    constexpr float kDotSize = 8.0f;
    auto const dot = juce::Rectangle<float>(kDotSize, kDotSize).withCentre(bounds.getCentre());
    switch (activity_)
    {
        case SourceActivity::Signal:
            g.setColour(theme.statusActive);
            g.fillEllipse(dot);
            break;
        case SourceActivity::Silent:
            g.setColour(theme.textSecondary);
            g.fillEllipse(dot);
            break;
        case SourceActivity::Idle:
            g.setColour(theme.textSecondary);
            g.drawEllipse(dot.reduced(0.5f), 1.0f);
            break;
    }
}

void SourceListItem::paint(juce::Graphics& g)
{
    if (!matchesFilter_)
        return;

    const auto& theme = themeService_.getCurrentTheme();
    auto const glass = SurfaceStyle::fromTheme(theme);
    auto bounds = getLocalBounds().toFloat();

    // Background
    if (selected_)
    {
        g.setColour(glass.accentSubtle);
        g.fillRect(bounds.reduced(4, 2));
    }
    else if (hovered_)
    {
        g.setColour(glass.bgHover);
        g.fillRect(bounds.reduced(4, 2));
    }

    bounds = bounds.reduced(8, 4);

    // Source icon (left)
    auto const iconBounds = bounds.removeFromLeft(24);
    drawSourceIcon(g, iconBounds);

    bounds.removeFromLeft(8);

    // Activity indicator (right)
    drawActivityIndicator(g, bounds.removeFromRight(16));

    bounds.removeFromRight(4);

    // Channel badge (right)
    auto const badgeBounds = bounds.removeFromRight(50);
    juce::String const badgeText = channelCount_ == 2 ? "Stereo" : "Mono";
    juce::Colour const badgeColor = channelCount_ == 2 ? theme.controlActive : theme.textSecondary;
    constexpr float kBadgeAlpha = 0.2f;

    g.setColour(badgeColor.withAlpha(kBadgeAlpha));
    g.fillRect(badgeBounds.reduced(2, 6));
    // Theme-aware text — same-hue text on same-hue bg (blue-on-pale-blue /
    // gray-on-pale-gray) fails AA. Pick contrast-safe text.
    g.setColour(ColorTheme::pickContrastingText(
        ColorTheme::compositeOnBackground(badgeColor.withAlpha(kBadgeAlpha), theme.backgroundPrimary)));
    // Preserve 10pt — pre-sized 50px badge; upsize risks clipping.
    g.setFont(Typography::caption().withHeight(10.0f));
    g.drawText(badgeText, badgeBounds, juce::Justification::centred);

    bounds.removeFromRight(8);

    // Name (remaining space)
    g.setColour(selected_ ? glass.accent : theme.textPrimary);
    g.setFont(Typography::body());
    g.drawText(name_, bounds.toNearestInt(), juce::Justification::centredLeft, true);
}

void SourceListItem::drawSourceIcon(juce::Graphics& g, juce::Rectangle<float> bounds)
{
    const auto& theme = themeService_.getCurrentTheme();
    g.setColour(theme.textSecondary);
    // headerRegular: 16pt plain — bold variant would alter emoji/icon glyph metrics.
    g.setFont(Typography::headerRegular());

    // Use emoji/unicode icons based on source type detection
    juce::String const icon = getIconForSource();
    g.drawText(icon, bounds.toNearestInt(), juce::Justification::centred);
}

juce::String SourceListItem::getIconForSource() const
{
    // Detect source type from name and return appropriate icon
    auto const nameLower = name_.toLowerCase();

    if (nameLower.contains("vocal") || nameLower.contains("voice") || nameLower.contains("mic"))
        return juce::String::charToString(0x1F3A4); // Microphone
    if (nameLower.contains("drum") || nameLower.contains("perc"))
        return juce::String::charToString(0x1F941); // Drum
    if (nameLower.contains("bass"))
        return juce::String::charToString(0x1F3B8); // Guitar (bass)
    if (nameLower.contains("guitar") || nameLower.contains("gtr"))
        return juce::String::charToString(0x1F3B8); // Guitar
    if (nameLower.contains("synth") || nameLower.contains("keys") || nameLower.contains("piano"))
        return juce::String::charToString(0x1F3B9); // Keyboard
    if (nameLower.contains("master") || nameLower.contains("main") || nameLower.contains("mix"))
        return juce::String::charToString(0x1F50A); // Speaker

    // Default audio icon
    return juce::String::charToString(0x1F3B5); // Musical note
}

void SourceListItem::mouseEnter(const juce::MouseEvent& /*event*/)
{
    hovered_ = true;
    repaint();
}

void SourceListItem::mouseExit(const juce::MouseEvent& /*event*/)
{
    hovered_ = false;
    repaint();
}

void SourceListItem::mouseUp(const juce::MouseEvent& e)
{
    if (matchesFilter_ && getLocalBounds().contains(e.getPosition()) && onClick)
    {
        onClick(sourceId_);
    }
}

void SourceListItem::setSelected(bool selected)
{
    if (selected_ != selected)
    {
        selected_ = selected;
        repaint();
    }
}

void SourceListItem::setFilterMatch(bool matches)
{
    if (matchesFilter_ != matches)
    {
        matchesFilter_ = matches;
        setVisible(matches);
        repaint();
    }
}

bool SourceListItem::matchesFilter(const juce::String& filter) const
{
    if (filter.isEmpty())
        return true;
    return name_.containsIgnoreCase(filter);
}

//==============================================================================
// NoSourceItem implementation
//==============================================================================

NoSourceItem::NoSourceItem(IThemeService& themeService) : themeService_(themeService)
{
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void NoSourceItem::paint(juce::Graphics& g)
{
    const auto& theme = themeService_.getCurrentTheme();
    auto const bounds = getLocalBounds().toFloat();

    // Background on hover
    if (hovered_)
    {
        g.setColour(theme.textPrimary.withAlpha(0.08f));
        g.fillRect(bounds.reduced(4, 2));
    }

    // Separator line above
    g.setColour(theme.textPrimary.withAlpha(0.08f));
    g.drawHorizontalLine(2, 8.0f, bounds.getWidth() - 8.0f);

    // Icon and text
    g.setColour(theme.textSecondary);
    g.setFont(Typography::body());
    g.drawText(juce::String::charToString(0x26D4) + "  No Source (Disconnect)", bounds.reduced(12, 0).toNearestInt(),
               juce::Justification::centredLeft);
}

void NoSourceItem::mouseEnter(const juce::MouseEvent& /*event*/)
{
    hovered_ = true;
    repaint();
}

void NoSourceItem::mouseExit(const juce::MouseEvent& /*event*/)
{
    hovered_ = false;
    repaint();
}

void NoSourceItem::mouseUp(const juce::MouseEvent& e)
{
    if (getLocalBounds().contains(e.getPosition()) && onClick)
    {
        onClick();
    }
}

//==============================================================================
// SourceSelectorPopup implementation
//==============================================================================

SourceSelectorPopup::SourceSelectorPopup(IThemeService& themeService, IInstanceRegistry& instanceRegistry)
    : ThemedComponent(themeService)
    , instanceRegistry_(instanceRegistry)
{
    // Search input with magnifier icon
    searchInput_ = std::make_unique<MultiScoperTextField>(getThemeService(), TextFieldVariant::Search, "");
    searchInput_->setPlaceholder("Search sources...");
    searchInput_->setAccessibleName("Search sources");
    searchInput_->onTextChanged = [this](const juce::String& /*text*/) { handleFilterChange(); };
    addAndMakeVisible(*searchInput_);

    sectionHeader_ = std::make_unique<SectionHeader>(getThemeService(), "AVAILABLE SOURCES");
    addAndMakeVisible(*sectionHeader_);

    // List container and viewport
    listContainer_ = std::make_unique<juce::Component>();
    listViewport_ = std::make_unique<juce::Viewport>();
    listViewport_->setViewedComponent(listContainer_.get(), false);
    listViewport_->setScrollBarsShown(true, false);
    addAndMakeVisible(*listViewport_);

    // No Source option
    noSourceItem_ = std::make_unique<NoSourceItem>(getThemeService());
    noSourceItem_->onClick = [this] {
        if (onDisconnect)
            onDisconnect();
    };
    addAndMakeVisible(*noSourceItem_);

    // Register listeners
    instanceRegistry_.addListener(this);

    // Initial population
    refreshSources();
    updateThemeColors(getThemeService().getCurrentTheme());
    startTimerHz(ACTIVITY_REFRESH_HZ);
}

SourceSelectorPopup::~SourceSelectorPopup()
{
    stopTimer();
    instanceRegistry_.removeListener(this);
}

void SourceSelectorPopup::paint(juce::Graphics& g)
{
    const auto& theme = getTheme();
    g.fillAll(theme.backgroundPrimary);

    // Border (glass borderDefault)
    g.setColour(theme.textPrimary.withAlpha(0.12f));
    g.drawRect(getLocalBounds(), 1);
}

void SourceSelectorPopup::resized() { layoutContent(); }

void SourceSelectorPopup::layoutContent()
{
    auto bounds = getLocalBounds().reduced(8);

    // Search input at top
    searchInput_->setBounds(bounds.removeFromTop(SEARCH_HEIGHT));
    bounds.removeFromTop(4);

    // Section header
    sectionHeader_->setBounds(bounds.removeFromTop(HEADER_HEIGHT));
    bounds.removeFromTop(4);

    // No Source at bottom
    noSourceItem_->setBounds(bounds.removeFromBottom(NoSourceItem::ITEM_HEIGHT));
    bounds.removeFromBottom(4);

    // List viewport in remaining space
    listViewport_->setBounds(bounds);

    // Layout list items in container
    int listHeight = 0;
    int const itemWidth = bounds.getWidth() - 16; // Account for scrollbar

    for (auto& item : sourceItems_)
    {
        if (item->isVisible())
        {
            item->setBounds(0, listHeight, itemWidth, SourceListItem::ITEM_HEIGHT);
            listHeight += SourceListItem::ITEM_HEIGHT;
        }
    }

    listContainer_->setSize(itemWidth, std::max(listHeight, bounds.getHeight()));
}

void SourceSelectorPopup::setSelectedSourceId(const SourceId& sourceId)
{
    selectedSourceId_ = sourceId;
    for (auto& item : sourceItems_)
    {
        item->setSelected(item->getSourceId() == sourceId);
    }
}

void SourceSelectorPopup::refreshSources()
{
    // Clear existing items
    sourceItems_.clear();

    auto const sources = instanceRegistry_.getAllSources();

    for (const auto& source : sources)
    {
        auto item = std::make_unique<SourceListItem>(getThemeService(), source);
        item->setSelected(source.sourceId == selectedSourceId_);
        item->onClick = [this](const SourceId& id) {
            if (onSourceSelected)
                onSourceSelected(id);
        };
        listContainer_->addAndMakeVisible(*item);
        sourceItems_.push_back(std::move(item));
    }

    applyFilter();
}

void SourceSelectorPopup::refreshActivity()
{
    auto const nowMs = juce::Time::getMillisecondCounter();
    for (auto& item : sourceItems_)
        item->refreshActivity(nowMs);
}

void SourceSelectorPopup::handleFilterChange()
{
    currentFilter_ = searchInput_->getText();
    applyFilter();
}

void SourceSelectorPopup::applyFilter()
{
    for (auto& item : sourceItems_)
    {
        item->setFilterMatch(item->matchesFilter(currentFilter_));
    }
    layoutContent();
}

void SourceSelectorPopup::sourceAdded(const SourceId& /*sourceId*/)
{
    juce::Component::SafePointer<SourceSelectorPopup> const safeThis(this);
    juce::MessageManager::callAsync([safeThis] {
        if (safeThis != nullptr)
            safeThis->refreshSources();
    });
}

void SourceSelectorPopup::sourceRemoved(const SourceId& /*sourceId*/)
{
    juce::Component::SafePointer<SourceSelectorPopup> const safeThis(this);
    juce::MessageManager::callAsync([safeThis] {
        if (safeThis != nullptr)
            safeThis->refreshSources();
    });
}

void SourceSelectorPopup::sourceUpdated(const SourceId& /*sourceId*/)
{
    juce::Component::SafePointer<SourceSelectorPopup> const safeThis(this);
    juce::MessageManager::callAsync([safeThis] {
        if (safeThis != nullptr)
            safeThis->refreshSources();
    });
}

void SourceSelectorPopup::onThemeChanged(const ColorTheme& newTheme) { updateThemeColors(newTheme); }

void SourceSelectorPopup::updateThemeColors(const ColorTheme& /*newTheme*/)
{
    // MultiScoperTextField and SectionHeader both subclass ThemedComponent and
    // react to theme changes on their own. No per-field colour push needed.
}

int SourceSelectorPopup::getPreferredHeight() const
{
    int const numItems = static_cast<int>(sourceItems_.size());
    int listHeight = numItems * SourceListItem::ITEM_HEIGHT;
    int const minListHeight = 100;
    int const maxListHeight = 300;

    listHeight = std::max(minListHeight, std::min(listHeight, maxListHeight));

    // Must match layoutContent(): reduced(8) top/bottom + spacing between sections
    return 8 + SEARCH_HEIGHT + 4 + HEADER_HEIGHT + 4 + listHeight + 4 + NoSourceItem::ITEM_HEIGHT + 8;
}

//==============================================================================
// SourceSelectorComponent implementation
//==============================================================================

} // namespace multiscoper
