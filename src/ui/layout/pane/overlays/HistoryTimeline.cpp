/*
    MultiScoper - History Timeline Implementation
*/

#include "ui/layout/pane/overlays/HistoryTimeline.h"

#include "ui/components/ComponentConstants.h"
#include "ui/theme/Typography.h"

#include <algorithm>
#include <cmath>

namespace multiscoper
{

namespace
{
constexpr double kKeyStepWindows = 0.25; // arrow keys move a quarter window
constexpr float kTrackHeight = 8.0f;
constexpr float kNowMarkerWidth = 2.0f;
} // namespace

double HistoryTimelineState::maxOffsetSeconds() const { return std::max(0.0, lengthSeconds - windowSeconds); }

juce::String historyOffsetText(double offsetSeconds)
{
    if (offsetSeconds < 0.0005)
        return "now";
    return juce::String::charToString(static_cast<juce::juce_wchar>(0x2212)) +
           juce::String(offsetSeconds, offsetSeconds < 10.0 ? 2 : 1) + " s";
}

HistoryTimeline::HistoryTimeline(IThemeService& themeService) : ThemedComponent(themeService)
{
    setTestId("pane_historyTimeline");
    setWantsKeyboardFocus(true);
    setTitle("History position");
    setTooltip("Held history: drag, or scroll sideways over the pane, to move through it");

    liveButton_ = std::make_unique<MultiScoperButton>(themeService, "Live", "pane_liveBtn");
    liveButton_->setVariant(ButtonVariant::Ghost);
    liveButton_->setTooltip("Release the hold and show live audio");
    liveButton_->onClick = [this] {
        if (onLive)
            onLive();
    };
    addAndMakeVisible(*liveButton_);
}

HistoryTimeline::~HistoryTimeline() = default;

void HistoryTimeline::registerTestId() { MULTISCOPER_REGISTER_TEST_ID(testId_); }

void HistoryTimeline::setState(const HistoryTimelineState& state)
{
    // Called on holds, scrubs and window changes only, never per frame.
    state_ = state;
    repaint();
    if (const auto* handler = getAccessibilityHandler())
        handler->notifyAccessibilityEvent(juce::AccessibilityEvent::valueChanged);
}

juce::Rectangle<float> HistoryTimeline::getTrackBounds() const
{
    auto area = getLocalBounds().toFloat();
    area.removeFromLeft(static_cast<float>(READOUT_WIDTH));
    area.removeFromRight(static_cast<float>(LIVE_WIDTH));
    return area.withSizeKeepingCentre(std::max(0.0f, area.getWidth() - 2.0f * ComponentLayout::SPACING_SM),
                                      kTrackHeight);
}

double HistoryTimeline::secondsBeforeNowAt(float x) const
{
    auto const track = getTrackBounds();
    if (track.getWidth() <= 0.0f || state_.lengthSeconds <= 0.0)
        return 0.0;
    double const fromLeft = std::clamp((x - track.getX()) / track.getWidth(), 0.0f, 1.0f);
    return (1.0 - fromLeft) * state_.lengthSeconds;
}

void HistoryTimeline::resized() { liveButton_->setBounds(getLocalBounds().removeFromRight(LIVE_WIDTH).reduced(0, 1)); }

void HistoryTimeline::paint(juce::Graphics& g)
{
    const auto& theme = getTheme();
    auto bounds = getLocalBounds().toFloat();
    g.setColour(theme.backgroundSecondary);
    g.fillRect(bounds);
    g.setColour(theme.divider);
    g.drawHorizontalLine(0, bounds.getX(), bounds.getRight());

    g.setFont(Typography::small());
    g.setColour(theme.textPrimary);
    g.drawText(historyOffsetText(state_.offsetSeconds),
               bounds.removeFromLeft(static_cast<float>(READOUT_WIDTH)).reduced(ComponentLayout::SPACING_SM, 0.0f),
               juce::Justification::centredRight, false);

    auto const track = getTrackBounds();
    if (track.isEmpty())
        return;
    g.setColour(theme.controlBackground);
    g.fillRoundedRectangle(track, ComponentLayout::RADIUS_SM);

    if (state_.lengthSeconds > 0.0)
    {
        auto const xAt = [&](double secondsBeforeNow) {
            return track.getRight() - static_cast<float>(secondsBeforeNow / state_.lengthSeconds) * track.getWidth();
        };
        double const viewStart = std::min(state_.lengthSeconds, state_.offsetSeconds + state_.windowSeconds);
        juce::Rectangle<float> view{xAt(viewStart), track.getY(), 0.0f, track.getHeight()};
        view.setRight(std::max(xAt(state_.offsetSeconds), view.getX() + 2.0f));
        g.setColour(theme.controlActive.withAlpha(0.45f));
        g.fillRoundedRectangle(view, ComponentLayout::RADIUS_SM);
        g.setColour(theme.controlActive);
        g.drawRoundedRectangle(view, ComponentLayout::RADIUS_SM, 1.0f);
    }

    // "Now": the moment of freezing, at the track's right end
    g.setColour(theme.textHighlight);
    g.fillRect(track.getRight() - kNowMarkerWidth, track.getY() - 2.0f, kNowMarkerWidth, track.getHeight() + 4.0f);

    if (hasKeyboardFocus(false))
    {
        g.setColour(theme.controlActive);
        g.drawRoundedRectangle(track.expanded(2.0f), ComponentLayout::RADIUS_SM, 1.0f);
    }
}

void HistoryTimeline::scrubTo(double offsetSeconds) const
{
    if (onScrub)
        onScrub(offsetSeconds);
}

void HistoryTimeline::mouseDown(const juce::MouseEvent& event)
{
    double const at = secondsBeforeNowAt(event.position.x);
    bool const insideView = at >= state_.offsetSeconds && at <= state_.offsetSeconds + state_.windowSeconds;
    grabFromViewEnd_ = insideView ? at - state_.offsetSeconds : state_.windowSeconds / 2.0;
    scrubTo(at - grabFromViewEnd_);
}

void HistoryTimeline::mouseDrag(const juce::MouseEvent& event)
{
    scrubTo(secondsBeforeNowAt(event.position.x) - grabFromViewEnd_);
}

bool HistoryTimeline::keyPressed(const juce::KeyPress& key)
{
    double const step = std::max(state_.windowSeconds * kKeyStepWindows, 0.001);
    if (key.isKeyCode(juce::KeyPress::leftKey))
        scrubTo(state_.offsetSeconds + step);
    else if (key.isKeyCode(juce::KeyPress::rightKey))
        scrubTo(state_.offsetSeconds - step);
    else if (key.isKeyCode(juce::KeyPress::homeKey))
        scrubTo(state_.maxOffsetSeconds());
    else if (key.isKeyCode(juce::KeyPress::endKey))
        scrubTo(0.0);
    else
        return false;
    return true;
}

void HistoryTimeline::focusGained(FocusChangeType /*cause*/) { repaint(); }

void HistoryTimeline::focusLost(FocusChangeType /*cause*/) { repaint(); }

std::unique_ptr<juce::AccessibilityHandler> HistoryTimeline::createAccessibilityHandler()
{
    // A slider over "seconds before now": screen readers read and set the view's position.
    class Value final : public juce::AccessibilityValueInterface
    {
    public:
        explicit Value(HistoryTimeline& owner) : owner_(owner) {}
        bool isReadOnly() const override { return false; }
        double getCurrentValue() const override { return owner_.state_.offsetSeconds; }
        void setValue(double newValue) override { owner_.scrubTo(newValue); }
        juce::String getCurrentValueAsString() const override { return historyOffsetText(getCurrentValue()); }
        void setValueAsString(const juce::String& newValue) override { setValue(newValue.getDoubleValue()); }
        AccessibleValueRange getRange() const override
        {
            return {{.min = 0.0, .max = std::max(owner_.state_.maxOffsetSeconds(), 0.001)},
                    std::max(owner_.state_.windowSeconds * kKeyStepWindows, 0.001)};
        }

    private:
        HistoryTimeline& owner_;
    };
    return std::make_unique<juce::AccessibilityHandler>(
        *this, juce::AccessibilityRole::slider, juce::AccessibilityActions{},
        juce::AccessibilityHandler::Interfaces{std::make_unique<Value>(*this)});
}

} // namespace multiscoper
