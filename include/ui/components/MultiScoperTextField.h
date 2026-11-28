/*
    MultiScoper - Text Field Component
    Text input with variants for text, search, and number entry
*/

#pragma once

#include "ui/components/AnimationSettings.h"
#include "ui/components/ComponentConstants.h"
#include "ui/components/ComponentTypes.h"
#include "ui/components/SpringAnimation.h"
#include "ui/components/SurfacePainter.h"
#include "ui/components/TestId.h"
#include "ui/components/ThemedComponent.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace multiscoper
{

class MultiScoperButton;

/**
 * A themed text field component with multiple variants
 *
 * Features:
 * - Text, Search, and Number variants
 * - Input validation with error states
 * - Number variant with stepper buttons and scroll support
 * - Double-click to reset to default (Number)
 * - Full keyboard accessibility
 * - APVTS support for Number variant
 */
class MultiScoperTextField
    : public ThemedComponent
    , public TestIdSupport
    , private juce::Timer
{
public:
    explicit MultiScoperTextField(IThemeService& themeService);
    MultiScoperTextField(IThemeService& themeService, TextFieldVariant variant);
    MultiScoperTextField(IThemeService& themeService, const juce::String& testId);
    MultiScoperTextField(IThemeService& themeService, TextFieldVariant variant, const juce::String& testId);
    ~MultiScoperTextField() override;

    // Variant configuration
    void setVariant(TextFieldVariant variant);
    TextFieldVariant getVariant() const { return variant_; }

    /// Set the field text, optionally firing the onChange callback.
    void setText(const juce::String& text, bool notify = true);
    juce::String getText() const;

    void setPlaceholder(const juce::String& placeholder);
    /// The name a screen reader announces for the field: its visible label's text, or what
    /// the field is for when nothing labels it.
    void setAccessibleName(const juce::String& name);
    juce::String getPlaceholder() const { return placeholder_; }

    // Number variant configuration
    void setRange(double min, double max);
    void setDefaultValue(double defaultValue);
    void setStep(double step);
    void setDecimalPlaces(int places);
    void setSuffix(const juce::String& suffix);

    double getNumericValue() const { return numValue_; }
    void setNumericValue(double value, bool notify = true);

    // Validation
    void setValidator(Callbacks::ValidationCallback validator);
    void setError(const juce::String& errorMessage);
    void clearError();
    bool hasError() const { return !errorMessage_.isEmpty(); }

    // State
    // NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method)
    void setEnabled(bool enabled);
    // NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method)
    bool isEnabled() const { return enabled_; }

    /// Bind this text field to an APVTS parameter (number variant only).
    void attachToParameter(juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId);
    void detachFromParameter();

    /// Request keyboard focus on the internal editor. The MultiScoperTextField wrapper
    /// itself is not focus-eligible (its visuals mirror the inner editor), so
    /// callers that want to programmatically focus the field should use this
    /// helper instead of Component::grabKeyboardFocus on the wrapper.
    void grabInnerFocus();

    // Callbacks
    std::function<void(const juce::String&)> onTextChanged;
    std::function<void(double)> onValueChanged;
    std::function<void()> onReturnPressed;
    // Escape is not the field's: it reaches the enclosing dialog (cancel) or the host

    // Size hints
    int getPreferredHeight() const;

    // Component overrides
    void paint(juce::Graphics& g) override;
    void resized() override;

    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseEnter(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    /// The focus ring follows the inner editor's keyboard focus.
    void focusOfChildComponentChanged(FocusChangeType cause) override;

    /**
     * ThemedComponent hook — re-read theme colors and mark repaint.
     * Called by ThemeManager whenever the active ColorTheme changes so
     * every text field updates in lockstep without a global repaint.
     */
    void onThemeChanged(const ColorTheme& newTheme) override;

    // Accessibility
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    void timerCallback() override;
    void setupComponents();
    void updateEditorStyle();
    void validateAndUpdate();
    void incrementValue();
    void decrementValue();
    void applyNumericConstraints(double& value) const;
    void updateFromNumericValue();
    void notifyTextChanged();
    void notifyValueChanged() const;

    // Rendering
    void paintBackground(juce::Graphics& g, const juce::Rectangle<float>& bounds);
    void paintSearchIcon(juce::Graphics& g, const juce::Rectangle<float>& bounds);
    void paintFocusRing(juce::Graphics& g, const juce::Rectangle<float>& bounds);

    // Configuration
    TextFieldVariant variant_ = TextFieldVariant::Text;
    juce::String placeholder_ = "Enter value...";
    bool enabled_ = true;
    juce::String errorMessage_;

    // Number variant
    double numValue_ = 0.0;
    double defaultValue_ = 0.0;
    double minValue_ = 0.0;
    double maxValue_ = 100.0;
    double step_ = 1.0;
    int decimalPlaces_ = 0;
    juce::String suffix_;

    // Child components
    std::unique_ptr<juce::TextEditor> editor_;
    std::unique_ptr<MultiScoperButton> decrementButton_;
    std::unique_ptr<MultiScoperButton> incrementButton_;

    // APVTS
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment_;
    juce::Slider internalSlider_;

    // Validation
    Callbacks::ValidationCallback validator_;

    // State tracking
    bool isHovered_ = false;
    bool hasFocus_ = false;

    // Animation
    SpringAnimation focusSpring_;
    SpringAnimation shakeSpring_;
    float focusAmount_ = 0.0f;

    juce::Font cachedErrorFont_;

    // Layout constants
    static constexpr int ICON_WIDTH = 32;
    static constexpr int STEPPER_WIDTH = 32; // Larger for clear +/- visibility

    // TestIdSupport
    void registerTestId() override;
    MULTISCOPER_TESTABLE();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MultiScoperTextField)
};

} // namespace multiscoper
