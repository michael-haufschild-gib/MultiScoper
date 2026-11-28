/*
    MultiScoper - Oscillator Color Dialog Implementation
*/

#include "ui/dialogs/OscillatorColorDialog.h"

#include "core/WaveformColorPalette.h"

namespace multiscoper
{

OscillatorColorDialog::OscillatorColorDialog(IThemeService& themeService) : ThemedComponent(themeService)
{
    setupComponents();
}

OscillatorColorDialog::~OscillatorColorDialog() = default;

void OscillatorColorDialog::setupComponents()
{
    colorSwatches_ = std::make_unique<MultiScoperColorSwatches>(getThemeService(), "colorDialog_swatches");
    // The trace palette from the start, so the size the modal reads at setContent includes the swatch rows
    colorSwatches_->setColors(WaveformColorPalette::getAllColors());
    colorSwatches_->onColorSelected = [this](int /*index*/, juce::Colour color) { picker_->setColor(color, false); };
    addAndMakeVisible(*colorSwatches_);

    // Traces take opacity from their own control, so the picker offers opaque colours only
    picker_ = std::make_unique<MultiScoperColorPicker>(getThemeService(), "colorDialog_picker");
    picker_->setShowAlpha(false);
    picker_->onColorChanging = [this](juce::Colour color) { selectSwatchFor(color); };
    picker_->onColorChanged = [this](juce::Colour color) { selectSwatchFor(color); };
    addAndMakeVisible(*picker_);

    okButton_ = std::make_unique<MultiScoperButton>(getThemeService(), "OK", "colorDialog_okBtn");
    okButton_->setVariant(ButtonVariant::Primary);
    okButton_->onClick = [this] {
        if (onColorSelected_)
            onColorSelected_(picker_->getColor());
    };
    addAndMakeVisible(*okButton_);

    cancelButton_ = std::make_unique<MultiScoperButton>(getThemeService(), "Cancel", "colorDialog_cancelBtn");
    cancelButton_->setVariant(ButtonVariant::Secondary);
    cancelButton_->onClick = [this] {
        if (onCancel_)
            onCancel_();
    };
    addAndMakeVisible(*cancelButton_);

    // Set size so modal can calculate bounds correctly
    setSize(getPreferredWidth(), getPreferredHeight());
}

void OscillatorColorDialog::setColors(const std::vector<juce::Colour>& colors) { colorSwatches_->setColors(colors); }

void OscillatorColorDialog::setSelectedColor(juce::Colour color)
{
    picker_->setOriginalColor(color);
    picker_->setColor(color, false);
    selectSwatchFor(color);
}

void OscillatorColorDialog::selectSwatchFor(juce::Colour color)
{
    // Clear first: a colour that is not a swatch must not leave an earlier swatch highlighted
    colorSwatches_->setSelectedIndex(-1, false);
    colorSwatches_->setSelectedColor(color, false);
}

void OscillatorColorDialog::setOnColorSelected(ColorSelectedCallback callback)
{
    onColorSelected_ = std::move(callback);
}

void OscillatorColorDialog::setOnCancel(std::function<void()> callback) { onCancel_ = std::move(callback); }

void OscillatorColorDialog::paint(juce::Graphics& /*g*/)
{
    // Background handled by Modal
}

void OscillatorColorDialog::resized()
{
    auto bounds = getLocalBounds();

    // Bottom buttons
    auto buttonRow = bounds.removeFromBottom(BUTTON_HEIGHT);

    int const buttonWidth = 80;
    okButton_->setBounds(buttonRow.removeFromRight(buttonWidth));
    buttonRow.removeFromRight(10); // Spacing
    cancelButton_->setBounds(buttonRow.removeFromRight(buttonWidth));

    bounds.removeFromBottom(SECTION_GAP);

    colorSwatches_->setBounds(bounds.removeFromTop(colorSwatches_->getPreferredHeight()));
    bounds.removeFromTop(SECTION_GAP);
    picker_->setBounds(bounds.removeFromTop(picker_->getPreferredHeight()));
}

int OscillatorColorDialog::getPreferredWidth() const { return DIALOG_WIDTH; }

int OscillatorColorDialog::getPreferredHeight() const
{
    return colorSwatches_->getPreferredHeight() + SECTION_GAP + picker_->getPreferredHeight() + SECTION_GAP +
           BUTTON_HEIGHT;
}

} // namespace multiscoper
