/*
    MultiScoper - Oscillator Color Dialog
    Content of the trace colour modal: palette swatches for the quick pick, and a picker
    (saturation/brightness square, hue, hex) for any other colour.
*/

#pragma once

#include "ui/components/MultiScoperButton.h"
#include "ui/components/MultiScoperColorPicker.h"
#include "ui/components/MultiScoperColorSwatches.h"
#include "ui/components/ThemedComponent.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace multiscoper
{

class OscillatorColorDialog : public ThemedComponent
{
public:
    using ColorSelectedCallback = std::function<void(juce::Colour)>;

    explicit OscillatorColorDialog(IThemeService& themeService);
    ~OscillatorColorDialog() override;

    void setColors(const std::vector<juce::Colour>& colors);
    /// Start from the trace's current colour; one that is not a swatch is kept as it is.
    void setSelectedColor(juce::Colour color);
    void setOnColorSelected(ColorSelectedCallback callback);
    void setOnCancel(std::function<void()> callback);

    void paint(juce::Graphics& g) override;
    void resized() override;

    int getPreferredWidth() const;
    int getPreferredHeight() const;

private:
    void setupComponents();
    /// Highlight the swatch for @p color, or none when it is not one.
    void selectSwatchFor(juce::Colour color);

    std::unique_ptr<MultiScoperColorSwatches> colorSwatches_;
    std::unique_ptr<MultiScoperColorPicker> picker_;
    std::unique_ptr<MultiScoperButton> okButton_;
    std::unique_ptr<MultiScoperButton> cancelButton_;

    ColorSelectedCallback onColorSelected_;
    std::function<void()> onCancel_;

    static constexpr int BUTTON_HEIGHT = 32;
    static constexpr int SECTION_GAP = 12;
    static constexpr int DIALOG_WIDTH = 272; // The Small modal's content column (320 - 2 x 24 padding)
};

} // namespace multiscoper
