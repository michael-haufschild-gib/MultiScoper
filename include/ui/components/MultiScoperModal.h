/*
    MultiScoper - Modal Component
    Animated modal dialogs with focus trap
*/

#pragma once

#include "ui/components/AnimationSettings.h"
#include "ui/components/ComponentConstants.h"
#include "ui/components/ComponentTypes.h"
#include "ui/components/SpringAnimation.h"
#include "ui/components/TestId.h"
#include "ui/components/ThemedComponent.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdint>
#include <vector>

namespace multiscoper
{

// Note: ModalSize is defined in ComponentTypes.h

/**
 * A modal dialog component with animated show/hide
 *
 * Features:
 * - Animated backdrop and content
 * - Multiple size presets
 * - Optional title bar with close button
 * - Focus trap (Tab cycles within modal)
 * - Escape key dismissal
 * - Click outside to dismiss (optional)
 * - Accessibility support
 */
class MultiScoperModal
    : public ThemedComponent
    , public TestIdSupport
    , private juce::Timer
    , private juce::FocusChangeListener
{
public:
    explicit MultiScoperModal(IThemeService& themeService);
    MultiScoperModal(IThemeService& themeService, const juce::String& title);
    MultiScoperModal(IThemeService& themeService, const juce::String& title, const juce::String& testId);
    ~MultiScoperModal() override;

    // Configuration
    void setTitle(const juce::String& title);
    juce::String getTitle() const { return title_; }

    void setContent(juce::Component* content);
    juce::Component* getContent() const { return content_; }

    void setSize(ModalSize size);
    ModalSize getModalSize() const { return modalSize_; }

    /// Override the preset size with explicit pixel dimensions.
    void setCustomSize(int width, int height);

    void setShowCloseButton(bool show);
    bool getShowCloseButton() const { return showCloseButton_; }

    void setCloseOnEscape(bool close);
    bool getCloseOnEscape() const { return closeOnEscape_; }

    void setCloseOnBackdropClick(bool close);
    bool getCloseOnBackdropClick() const { return closeOnBackdropClick_; }

    /// Display the modal overlay, optionally parented to a specific component.
    void show(juce::Component* parent = nullptr);
    /// Dismiss the modal overlay, animating out when spring animations are enabled.
    /// The onClose callback fires once the exit animation settles (or synchronously
    /// when animations are disabled).
    void hide();
    /// Dismiss the modal overlay without animation. Used on parent destruction and
    /// when reduced-motion is active; safe to call when the modal is already hidden.
    void hideImmediate();
    /// True while the modal is open for the user: visible and at least partly faded in.
    /// (Named apart from juce::Component::isShowing(), which means "on screen".)
    [[nodiscard]] bool isOpen() const { return isVisible() && showSpring_.position > 0.01f; }

    // Callbacks
    std::function<void()> onClose;
    std::function<bool()> onCloseRequested; // Return false to prevent close

    // Component overrides
    void paint(juce::Graphics& g) override;
    void resized() override;

    void mouseDown(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;

    bool keyPressed(const juce::KeyPress& key) override;
    void focusGained(FocusChangeType cause) override;

    /// Dismiss the modal when focus moves outside it (FocusChangeListener).
    void globalFocusChanged(juce::Component* focusedComponent) override;

    // Accessibility
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    void timerCallback() override;
    void updateAnimations();

    void paintBackdrop(juce::Graphics& g);
    void paintModal(juce::Graphics& g, juce::Rectangle<int> bounds);
    void paintTitleBar(juce::Graphics& g, juce::Rectangle<int> bounds);

    juce::Rectangle<int> getModalBounds() const;
    juce::Rectangle<int> getTitleBarBounds() const;
    juce::Rectangle<int> getContentBounds() const;
    juce::Rectangle<int> getCloseButtonBounds() const;

    bool requestClose();
    void updateFocusTrap();
    /// The content's Tab stops in JUCE's order (explicit focus order, then top-to-bottom,
    /// left-to-right), visible and enabled ones only.
    [[nodiscard]] std::vector<juce::Component*> getTabStops() const;
    /// Move focus to the next Tab stop (or the previous one), wrapping round; false without stops.
    bool moveFocusToAdjacentStop(bool backwards);

    juce::String title_;
    juce::Component* content_ = nullptr;
    ModalSize modalSize_ = ModalSize::Medium;
    int customWidth_ = 0;
    int customHeight_ = 0;
    int contentPreferredWidth_ = 0;
    int contentPreferredHeight_ = 0;

    bool showCloseButton_ = true;
    bool closeOnEscape_ = true;
    bool closeOnBackdropClick_ = true;

    bool isHoveringClose_ = false;
    bool hideNotified_ = false;
    juce::Component::SafePointer<juce::Component> previousFocus_;

    SpringAnimation showSpring_;
    SpringAnimation scaleSpring_ = SpringPresets::springPopup(); // Scale 0.95→1.0 entrance
    SpringAnimation closeHoverSpring_ = SpringPresets::fast();

    static constexpr int TITLE_BAR_HEIGHT = 48;
    static constexpr int CLOSE_BUTTON_SIZE = 28;
    static constexpr int MODAL_PADDING = 24;
    static constexpr int MODAL_MARGIN = 40; // For fullscreen

    static constexpr int SIZE_SMALL = 320;
    static constexpr int SIZE_MEDIUM = 480;
    static constexpr int SIZE_LARGE = 640;

    // TestIdSupport
    void registerTestId() override;
    MULTISCOPER_TESTABLE();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MultiScoperModal)
};

/**
 * Helper class to show simple alert/confirm dialogs
 */
class MultiScoperAlertModal
{
public:
    enum class Type : std::uint8_t
    {
        Info,
        Warning,
        Error,
    };

    MultiScoperAlertModal() = delete;

    static void show(IThemeService& themeService, const juce::String& title, const juce::String& message,
                     Type type = Type::Info, std::function<void()> onOk = nullptr);
};

} // namespace multiscoper
