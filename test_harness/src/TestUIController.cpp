/*
    MultiScoper Test Harness - UI Controller: Mouse & Keyboard Interactions
*/

#include "TestUIController.h"

#include "ui/components/MultiScoperButton.h"
#include "ui/components/MultiScoperDropdown.h"
#include "ui/components/MultiScoperModal.h"

#include "TestDAW.h"

#include <chrono>
#include <thread>

namespace multiscoper::test
{

// ================== Track Scope ==================

thread_local TestUIController::TrackScope TestUIController::trackScope_{};

void TestUIController::setTrackScope(int trackIndex, TestDAW* daw)
{
    trackScope_ = {.trackIndex = trackIndex, .daw = daw};
}

void TestUIController::clearTrackScope() { trackScope_ = {}; }

// ================== ModifierKeyState ==================

juce::ModifierKeys ModifierKeyState::toJuceModifiers() const
{
    juce::ModifierKeys modifiers;
    if (shift)
        modifiers = modifiers.withFlags(juce::ModifierKeys::shiftModifier);
    if (alt)
        modifiers = modifiers.withFlags(juce::ModifierKeys::altModifier);
    if (ctrl)
        modifiers = modifiers.withFlags(juce::ModifierKeys::ctrlModifier);
    if (cmd)
        modifiers = modifiers.withFlags(juce::ModifierKeys::commandModifier);
    return modifiers;
}

// ================== Helper Methods ==================

namespace
{

/// The open modal in front of the others (last in its parent's z-order), or nullptr.
juce::Component* findTopmostOpenModal()
{
    auto& registry = TestElementRegistry::getInstance();
    juce::Component* topmost = nullptr;
    int topmostIndex = -1;
    for (const auto& id : registry.getAllTestIds())
    {
        auto* modal = dynamic_cast<MultiScoperModal*>(registry.findValidElement(id));
        if (modal == nullptr || !modal->isShowing())
            continue;
        auto const* parent = modal->getParentComponent();
        int const index = parent != nullptr ? parent->getIndexOfChildComponent(modal) : 0;
        if (index > topmostIndex)
        {
            topmost = modal;
            topmostIndex = index;
        }
    }
    return topmost;
}

} // namespace

juce::Component* TestUIController::getTargetComponent(const juce::String& elementId, const TrackScope& scope)
{
    if (elementId.isEmpty())
    {
        if (auto* focused = getCurrentFocusedComponent())
            return focused;
        // Nothing has keyboard focus: the harness window is seldom the key window, so the
        // focus a modal grabs on show does not take. A user's key goes into the open modal.
        return findTopmostOpenModal();
    }

    auto& registry = TestElementRegistry::getInstance();
    if (scope.trackIndex >= 0 && scope.daw != nullptr)
        return registry.findValidElementForTrack(elementId, scope.trackIndex, *scope.daw);
    return registry.findValidElement(elementId);
}

juce::Component* TestUIController::getCurrentFocusedComponent()
{
    return juce::Component::getCurrentlyFocusedComponent();
}

// ================== Mouse Interactions ==================

bool TestUIController::click(const juce::String& elementId)
{
    bool const clicked = runOnMessageThreadSync(elementId, [this](juce::Component* comp) -> bool {
        if (comp == nullptr)
            return false;
        simulateMouseClick(comp);
        return true;
    });
    // A second hop drains the callAsync work the click queued (e.g. the
    // deferred refreshPanels), so callers observe the click's full effect.
    runOnMessageThreadSync([] { return true; });
    return clicked;
}

bool TestUIController::clickWithModifiers(const juce::String& elementId, const ModifierKeyState& modifiers)
{
    auto const mods = modifiers.toJuceModifiers();
    return runOnMessageThreadSync(elementId, [this, mods](juce::Component* comp) -> bool {
        if (!comp)
            return false;
        simulateMouseClick(comp, false, mods);
        return true;
    });
}

bool TestUIController::doubleClick(const juce::String& elementId)
{
    return runOnMessageThreadSync(elementId, [this](juce::Component* comp) -> bool {
        if (!comp)
            return false;
        simulateMouseClick(comp, true);
        return true;
    });
}

bool TestUIController::clickAtOffset(const juce::String& elementId, int offsetX, int offsetY)
{
    return runOnMessageThreadSync(elementId, [this, offsetX, offsetY](juce::Component* comp) -> bool {
        if (!comp)
            return false;
        auto const localBounds = comp->getLocalBounds();
        juce::Point<int> const p(juce::jlimit(0, juce::jmax(0, localBounds.getWidth() - 1), offsetX),
                                 juce::jlimit(0, juce::jmax(0, localBounds.getHeight() - 1), offsetY));
        simulateMouseClickAtPoint(comp, p, false);
        return true;
    });
}

bool TestUIController::doubleClickAtOffset(const juce::String& elementId, int offsetX, int offsetY)
{
    return runOnMessageThreadSync(elementId, [this, offsetX, offsetY](juce::Component* comp) -> bool {
        if (!comp)
            return false;
        auto const localBounds = comp->getLocalBounds();
        juce::Point<int> const p(juce::jlimit(0, juce::jmax(0, localBounds.getWidth() - 1), offsetX),
                                 juce::jlimit(0, juce::jmax(0, localBounds.getHeight() - 1), offsetY));
        simulateMouseClickAtPoint(comp, p, true);
        return true;
    });
}

bool TestUIController::rightClick(const juce::String& elementId)
{
    return runOnMessageThreadSync(elementId, [this](juce::Component* comp) -> bool {
        if (!comp)
            return false;
        simulateMouseRightClick(comp);
        return true;
    });
}

bool TestUIController::hover(const juce::String& elementId, int durationMs, std::optional<juce::Point<int>> offset)
{
    return runOnMessageThreadSync(elementId, [this, durationMs, offset](juce::Component* component) -> bool {
        if (!component)
            return false;
        const auto bounds = component->getLocalBounds();
        const auto point = offset ? juce::Point<int>(juce::jlimit(0, juce::jmax(0, bounds.getWidth() - 1), offset->x),
                                                     juce::jlimit(0, juce::jmax(0, bounds.getHeight() - 1), offset->y))
                                  : bounds.getCentre();
        auto* target = simulateMouseHover(component, point);

        // The pointer leaves after durationMs, from where it hovered
        const auto exitPoint = target->getLocalPoint(component, point).toFloat();
        juce::Component::SafePointer<juce::Component> const hoverSafe(target);
        juce::Timer::callAfterDelay(durationMs, [hoverSafe, exitPoint] {
            auto* comp = hoverSafe.getComponent();
            if (comp == nullptr)
                return;

            auto const mouseSource = juce::Desktop::getInstance().getMainMouseSource();
            juce::MouseEvent const mouseEvent(mouseSource, exitPoint, juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f,
                                              0.0f, comp, comp, juce::Time::getCurrentTime(), exitPoint,
                                              juce::Time::getCurrentTime(), 0, false);
            comp->mouseExit(mouseEvent);
        });
        return true;
    });
}

bool TestUIController::drag(const juce::String& fromElementId, const juce::String& toElementId)
{
    return dragWithModifiers(fromElementId, toElementId, ModifierKeyState{});
}

bool TestUIController::dragWithModifiers(const juce::String& fromElementId, const juce::String& toElementId,
                                         const ModifierKeyState& modifiers)
{
    auto const mods = modifiers.toJuceModifiers();
    return runOnMessageThreadSync([this, fromElementId, toElementId, mods, scope = trackScope_]() -> bool {
        auto* fromComp = getTargetComponent(fromElementId, scope);
        auto* toComp = getTargetComponent(toElementId, scope);
        if (fromComp == nullptr || toComp == nullptr)
            return false;
        simulateMouseDrag(fromComp, toComp, mods);
        return true;
    });
}

bool TestUIController::dragByOffset(const juce::String& elementId, int deltaX, int deltaY)
{
    return runOnMessageThreadSync(elementId, [this, deltaX, deltaY](juce::Component* comp) -> bool {
        if (!comp)
            return false;
        simulateMouseDragOffset(comp, deltaX, deltaY);
        return true;
    });
}

bool TestUIController::dragByOffsetWithModifiers(const juce::String& elementId, int deltaX, int deltaY,
                                                 const ModifierKeyState& modifiers)
{
    auto const mods = modifiers.toJuceModifiers();
    return runOnMessageThreadSync(elementId, [this, deltaX, deltaY, mods](juce::Component* comp) -> bool {
        if (!comp)
            return false;
        simulateMouseDragOffset(comp, deltaX, deltaY, mods);
        return true;
    });
}

ScrollResult TestUIController::scroll(const juce::String& elementId, float deltaY, float deltaX)
{
    return runOnMessageThreadSyncWithResult<ScrollResult>(
        elementId, ScrollResult{}, [this, deltaX, deltaY](juce::Component* comp) -> ScrollResult {
            if (!comp)
                return {};
            simulateMouseWheel(comp, deltaX, deltaY);
            return {.success = true, .previousValue = 0.0, .newValue = 0.0};
        });
}

ScrollResult TestUIController::scrollWithModifiers(const juce::String& elementId, float deltaY, float deltaX,
                                                   const ModifierKeyState& modifiers)
{
    auto const mods = modifiers.toJuceModifiers();
    return runOnMessageThreadSyncWithResult<ScrollResult>(
        elementId, ScrollResult{}, [this, deltaX, deltaY, mods](juce::Component* comp) -> ScrollResult {
            if (!comp)
                return {};
            simulateMouseWheel(comp, deltaX, deltaY, mods);
            return {.success = true, .previousValue = 0.0, .newValue = 0.0};
        });
}

// ================== Keyboard Interactions ==================

bool TestUIController::pressKey(int keyCode, const juce::String& elementId)
{
    juce::KeyPress const key(keyCode);
    return runOnMessageThreadSync(elementId, [this, key](juce::Component* comp) -> bool {
        if (!comp)
            return false;
        simulateKeyPress(comp, key);
        return true;
    });
}

bool TestUIController::pressKeyWithModifiers(int keyCode, const ModifierKeyState& modifiers,
                                             const juce::String& elementId)
{
    juce::KeyPress const key(keyCode, modifiers.toJuceModifiers(), 0);
    return runOnMessageThreadSync(elementId, [this, key](juce::Component* comp) -> bool {
        if (!comp)
            return false;
        simulateKeyPress(comp, key);
        return true;
    });
}

bool TestUIController::pressEscape(const juce::String& elementId)
{
    return pressKey(juce::KeyPress::escapeKey, elementId);
}

bool TestUIController::pressEnter(const juce::String& elementId)
{
    return pressKey(juce::KeyPress::returnKey, elementId);
}

bool TestUIController::pressSpace(const juce::String& elementId)
{
    return pressKey(juce::KeyPress::spaceKey, elementId);
}

bool TestUIController::pressTab(bool reverse, const juce::String& elementId)
{
    if (reverse)
    {
        ModifierKeyState mods;
        mods.shift = true;
        return pressKeyWithModifiers(juce::KeyPress::tabKey, mods, elementId);
    }
    return pressKey(juce::KeyPress::tabKey, elementId);
}

bool TestUIController::pressArrow(int direction, const juce::String& elementId)
{
    int keyCode = 0;
    switch (direction)
    {
        case 0:
            keyCode = juce::KeyPress::upKey;
            break;
        case 1:
            keyCode = juce::KeyPress::downKey;
            break;
        case 2:
            keyCode = juce::KeyPress::leftKey;
            break;
        case 3:
            keyCode = juce::KeyPress::rightKey;
            break;
        default:
            return false;
    }
    return pressKey(keyCode, elementId);
}

bool TestUIController::pressHome(const juce::String& elementId) { return pressKey(juce::KeyPress::homeKey, elementId); }

bool TestUIController::pressEnd(const juce::String& elementId) { return pressKey(juce::KeyPress::endKey, elementId); }

bool TestUIController::pressDelete(const juce::String& elementId)
{
    return pressKey(juce::KeyPress::deleteKey, elementId);
}

bool TestUIController::typeCharacters(const juce::String& text, const juce::String& elementId)
{
    return runOnMessageThreadSync(elementId, [this, text](juce::Component* comp) -> bool {
        if (!comp)
            return false;
        for (int i = 0; i < text.length(); ++i)
        {
            juce::juce_wchar const ch = text[i];
            juce::KeyPress const key(ch);
            simulateKeyPress(comp, key);
        }
        return true;
    });
}

} // namespace multiscoper::test
