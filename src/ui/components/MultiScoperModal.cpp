/*
    MultiScoper - Modal Component Implementation
    (Painting and layout bounds are in MultiScoperModalPainting.cpp)
*/

#include "ui/components/MultiScoperModal.h"

#include "ui/components/MultiScoperButton.h"

#include <optional>

namespace multiscoper
{

MultiScoperModal::MultiScoperModal(IThemeService& themeService)
    : ThemedComponent(themeService)
    , showSpring_(SpringPresets::medium())
{
    setWantsKeyboardFocus(true);
    setAlwaysOnTop(true);
    setVisible(false);
    showSpring_.position = 0.0f;
}

MultiScoperModal::MultiScoperModal(IThemeService& themeService, const juce::String& title)
    : MultiScoperModal(themeService)
{
    title_ = title;
}

MultiScoperModal::MultiScoperModal(IThemeService& themeService, const juce::String& title, const juce::String& testId)
    : MultiScoperModal(themeService, title)
{
    setTestId(testId);
}

void MultiScoperModal::registerTestId() { MULTISCOPER_REGISTER_TEST_ID(testId_); }

MultiScoperModal::~MultiScoperModal()
{
    juce::Desktop::getInstance().removeFocusChangeListener(this);
    stopTimer();
}

void MultiScoperModal::setTitle(const juce::String& title)
{
    if (title_ != title)
    {
        title_ = title;
        repaint();
    }
}

void MultiScoperModal::setContent(juce::Component* content)
{
    if (content_ != content)
    {
        if (content_)
            removeChildComponent(content_);

        content_ = content;

        if (content_)
        {
            contentPreferredWidth_ = content_->getWidth();
            contentPreferredHeight_ = content_->getHeight();
            addAndMakeVisible(content_);
        }

        resized();
    }
}

void MultiScoperModal::setSize(ModalSize size)
{
    modalSize_ = size;
    customWidth_ = 0;
    customHeight_ = 0;
    resized();
}

void MultiScoperModal::setCustomSize(int width, int height)
{
    customWidth_ = width;
    customHeight_ = height;
    resized();
}

void MultiScoperModal::setShowCloseButton(bool show)
{
    showCloseButton_ = show;
    repaint();
}

void MultiScoperModal::setCloseOnEscape(bool close) { closeOnEscape_ = close; }

void MultiScoperModal::setCloseOnBackdropClick(bool close) { closeOnBackdropClick_ = close; }

void MultiScoperModal::show(juce::Component* parent)
{
    hideNotified_ = false;
    previousFocus_ = juce::Component::getCurrentlyFocusedComponent();

    juce::Desktop::getInstance().removeFocusChangeListener(this);
    juce::Desktop::getInstance().addFocusChangeListener(this);

    if (parent)
    {
        parent->addAndMakeVisible(this);
        setBounds(parent->getLocalBounds());
    }
    else
    {
        addToDesktop(juce::ComponentPeer::windowIsTemporary);
        if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            setBounds(display->userBounds.getSmallestIntegerContainer());
    }

    setVisible(true);

    // Focus can only move to a component that is on screen; a modal opened on a
    // hidden editor must not steal focus from whatever the user is working in.
    if (isShowing())
        grabKeyboardFocus();

    if (AnimationSettings::shouldUseSpringAnimations())
    {
        if (content_)
            content_->setAlpha(showSpring_.position);

        showSpring_.setTarget(1.0f);
        scaleSpring_.setTarget(1.0f, 0.95f); // scale from 0.95 → 1.0
        startTimerHz(ComponentLayout::ANIMATION_FPS);
    }
    else
    {
        showSpring_.position = 1.0f;
        scaleSpring_.position = 1.0f;
        scaleSpring_.target = 1.0f;

        if (content_)
            content_->setAlpha(1.0f);

        repaint();
    }
}

void MultiScoperModal::hide()
{
    // Animate out when motion is allowed and the modal is actually on screen.
    // Otherwise fall back to the synchronous path so reduced-motion users and
    // not-yet-shown modals still collapse cleanly.
    if (!isVisible() || !AnimationSettings::shouldUseSpringAnimations())
    {
        hideImmediate();
        return;
    }

    // Stop listening for external focus changes up front — during the fade-out
    // we don't want the focus trap to steal focus back.
    juce::Desktop::getInstance().removeFocusChangeListener(this);

    // Kick off the exit animation. timerCallback() is responsible for calling
    // setVisible(false), restoring previous focus, and firing onClose once the
    // springs settle below the visibility threshold.
    showSpring_.setTarget(0.0f);
    scaleSpring_.setTarget(0.95f);
    startTimerHz(ComponentLayout::ANIMATION_FPS);
}

void MultiScoperModal::hideImmediate()
{
    juce::Desktop::getInstance().removeFocusChangeListener(this);

    stopTimer();
    showSpring_.position = 0.0f;
    showSpring_.target = 0.0f;
    scaleSpring_.position = 0.95f;
    scaleSpring_.target = 0.95f;
    setVisible(false);

    if (content_)
        content_->setAlpha(1.0f);

    if (previousFocus_ && previousFocus_->isShowing())
        previousFocus_->grabKeyboardFocus();

    if (onClose && !hideNotified_)
    {
        hideNotified_ = true;
        // Copy the callback before invoking: onClose's captures may own the
        // modal (e.g. AlertResources shared_ptr cycle) and `res.reset()` inside
        // onClose would destroy this lambda mid-execution.
        auto const onCloseCopy = onClose;
        onCloseCopy();
    }
}

bool MultiScoperModal::requestClose()
{
    if (onCloseRequested)
    {
        if (!onCloseRequested())
            return false;
    }

    hide();
    return true;
}

void MultiScoperModal::resized()
{
    if (content_)
        content_->setBounds(getContentBounds());
}

void MultiScoperModal::mouseDown(const juce::MouseEvent& e)
{
    auto const modalBounds = getModalBounds();

    if (showCloseButton_ && getCloseButtonBounds().contains(e.getPosition()))
    {
        requestClose();
        return;
    }

    if (closeOnBackdropClick_ && !modalBounds.contains(e.getPosition()))
    {
        requestClose();
    }
}

void MultiScoperModal::mouseMove(const juce::MouseEvent& e)
{
    if (!showCloseButton_)
        return;

    bool const wasHovering = isHoveringClose_;
    isHoveringClose_ = getCloseButtonBounds().contains(e.getPosition());

    if (isHoveringClose_ != wasHovering)
    {
        closeHoverSpring_.setTarget(isHoveringClose_ ? 1.0f : 0.0f);
        startTimerHz(ComponentLayout::ANIMATION_FPS);
    }
}

void MultiScoperModal::mouseExit(const juce::MouseEvent& /*event*/)
{
    if (isHoveringClose_)
    {
        isHoveringClose_ = false;
        closeHoverSpring_.setTarget(0.0f);
        startTimerHz(ComponentLayout::ANIMATION_FPS);
    }
}

std::vector<juce::Component*> MultiScoperModal::getTabStops() const
{
    if (content_ == nullptr)
        return {};
    return juce::KeyboardFocusTraverser().getAllComponents(content_);
}

namespace
{

/// The stop that has focus, or else the innermost stop holding the focused component.
std::optional<size_t> indexOfFocusedStop(const std::vector<juce::Component*>& stops)
{
    auto const* focused = juce::Component::getCurrentlyFocusedComponent();
    std::optional<size_t> found;
    for (size_t i = 0; i < stops.size(); ++i)
    {
        if (stops[i] == focused)
            return i;
        if (stops[i]->isParentOf(focused))
            found = i;
    }
    return found;
}

} // namespace

bool MultiScoperModal::moveFocusToAdjacentStop(bool backwards)
{
    auto const stops = getTabStops();
    if (stops.empty())
        return false;

    size_t const last = stops.size() - 1;
    auto const current = indexOfFocusedStop(stops);
    size_t next = 0;
    if (backwards)
        next = (!current || *current == 0) ? last : *current - 1;
    else
        next = (!current || *current == last) ? 0 : *current + 1;

    stops[next]->grabKeyboardFocus();
    return true;
}

bool MultiScoperModal::keyPressed(const juce::KeyPress& key)
{
    if (closeOnEscape_ && key == juce::KeyPress::escapeKey)
    {
        requestClose();
        return true;
    }

    if (key == juce::KeyPress::tabKey && content_)
        return moveFocusToAdjacentStop(key.getModifiers().isShiftDown());

    return false;
}

void MultiScoperModal::globalFocusChanged(juce::Component* focusedComponent)
{
    if ((isVisible() && focusedComponent != nullptr) && (!isParentOf(focusedComponent) && focusedComponent != this))

    {
        auto* comp = focusedComponent;
        while (comp != nullptr)
        {
            if (comp->getProperties().contains("isMultiScoperPopup"))
                return;
            comp = comp->getParentComponent();
        }

        if (auto const stops = getTabStops(); !stops.empty())
        {
            stops.front()->grabKeyboardFocus();
            return;
        }
        grabKeyboardFocus();
    }
}

void MultiScoperModal::focusGained(FocusChangeType /*cause*/)
{
    // Focus moves on to the first Tab stop, so the keyboard works in the dialog at once
    if (auto const stops = getTabStops(); !stops.empty())
        stops.front()->grabKeyboardFocus();
}

void MultiScoperModal::timerCallback()
{
    updateAnimations();

    bool const isSettled = showSpring_.isSettled() && scaleSpring_.isSettled();

    if (isSettled)
    {
        stopTimer();

        if (showSpring_.position < 0.1f)
        {
            setVisible(false);

            if (content_)
                content_->setAlpha(1.0f);

            if (previousFocus_ && previousFocus_->isShowing())
                previousFocus_->grabKeyboardFocus();

            if (onClose && !hideNotified_)
            {
                hideNotified_ = true;
                // See hideImmediate(): copy before invoke to survive callbacks
                // that destroy the modal's storage (UAF otherwise).
                auto const onCloseCopy = onClose;
                onCloseCopy();
            }
        }
    }

    repaint();
    resized();
}

void MultiScoperModal::updateAnimations()
{
    showSpring_.advance();
    scaleSpring_.advance();
    closeHoverSpring_.advance();

    if (content_)
        content_->setAlpha(showSpring_.position);
}

void MultiScoperModal::updateFocusTrap()
{
    auto const* focusedComp = juce::Component::getCurrentlyFocusedComponent();

    if (focusedComp && !isParentOf(focusedComp) && focusedComp != this && isShowing())
    {
        grabKeyboardFocus();
    }
}

// Accessibility handler
class MultiScoperModalAccessibilityHandler : public juce::AccessibilityHandler
{
public:
    explicit MultiScoperModalAccessibilityHandler(MultiScoperModal& modal)
        : juce::AccessibilityHandler(modal, juce::AccessibilityRole::window,
                                     juce::AccessibilityActions().addAction(juce::AccessibilityActionType::press,
                                                                            [&modal] {
                                                                                if (modal.getCloseOnEscape())
                                                                                    modal.hide();
                                                                            }))
        , modal_(modal)
    {
    }

    juce::String getTitle() const override { return modal_.getTitle().isNotEmpty() ? modal_.getTitle() : "Dialog"; }

    juce::String getDescription() const override { return "Modal dialog"; }

    juce::String getHelp() const override
    {
        juce::String help = "Use Tab to navigate within this dialog.";
        if (modal_.getCloseOnEscape())
            help += " Press Escape to close.";
        return help;
    }

private:
    MultiScoperModal& modal_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MultiScoperModalAccessibilityHandler)
};

std::unique_ptr<juce::AccessibilityHandler> MultiScoperModal::createAccessibilityHandler()
{
    return std::make_unique<MultiScoperModalAccessibilityHandler>(*this);
}

// MultiScoperAlertModal static methods are in MultiScoperModalAlert.cpp

} // namespace multiscoper
