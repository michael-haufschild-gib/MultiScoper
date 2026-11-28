/*
    MultiScoper - Button Component
    Versatile button with 5 variants, spring animations, and full accessibility support
*/

#pragma once

#include "ui/components/AnimationSettings.h"
#include "ui/components/ComponentConstants.h"
#include "ui/components/ComponentTypes.h"
#include "ui/components/SpringAnimation.h"
#include "ui/components/SurfacePainter.h"
#include "ui/components/TestId.h"
#include "ui/components/ThemedComponent.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace multiscoper
{

/**
 * A themed button component with multiple variants and smooth animations
 *
 * Features:
 * - 5 variants: Primary, Secondary, Danger, Ghost, Icon
 * - Spring-based hover/press animations
 * - Full keyboard accessibility
 * - Shortcut key support
 * - Icon support (left, right, or center)
 */
class MultiScoperButton
    : public ThemedComponent
    , public TestIdSupport
    , public juce::SettableTooltipClient
    , private juce::Timer
{
public:
    /**
     * Create a button with a text label (DI)
     */
    explicit MultiScoperButton(IThemeService& themeService, juce::String text = {});

    /**
     * Create a button with a text label and testId (DI)
     */
    MultiScoperButton(IThemeService& themeService, juce::String text, const juce::String& testId);

    /**
     * Create an icon-only button (DI)
     */
    explicit MultiScoperButton(IThemeService& themeService, const juce::Image& icon);

    ~MultiScoperButton() override;

    // Configuration
    void setText(const juce::String& text);
    juce::String getText() const { return label_; }

    void setVariant(ButtonVariant variant);
    ButtonVariant getVariant() const { return variant_; }

    // NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method)
    void setEnabled(bool enabled);
    // NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method)
    bool isEnabled() const { return enabled_; }

    /// Set a raster icon image, optionally positioned to the left of the label.
    void setIcon(const juce::Image& icon, bool iconOnLeft = true);
    void clearIcon();

    // Path-based icon support (renders with theme colors)
    void setIconPath(const juce::Path& path);
    /// Remove the vector icon path, reverting to text-only display.
    void clearIconPath();
    bool hasIconPath() const { return !iconPath_.isEmpty(); }

    /// Override the per-side padding (in px) reserved around the vector icon
    /// inside the button bounds. Smaller padding = larger rendered icon.
    /// Default matches ComponentLayout::SPACING_SM.
    void setIconPadding(float padding);

    void setShortcut(const juce::KeyPress& key);
    juce::KeyPress getShortcut() const { return shortcutKey_; }

    /// The text shown on hover, also read out as accessibility help.
    void setTooltip(const juce::String& tooltip) override;

    /// True when the label cannot be drawn whole at the current width (it is drawn with
    /// an ellipsis). Padding gives way first, so this only happens when the text itself
    /// is wider than the button.
    [[nodiscard]] bool isLabelTruncated() const;

    // Toggleable button support (for segmented controls)
    void setToggleable(bool toggleable);
    bool isToggleable() const { return toggleable_; }

    /// Set the toggle state, optionally firing the onToggle callback.
    void setToggled(bool toggled, bool notify = true);
    bool isToggled() const { return isToggled_; }

    void setBorder(juce::Colour color, float thickness); // New: Custom border

    // Segment position for segmented button bars
    void setSegmentPosition(SegmentPosition position);
    SegmentPosition getSegmentPosition() const { return segmentPosition_; }

    // Button ID for identification in groups
    void setButtonId(int id) { buttonId_ = id; }
    int getButtonId() const { return buttonId_; }

    // Callbacks
    std::function<void()> onClick;
    std::function<void()> onRightClick;
    std::function<void(bool)> onToggle;
    std::function<void(bool)> onToggleStateChanged; // New: Callback for toggle state changes

    // Size hints
    int getPreferredWidth() const;
    int getPreferredHeight() const;

    // Component overrides
    void paint(juce::Graphics& g) override;
    void resized() override;

    void mouseEnter(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    bool keyPressed(const juce::KeyPress& key) override;
    void focusGained(FocusChangeType cause) override;
    void focusLost(FocusChangeType cause) override;

    // Accessibility
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    /// Simulate a click programmatically (for test harness and accessibility).
    void triggerClick();

    /// Resolved fill / text / border colour for the current variant + state.
    /// Exposed so regression tests can assert on the exact colour pair the
    /// paint path will emit, rather than reimplementing the composition rules.
    [[nodiscard]] juce::Colour getBackgroundColour() const;
    [[nodiscard]] juce::Colour getTextColour() const;
    [[nodiscard]] juce::Colour getBorderColour() const;

private:
    void timerCallback() override;
    void updateAnimations();

    // Path caching
    juce::Path cachedButtonPath_;
    void updatePathCache(const juce::Rectangle<float>& bounds);

    // Rendering helpers
    void paintButton(juce::Graphics& g, const juce::Rectangle<float>& bounds);
    void paintButtonBackground(juce::Graphics& g, const juce::Rectangle<float>& bounds, juce::Colour bgColour);
    void paintButtonContent(juce::Graphics& g, const juce::Rectangle<float>& bounds,
                            const juce::Rectangle<float>& contentBounds, juce::Colour textColour);
    void paintIconWithText(juce::Graphics& g, const juce::Rectangle<float>& bounds, const juce::Font& font);
    void paintFocusRing(juce::Graphics& g, const juce::Rectangle<float>& bounds);

    // State
    ButtonVariant variant_ = ButtonVariant::Primary;
    juce::String label_;
    juce::Image icon_;
    juce::Path iconPath_; // Path-based icon (takes precedence over icon_ and label_)
    float iconPadding_ = static_cast<float>(ComponentLayout::SPACING_SM);
    bool iconOnLeft_ = true;
    bool enabled_ = true;
    bool isHovered_ = false;
    bool isPressed_ = false;
    bool hasFocus_ = false;
    juce::KeyPress shortcutKey_;

    // Custom border
    juce::Colour borderColor_ = juce::Colours::transparentBlack;
    float borderWidth_ = 0.0f;

    // Toggleable state
    bool toggleable_ = false;
    bool isToggled_ = false;

    // Segment position for segmented controls
    SegmentPosition segmentPosition_ = SegmentPosition::None;
    int buttonId_ = -1;

    // Animation
    SpringAnimation scaleSpring_;
    SpringAnimation brightnessSpring_;
    float currentScale_ = 1.0f;
    float currentBrightness_ = 0.0f;

    // Ripple feedback
    RippleManager rippleManager_;

    // Constants
    static constexpr int ICON_PADDING = 8;
    static constexpr int TEXT_PADDING = 16;
    static constexpr int MIN_TEXT_PADDING = 4;
    static constexpr float ICON_SIZE = 16.0f;

    /// Horizontal padding around a text label at this width: TEXT_PADDING while the label
    /// has room, shrinking towards MIN_TEXT_PADDING before the label is truncated.
    [[nodiscard]] int textPaddingFor(float width) const;

    // TestIdSupport
    void registerTestId() override;
    MULTISCOPER_TESTABLE();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MultiScoperButton)
};

} // namespace multiscoper
