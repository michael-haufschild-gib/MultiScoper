/*
    MultiScoper - Segmented Button Bar Implementation
    Flat-surface segmented control with a spring-animated sliding indicator.
*/

#include "ui/components/SegmentedButtonBar.h"

#include "ui/components/AnimationSettings.h"
#include "ui/components/SurfacePainter.h"

#include <algorithm>
#include <utility>

namespace multiscoper
{

SegmentedButtonBar::SegmentedButtonBar(IThemeService& themeService) : ThemedComponent(themeService)
{
    setWantsKeyboardFocus(true);
    indicatorSpring_.position = 0.0f;
}

SegmentedButtonBar::~SegmentedButtonBar() { stopTimer(); }

void SegmentedButtonBar::paint(juce::Graphics& g)
{
    auto const bounds = getLocalBounds().toFloat();
    const auto& surface = getSurface();

    // Container: flat input styling on the entire bar. Honour real keyboard
    // focus so keyboard users get the focus affordance around the whole bar
    // (the bar itself handles left/right navigation between segments).
    bool const barFocused = hasKeyboardFocus(true);
    SurfacePainter::paintInput(g, bounds, surface, 0.0f, barFocused, false);

    // Sliding indicator behind the active button
    if (!buttons_.empty() && selectedId_ >= 0)
    {
        float const indicatorX = indicatorSpring_.position;
        float const indicatorH = bounds.getHeight() - 4.0f;
        float const indicatorY = bounds.getY() + 2.0f;

        auto const indicatorBounds =
            juce::Rectangle<float>(indicatorX + 2.0f, indicatorY, indicatorWidth_ - 4.0f, indicatorH);

        // Fill with accentSubtle
        g.setColour(surface.accentSubtle);
        g.fillRect(indicatorBounds);

        // Border with accentMuted. Inset the stroke by half its width so the
        // 1px outline lands inside the fill bounds.
        g.setColour(surface.accentMuted);
        auto const strokeBounds = indicatorBounds.reduced(0.5f);
        g.drawRect(strokeBounds, 1.0f);
    }
}

void SegmentedButtonBar::resized()
{
    if (buttons_.empty())
        return;

    auto const bounds = getLocalBounds();
    int const numButtons = static_cast<int>(buttons_.size());

    // Segments share the bar equally and never extend past it: a segment laid
    // out beyond the bounds is clipped and cannot be clicked. Parents that want
    // wider segments give the bar more room.
    int const buttonWidth = bounds.getWidth() / numButtons;
    int const totalWidth = buttonWidth * numButtons;

    // Centre the rounding remainder (< numButtons px)
    int const startX = (bounds.getWidth() - totalWidth) / 2;

    for (size_t i = 0; std::cmp_less(i, numButtons); ++i)
    {
        buttons_[i]->setBounds(startX + (static_cast<int>(i) * buttonWidth), 0, buttonWidth, bounds.getHeight());
    }

    // Update indicator width and position after layout. The `animate` arg
    // is off on the very first resize (initial layout should snap) and on
    // thereafter (subsequent resizes smoothly animate the indicator).
    indicatorWidth_ = static_cast<float>(buttonWidth);
    updateIndicatorTarget(indicatorInitialized_);

    if (!indicatorInitialized_ && selectedId_ >= 0)
    {
        // First layout — snap indicator to position without animation
        int const idx = getSelectedIndex();
        if (idx >= 0)
        {
            indicatorSpring_.position = static_cast<float>(buttons_[static_cast<size_t>(idx)]->getX());
            indicatorSpring_.target = indicatorSpring_.position;
            indicatorInitialized_ = true;
        }
    }
}

void SegmentedButtonBar::addButton(const juce::String& label, int id, const juce::String& testId,
                                   const juce::String& tooltip)
{
    auto button = std::make_unique<MultiScoperButton>(getThemeService(), label, testId);

    // Configure as transparent segment button — the bar paints the indicator
    button->setToggleable(true);
    button->setVariant(ButtonVariant::Ghost);
    button->setButtonId(id);

    // Set tooltip if provided
    if (tooltip.isNotEmpty())
        button->setTooltip(tooltip);

    // Set up click handler
    button->onClick = [this, id] { handleButtonClick(id); };

    addAndMakeVisible(*button);
    buttons_.push_back(std::move(button));

    // Update segment positions for all buttons
    updateButtonStates();

    // If this is the first button and nothing is selected, select it
    if (buttons_.size() == 1 && selectedId_ == -1)
        setSelectedId(id, juce::dontSendNotification);

    resized();
}

void SegmentedButtonBar::addButtonWithPath(const juce::Path& iconPath, int id, const juce::String& testId,
                                           const juce::String& tooltip)
{
    auto button = std::make_unique<MultiScoperButton>(getThemeService(), juce::String{}, testId);

    // Configure as transparent segment button with path icon
    button->setToggleable(true);
    button->setVariant(ButtonVariant::Ghost);
    button->setButtonId(id);
    button->setIconPath(iconPath);

    // Set tooltip if provided
    if (tooltip.isNotEmpty())
        button->setTooltip(tooltip);

    // Set up click handler
    button->onClick = [this, id] { handleButtonClick(id); };

    addAndMakeVisible(*button);
    buttons_.push_back(std::move(button));

    // Update segment positions for all buttons
    updateButtonStates();

    // If this is the first button and nothing is selected, select it
    if (buttons_.size() == 1 && selectedId_ == -1)
        setSelectedId(id, juce::dontSendNotification);

    resized();
}

void SegmentedButtonBar::setButtonTooltip(int id, const juce::String& tooltip)
{
    for (auto& button : buttons_)
    {
        if (button->getButtonId() == id)
        {
            button->setTooltip(tooltip);
            break;
        }
    }
}

void SegmentedButtonBar::clearButtons()
{
    buttons_.clear();
    selectedId_ = -1;
    indicatorInitialized_ = false;
    stopTimer();
}

void SegmentedButtonBar::setSelectedId(int id, juce::NotificationType notification)
{
    if (selectedId_ != id)
    {
        selectedId_ = id;

        for (auto& button : buttons_)
        {
            button->setToggled(button->getButtonId() == id, false);
        }

        updateIndicatorTarget(true);

        if (notification != juce::dontSendNotification && onSelectionChanged)
            onSelectionChanged(id);
    }
}

void SegmentedButtonBar::setEnabled(bool enabled)
{
    if (enabled_ != enabled)
    {
        enabled_ = enabled;
        juce::Component::setEnabled(enabled);
        setAlpha(enabled ? 1.0f : 0.5f);

        for (auto& button : buttons_)
        {
            button->setEnabled(enabled);
        }
    }
}

void SegmentedButtonBar::handleButtonClick(int id)
{
    if (enabled_)
        setSelectedId(id, juce::sendNotificationSync);
}

void SegmentedButtonBar::updateButtonStates()
{
    // No per-button segment position needed — buttons use Ghost variant (transparent)
    // The sliding indicator provides the visual selection feedback
    for (auto& button : buttons_)
    {
        button->setSegmentPosition(SegmentPosition::None);
    }
}

void SegmentedButtonBar::updateIndicatorTarget(bool animate)
{
    int const idx = getSelectedIndex();
    if (idx < 0 || buttons_.empty())
        return;

    auto const targetX = static_cast<float>(buttons_[static_cast<size_t>(idx)]->getX());

    if (animate && indicatorInitialized_ && AnimationSettings::shouldUseSpringAnimations())
    {
        indicatorSpring_.setTarget(targetX);
        startTimerHz(ComponentLayout::ANIMATION_FPS);
    }
    else
    {
        indicatorSpring_.position = targetX;
        indicatorSpring_.target = targetX;
        indicatorSpring_.velocity = 0.0f;
        indicatorInitialized_ = true;
        repaint();
    }
}

int SegmentedButtonBar::getSelectedIndex() const
{
    for (size_t i = 0; i < buttons_.size(); ++i)
    {
        if (buttons_[i]->getButtonId() == selectedId_)
            return static_cast<int>(i);
    }
    return -1;
}

void SegmentedButtonBar::focusGained(FocusChangeType /*cause*/) { repaint(); }

void SegmentedButtonBar::focusLost(FocusChangeType /*cause*/) { repaint(); }

bool SegmentedButtonBar::keyPressed(const juce::KeyPress& key)
{
    if (!enabled_ || buttons_.empty())
        return false;

    int const currentIndex = getSelectedIndex();
    int const numButtons = static_cast<int>(buttons_.size());

    if (key == juce::KeyPress::leftKey)
    {
        // Move to previous segment (wrap around)
        int const newIndex = (currentIndex <= 0) ? numButtons - 1 : currentIndex - 1;
        setSelectedId(buttons_[static_cast<size_t>(newIndex)]->getButtonId(), juce::sendNotificationSync);
        return true;
    }
    if (key == juce::KeyPress::rightKey)
    {
        // Move to next segment (wrap around)
        int const newIndex = (currentIndex >= numButtons - 1) ? 0 : currentIndex + 1;
        setSelectedId(buttons_[static_cast<size_t>(newIndex)]->getButtonId(), juce::sendNotificationSync);
        return true;
    }

    return false;
}

void SegmentedButtonBar::timerCallback()
{
    indicatorSpring_.advance();

    if (indicatorSpring_.isSettled())
        stopTimer();

    repaint();
}

} // namespace multiscoper
