/*
    MultiScoper - Color Picker Component Implementation
*/

#include "ui/components/MultiScoperColorPicker.h"

namespace multiscoper
{

MultiScoperColorPicker::MultiScoperColorPicker(IThemeService& themeService, const juce::String& testId)
    : ThemedComponent(themeService)
{
    if (testId.isNotEmpty())
        setTestId(testId);
    currentColor_ = juce::Colours::red;
    originalColor_ = currentColor_;

    // Hex entry: the field only reports text the validator accepts, so a partial entry changes nothing
    hexInput_ = testId.isNotEmpty() ? std::make_unique<MultiScoperTextField>(getThemeService(), testId + "_hex")
                                    : std::make_unique<MultiScoperTextField>(getThemeService());
    hexInput_->setPlaceholder("#RRGGBB");
    hexInput_->setAccessibleName("Hex colour");
    hexInput_->setValidator([this](const juce::String& text) { return parseHex(text, showAlpha_).has_value(); });
    hexInput_->onTextChanged = [this](const juce::String& text) { applyHexText(text); };
    addAndMakeVisible(*hexInput_);
    updateHexField();
}

std::optional<juce::Colour> MultiScoperColorPicker::parseHex(const juce::String& text, bool withAlpha)
{
    auto digits = text.trim();
    if (digits.startsWithChar('#'))
        digits = digits.substring(1);
    if (!digits.containsOnly("0123456789abcdefABCDEF"))
        return std::nullopt;
    // The field shows alpha first (Colour::toDisplayString), so accept the same order back
    if (digits.length() == 6)
        return juce::Colour::fromString("FF" + digits);
    if (withAlpha && digits.length() == 8)
        return juce::Colour::fromString(digits);
    return std::nullopt;
}

void MultiScoperColorPicker::applyHexText(const juce::String& text)
{
    auto const colour = parseHex(text, showAlpha_);
    if (colour.has_value() && *colour != currentColor_)
        setColor(*colour);
}

void MultiScoperColorPicker::registerTestId() { MULTISCOPER_REGISTER_TEST_ID(testId_); }

MultiScoperColorPicker::~MultiScoperColorPicker() = default;

void MultiScoperColorPicker::setColor(juce::Colour color, bool notify)
{
    currentColor_ = color;

    hue_ = color.getHue();
    saturation_ = color.getSaturation();
    brightness_ = color.getBrightness();
    alpha_ = color.getFloatAlpha();

    updateHexField();
    repaint();

    if (notify && onColorChanged)
        onColorChanged(currentColor_);
}

void MultiScoperColorPicker::setOriginalColor(juce::Colour color)
{
    originalColor_ = color;
    repaint();
}

void MultiScoperColorPicker::setMode(Mode mode)
{
    if (mode_ != mode)
    {
        mode_ = mode;
        repaint();
    }
}

void MultiScoperColorPicker::setShowAlpha(bool show)
{
    if (showAlpha_ != show)
    {
        showAlpha_ = show;
        // Hex display format depends on showAlpha_ (AARRGGBB vs RRGGBB);
        // refresh the field so toggling doesn't leave stale text.
        updateHexField();
        resized();
    }
}

void MultiScoperColorPicker::setShowHexInput(bool show)
{
    if (showHexInput_ != show)
    {
        showHexInput_ = show;
        hexInput_->setVisible(show);
        resized();
    }
}

void MultiScoperColorPicker::setShowPreview(bool show)
{
    if (showPreview_ != show)
    {
        showPreview_ = show;
        resized();
    }
}

int MultiScoperColorPicker::getPreferredHeight() const
{
    int height = GRADIENT_SIZE + SLIDER_SPACING + SLIDER_HEIGHT; // Gradient + hue slider

    if (showAlpha_)
        height += SLIDER_SPACING + SLIDER_HEIGHT;

    if (showPreview_ || showHexInput_)
        height += SLIDER_SPACING + PREVIEW_HEIGHT;

    return height;
}

// paint, paintSquareMode, paintWheelMode, updateGradientCache, paintHueSlider,
// paintAlphaSlider, paintPreview are in MultiScoperColorPickerCalc.cpp

juce::Rectangle<int> MultiScoperColorPicker::getGradientBounds() const { return {0, 0, getWidth(), GRADIENT_SIZE}; }

juce::Rectangle<int> MultiScoperColorPicker::getHueSliderBounds() const
{
    return {0, GRADIENT_SIZE + SLIDER_SPACING, getWidth(), SLIDER_HEIGHT};
}

juce::Rectangle<int> MultiScoperColorPicker::getAlphaSliderBounds() const
{
    int const y = GRADIENT_SIZE + SLIDER_SPACING + SLIDER_HEIGHT + SLIDER_SPACING;
    return {0, y, getWidth(), SLIDER_HEIGHT};
}

juce::Rectangle<int> MultiScoperColorPicker::getPreviewBounds() const
{
    int y = GRADIENT_SIZE + SLIDER_SPACING + SLIDER_HEIGHT;
    if (showAlpha_)
        y += SLIDER_SPACING + SLIDER_HEIGHT;
    y += SLIDER_SPACING;

    if (!showPreview_)
        return {0, y, 0, PREVIEW_HEIGHT};

    int const width = showHexInput_ ? (getWidth() / 2) - 4 : getWidth();
    return {0, y, width, PREVIEW_HEIGHT};
}

juce::Rectangle<int> MultiScoperColorPicker::getHexInputBounds() const
{
    auto const previewBounds = getPreviewBounds();
    if (!showPreview_)
        return {0, previewBounds.getY(), getWidth(), PREVIEW_HEIGHT};

    return {previewBounds.getRight() + 8, previewBounds.getY(), getWidth() - previewBounds.getRight() - 8,
            PREVIEW_HEIGHT};
}

void MultiScoperColorPicker::resized()
{
    if (showHexInput_)
        hexInput_->setBounds(getHexInputBounds());
}

MultiScoperColorPicker::DragTarget MultiScoperColorPicker::getDragTarget(juce::Point<int> pos) const
{
    if (getGradientBounds().contains(pos))
        return DragTarget::Gradient;

    if (getHueSliderBounds().expanded(4).contains(pos))
        return DragTarget::Hue;

    if (showAlpha_ && getAlphaSliderBounds().expanded(4).contains(pos))
        return DragTarget::Alpha;

    return DragTarget::None;
}

void MultiScoperColorPicker::mouseDown(const juce::MouseEvent& e)
{
    currentDragTarget_ = getDragTarget(e.getPosition());

    switch (currentDragTarget_)
    {
        case DragTarget::Gradient:
            handleGradientDrag(e.getPosition());
            break;
        case DragTarget::Hue:
            handleHueDrag(e.getPosition());
            break;
        case DragTarget::Alpha:
            handleAlphaDrag(e.getPosition());
            break;
        case DragTarget::None:
            break;
    }
}

void MultiScoperColorPicker::mouseDrag(const juce::MouseEvent& e)
{
    switch (currentDragTarget_)
    {
        case DragTarget::Gradient:
            handleGradientDrag(e.getPosition());
            break;
        case DragTarget::Hue:
            handleHueDrag(e.getPosition());
            break;
        case DragTarget::Alpha:
            handleAlphaDrag(e.getPosition());
            break;
        case DragTarget::None:
            break;
    }
}

void MultiScoperColorPicker::mouseUp(const juce::MouseEvent& /*event*/)
{
    if (currentDragTarget_ != DragTarget::None && onColorChanged)
        onColorChanged(currentColor_);

    currentDragTarget_ = DragTarget::None;
}

void MultiScoperColorPicker::handleGradientDrag(juce::Point<int> pos)
{
    auto const bounds = getGradientBounds();

    if (bounds.getWidth() <= 0 || bounds.getHeight() <= 0)
        return;

    if (mode_ == Mode::Wheel)
    {
        // In wheel mode the gradient is a polar HSV wheel: angle → hue,
        // distance-from-centre → saturation. Until a dedicated value control
        // exists, we also map the vertical position onto brightness so the
        // drag can't leave the picker in a frozen-value state (regression fix).
        const auto cx = static_cast<float>(bounds.getCentreX());
        const auto cy = static_cast<float>(bounds.getCentreY());
        const float radius = static_cast<float>(std::min(bounds.getWidth(), bounds.getHeight())) / 2.0f;
        if (radius <= 0.0f)
            return;

        const float dx = static_cast<float>(pos.x) - cx;
        const float dy = static_cast<float>(pos.y) - cy;
        const float angle = std::atan2(dy, dx);
        const float dist = std::sqrt((dx * dx) + (dy * dy));

        hue_ =
            std::clamp((angle + juce::MathConstants<float>::pi) / (2.0f * juce::MathConstants<float>::pi), 0.0f, 1.0f);
        saturation_ = std::clamp(dist / radius, 0.0f, 1.0f);
        brightness_ = std::clamp(
            1.0f - (static_cast<float>(pos.y - bounds.getY()) / static_cast<float>(bounds.getHeight())), 0.0f, 1.0f);
    }
    else
    {
        saturation_ =
            std::clamp(static_cast<float>(pos.x - bounds.getX()) / static_cast<float>(bounds.getWidth()), 0.0f, 1.0f);
        brightness_ = std::clamp(
            1.0f - (static_cast<float>(pos.y - bounds.getY()) / static_cast<float>(bounds.getHeight())), 0.0f, 1.0f);
    }

    updateFromHSV();
}

void MultiScoperColorPicker::handleHueDrag(juce::Point<int> pos)
{
    auto const bounds = getHueSliderBounds();

    // Guard against division by zero if bounds are invalid
    if (bounds.getWidth() <= 0)
        return;

    hue_ = std::clamp(static_cast<float>(pos.x - bounds.getX()) / static_cast<float>(bounds.getWidth()), 0.0f, 1.0f);
    updateFromHSV();
}

void MultiScoperColorPicker::handleAlphaDrag(juce::Point<int> pos)
{
    auto const bounds = getAlphaSliderBounds();

    // Guard against division by zero if bounds are invalid
    if (bounds.getWidth() <= 0)
        return;

    alpha_ = std::clamp(static_cast<float>(pos.x - bounds.getX()) / static_cast<float>(bounds.getWidth()), 0.0f, 1.0f);
    updateFromHSV();
}

void MultiScoperColorPicker::updateFromHSV()
{
    currentColor_ = juce::Colour::fromHSV(hue_, saturation_, brightness_, alpha_);
    updateHexField();
    repaint();

    if (onColorChanging)
        onColorChanging(currentColor_);
}

void MultiScoperColorPicker::updateHexField()
{
    // While the user is typing a colour, keep their text as typed (case, '#') instead of rewriting it
    if (hexInput_->hasKeyboardFocus(true) && parseHex(hexInput_->getText(), showAlpha_) == currentColor_)
        return;
    hexInput_->setText("#" + currentColor_.toDisplayString(showAlpha_), false);
}

} // namespace multiscoper
