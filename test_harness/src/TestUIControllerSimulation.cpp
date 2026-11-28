/*
    MultiScoper Test Harness - UI Controller: Simulation Methods & JSON Serialization
*/

#include "ui/components/InlineEditLabel.h"
#include "ui/components/MultiScoperAccordion.h"
#include "ui/components/MultiScoperButton.h"
#include "ui/components/MultiScoperDropdown.h"
#include "ui/components/MultiScoperSlider.h"
#include "ui/components/MultiScoperTextField.h"
#include "ui/components/MultiScoperToggle.h"
#include "ui/layout/SidebarComponent.h"
#include "ui/layout/pane/overlays/CrosshairOverlay.h"
#include "ui/panels/OscillatorListComponent.h"
#include "ui/panels/OscillatorListItem.h"

#include "TestUIController.h"

namespace multiscoper::test
{

// ================== Private Simulation Methods ==================

bool TestUIController::tryClickFastPath(juce::Component* component)
{
    if (auto* multiscoperButton = dynamic_cast<MultiScoperButton*>(component))
    {
        multiscoperButton->triggerClick();
        return true;
    }
    if (auto* toggle = dynamic_cast<multiscoper::MultiScoperToggle*>(component))
    {
        toggle->toggle();
        return true;
    }
    if (auto* accordion = dynamic_cast<multiscoper::MultiScoperAccordionSection*>(component))
    {
        accordion->toggle();
        return true;
    }
    return false;
}

void TestUIController::simulateMouseClickAtPoint(juce::Component* component, juce::Point<int> localPoint,
                                                 bool doubleClick, const juce::ModifierKeys& mods)
{
    if (component == nullptr)
        return;

    // Deliver to what a real pointer at this point hits: the deepest child that
    // accepts clicks there (one segment of a segmented bar, say), else the
    // component itself.
    auto* target = component->getComponentAt(localPoint);
    if (target == nullptr)
        target = component;
    if (!doubleClick && mods.getRawFlags() == 0 && tryClickFastPath(target))
        return;

    const auto point = target->getLocalPoint(component, localPoint);
    auto const mouseSource = juce::Desktop::getInstance().getMainMouseSource();
    auto const clickMods = mods.getRawFlags() == 0 ? juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier) : mods;

    juce::MouseEvent const mouseDown(mouseSource, point.toFloat(), clickMods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, target,
                                     target, juce::Time::getCurrentTime(), point.toFloat(),
                                     juce::Time::getCurrentTime(), doubleClick ? 2 : 1, false);

    target->mouseDown(mouseDown);
    target->mouseUp(mouseDown);

    if (doubleClick)
        target->mouseDoubleClick(mouseDown);
}

void TestUIController::simulateMouseClick(juce::Component* component, bool doubleClick, const juce::ModifierKeys& mods)
{
    if (component == nullptr)
        return;

    // Fast path: call widget APIs directly for reliable test automation
    if (!doubleClick && mods.getRawFlags() == 0 && tryClickFastPath(component))
        return;

    auto const center = component->getLocalBounds().getCentre();
    auto const mouseSource = juce::Desktop::getInstance().getMainMouseSource();
    auto const clickMods = mods.getRawFlags() == 0 ? juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier) : mods;

    juce::MouseEvent const mouseDown(mouseSource, center.toFloat(), clickMods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, component,
                                     component, juce::Time::getCurrentTime(), center.toFloat(),
                                     juce::Time::getCurrentTime(), doubleClick ? 2 : 1, false);

    component->mouseDown(mouseDown);
    component->mouseUp(mouseDown);

    if (doubleClick)
        component->mouseDoubleClick(mouseDown);
}

void TestUIController::simulateMouseRightClick(juce::Component* component)
{
    if (component == nullptr)
        return;

    auto const bounds = component->getLocalBounds();
    auto const center = bounds.getCentre();
    auto const& desktop = juce::Desktop::getInstance();
    auto const mouseSource = desktop.getMainMouseSource();

    juce::ModifierKeys const mods(juce::ModifierKeys::popupMenuClickModifier);

    juce::MouseEvent const mouseDown(mouseSource, center.toFloat(), mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, component,
                                     component, juce::Time::getCurrentTime(), center.toFloat(),
                                     juce::Time::getCurrentTime(), 1, false);

    component->mouseDown(mouseDown);
    component->mouseUp(mouseDown);
}

bool TestUIController::tryDragFastPathListItems(juce::Component* from, juce::Component* to)
{
    auto const* fromItem = dynamic_cast<multiscoper::OscillatorListItemComponent*>(from);
    auto const* toItem = dynamic_cast<multiscoper::OscillatorListItemComponent*>(to);
    if (!fromItem || !toItem)
        return false;

    for (auto* p = from->getParentComponent(); p != nullptr; p = p->getParentComponent())
    {
        if (auto* list = dynamic_cast<multiscoper::OscillatorListComponent*>(p))
        {
            int const direction = (to->getY() > from->getY()) ? 1 : -1;
            list->oscillatorMoveRequested(fromItem->getOscillatorId(), direction);
            return true;
        }
    }
    return false;
}

void TestUIController::simulateMouseDrag(juce::Component* from, juce::Component* to, const juce::ModifierKeys& mods)
{
    if (from == nullptr || to == nullptr)
        return;

    // Fast path: JUCE DragAndDropContainer needs OS-level events — use API directly
    if (tryDragFastPathListItems(from, to))
        return;

    auto const fromCenter = from->getLocalBounds().getCentre();
    auto const toCenter = to->getScreenBounds().getCentre() - from->getScreenPosition();
    auto const mouseSource = juce::Desktop::getInstance().getMainMouseSource();

    juce::MouseEvent const mouseDown(mouseSource, fromCenter.toFloat(), mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, from, from,
                                     juce::Time::getCurrentTime(), fromCenter.toFloat(), juce::Time::getCurrentTime(),
                                     1, false);
    from->mouseDown(mouseDown);

    juce::MouseEvent const mouseDrag(mouseSource, toCenter.toFloat(), mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, from, from,
                                     juce::Time::getCurrentTime(), fromCenter.toFloat(), juce::Time::getCurrentTime(),
                                     1, true);
    from->mouseDrag(mouseDrag);
    from->mouseUp(mouseDrag);
}

bool TestUIController::tryDragOffsetFastPathSidebar(juce::Component* component, int deltaX)
{
    auto const* handle = dynamic_cast<multiscoper::SidebarResizeHandle*>(component);
    if (!handle)
        return false;

    juce::Logger::writeToLog("[DragOffset] SidebarResizeHandle fast path: deltaX=" + juce::String(deltaX));
    if (handle->onResizeStart)
        handle->onResizeStart();
    if (handle->onResizeDrag)
        handle->onResizeDrag(deltaX);
    if (handle->onResizeEnd)
        handle->onResizeEnd();
    return true;
}

void TestUIController::simulateMouseDragOffset(juce::Component* component, int deltaX, int deltaY,
                                               const juce::ModifierKeys& mods)
{
    if (component == nullptr)
        return;

    if (tryDragOffsetFastPathSidebar(component, deltaX))
        return;

    auto const center = component->getLocalBounds().getCentre();
    auto const endPoint = center + juce::Point<int>(deltaX, deltaY);
    auto const mouseSource = juce::Desktop::getInstance().getMainMouseSource();

    juce::MouseEvent const mouseDown(mouseSource, center.toFloat(), mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, component,
                                     component, juce::Time::getCurrentTime(), center.toFloat(),
                                     juce::Time::getCurrentTime(), 1, false);
    component->mouseDown(mouseDown);

    juce::MouseEvent const mouseDrag(mouseSource, endPoint.toFloat(), mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, component,
                                     component, juce::Time::getCurrentTime(), center.toFloat(),
                                     juce::Time::getCurrentTime(), 1, true);
    component->mouseDrag(mouseDrag);
    component->mouseUp(mouseDrag);
}

void TestUIController::simulateMouseWheel(juce::Component* component, float deltaX, float deltaY,
                                          const juce::ModifierKeys& mods)
{
    if (component == nullptr)
        return;

    auto const center = component->getLocalBounds().getCentre();
    auto const& desktop = juce::Desktop::getInstance();
    auto const mouseSource = desktop.getMainMouseSource();

    juce::MouseEvent const mouseEvent(mouseSource, center.toFloat(), mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, component,
                                      component, juce::Time::getCurrentTime(), center.toFloat(),
                                      juce::Time::getCurrentTime(), 1, false);

    juce::MouseWheelDetails wheel{};
    wheel.deltaX = deltaX;
    wheel.deltaY = deltaY;
    wheel.isReversed = false;
    wheel.isSmooth = true;
    wheel.isInertial = false;

    component->mouseWheelMove(mouseEvent, wheel);
}

juce::Component* TestUIController::simulateMouseHover(juce::Component* component, juce::Point<int> localPoint)
{
    // Deliver to what a real pointer at this point is over: the deepest child that
    // takes the mouse there (a pane's body under its click-through overlays, say),
    // else the component itself, as clicks do.
    auto* target = component->getComponentAt(localPoint);
    if (target == nullptr)
        target = component;

    const auto point = target->getLocalPoint(component, localPoint).toFloat();
    auto const mouseSource = juce::Desktop::getInstance().getMainMouseSource();
    juce::MouseEvent const mouseEvent(mouseSource, point, juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, target,
                                      target, juce::Time::getCurrentTime(), point, juce::Time::getCurrentTime(), 0,
                                      false);

    target->mouseEnter(mouseEvent);
    target->mouseMove(mouseEvent);
    return target;
}

void TestUIController::simulateKeyPress(juce::Component* component, const juce::KeyPress& key)
{
    if (component == nullptr)
        return;

    // Propagate up the parent chain, mirroring JUCE's normal key event
    // dispatch: if a component doesn't handle the key, its parent gets
    // a chance.
    for (auto* c = component; c != nullptr; c = c->getParentComponent())
    {
        if (c->keyPressed(key))
            return;
    }
}

// ================== JSON Serialization ==================

namespace
{

json buildDropdownItems(multiscoper::MultiScoperDropdown const* dropdown)
{
    json items = json::array();
    for (int i = 0; i < dropdown->getNumItems(); ++i)
    {
        const auto& item = dropdown->getItem(i);
        items.push_back({{"id", item.id.toStdString()}, {"text", item.label.toStdString()}});
    }
    return items;
}

json buildComboBoxItems(juce::ComboBox const* comboBox)
{
    json items = json::array();
    for (int i = 0; i < comboBox->getNumItems(); ++i)
        items.push_back({{"id", comboBox->getItemId(i)}, {"text", comboBox->getItemText(i).toStdString()}});
    return items;
}

/// The crosshair tooltip's readout as tests see it; null while the pointer is off the traces.
json buildCrosshairReadout(const multiscoper::CrosshairOverlay& crosshair)
{
    const auto& readout = crosshair.getReadout();
    if (!readout)
        return nullptr;

    json channels = json::array();
    for (const auto& channel : readout->channels)
        channels.push_back({{"name", channel.name.toStdString()}, {"value", channel.value}});
    return {{"timeMs", readout->timeMs},
            {"position", readout->position ? json(readout->position->toStdString()) : json(nullptr)},
            {"cursor", {{"lane", readout->cursorLane.toStdString()}, {"value", readout->cursorValue}}},
            {"source", readout->source.toStdString()},
            {"mode", readout->mode.toStdString()},
            {"colour", juce::String::toHexString(static_cast<int>(readout->colour.getARGB())).toStdString()},
            {"channels", std::move(channels)}};
}

} // anonymous namespace

bool TestUIController::appendMultiScoperTypeInfo(json& info, juce::Component* component)
{
    if (auto const* toggle = dynamic_cast<multiscoper::MultiScoperToggle*>(component))
    {
        info.update(json{{"type", "toggle"}, {"toggled", toggle->getValue()}, {"value", toggle->getValue()}});
    }
    else if (auto const* multiscoperButton = dynamic_cast<multiscoper::MultiScoperButton*>(component))
    {
        // MultiScoperButton is not a juce::Button subclass, so its toggle
        // state was invisible to assertions without this specialization.
        // Expose text, toggled, and toggleable so tests can verify hold
        // button state, stats pane toggle, and other MultiScoperButton-
        // driven UI.
        info.update(json{{"type", "multiscoperButton"},
                         {"text", multiscoperButton->getText().toStdString()},
                         {"toggled", multiscoperButton->isToggled()},
                         {"toggleable", multiscoperButton->isToggleable()}});
    }
    else if (auto const* multiscoperSlider = dynamic_cast<multiscoper::MultiScoperSlider*>(component))
    {
        info.update(json{{"type", "multiscoperSlider"},
                         {"value", multiscoperSlider->getValue()},
                         {"text", multiscoperSlider->getValueText().toStdString()}});
    }
    else if (auto const* multiscoperText = dynamic_cast<multiscoper::MultiScoperTextField*>(component))
    {
        auto const text = multiscoperText->getText().toStdString();
        info.update(json{{"type", "multiscoperTextField"}, {"text", text}, {"value", text}});
    }
    else if (auto const* multiscoperDropdown = dynamic_cast<const multiscoper::MultiScoperDropdown*>(component))
    {
        info.update(json{{"type", "combobox"},
                         {"selectedId", multiscoperDropdown->getSelectedId().toStdString()},
                         {"selectedText", multiscoperDropdown->getSelectedLabel().toStdString()},
                         {"numItems", multiscoperDropdown->getNumItems()},
                         {"items", buildDropdownItems(multiscoperDropdown)}});
    }
    else if (auto const* accordion = dynamic_cast<multiscoper::MultiScoperAccordionSection*>(component))
    {
        info.update(json{{"type", "accordion"}, {"expanded", accordion->isExpanded()}});
    }
    else if (auto const* inlineLabel = dynamic_cast<multiscoper::InlineEditLabel*>(component))
    {
        info.update(json{{"type", "inlineEditLabel"},
                         {"text", inlineLabel->getText().toStdString()},
                         {"editable", !inlineLabel->isReadOnly()}});
    }
    else if (auto const* crosshair = dynamic_cast<multiscoper::CrosshairOverlay*>(component))
    {
        info.update(json{{"type", "crosshair"},
                         {"crosshairVisible", crosshair->isCrosshairVisible()},
                         {"readout", buildCrosshairReadout(*crosshair)}});
    }
    else
    {
        return false;
    }
    return true;
}

void TestUIController::appendComponentTypeInfo(json& info, juce::Component* component)
{
    if (appendMultiScoperTypeInfo(info, component))
        return;

    if (auto const* button = dynamic_cast<juce::Button*>(component))
    {
        info["type"] = "button";
        info["text"] = button->getButtonText().toStdString();
        info["toggled"] = button->getToggleState();
        info["toggleable"] = button->getClickingTogglesState();
    }
    else if (auto const* comboBox = dynamic_cast<const juce::ComboBox*>(component))
    {
        info["type"] = "combobox";
        info["selectedId"] = comboBox->getSelectedId();
        info["selectedText"] = comboBox->getText().toStdString();
        info["numItems"] = comboBox->getNumItems();
        info["items"] = buildComboBoxItems(comboBox);
    }
    else if (auto const* slider = dynamic_cast<juce::Slider*>(component))
    {
        info["type"] = "slider";
        info["value"] = slider->getValue();
        info["minimum"] = slider->getMinimum();
        info["maximum"] = slider->getMaximum();
        info["interval"] = slider->getInterval();
        info["skewFactor"] = slider->getSkewFactor();
    }
    else if (auto const* label = dynamic_cast<juce::Label*>(component))
    {
        info["type"] = "label";
        info["text"] = label->getText().toStdString();
        info["editable"] = label->isEditable();
    }
    else if (auto const* textEditor = dynamic_cast<juce::TextEditor*>(component))
    {
        info["type"] = "textEditor";
        info["text"] = textEditor->getText().toStdString();
        info["readOnly"] = textEditor->isReadOnly();
        info["multiLine"] = textEditor->isMultiLine();
    }
    else
    {
        info["type"] = "component";
        info["componentName"] = component->getName().toStdString();
        info["componentId"] = component->getComponentID().toStdString();
    }
}

json TestUIController::componentToJson(juce::Component* component, const juce::String& testId)
{
    json info;
    info["testId"] = testId.toStdString();
    info["visible"] = component->isVisible();
    info["showing"] = component->isShowing();
    // Where JUCE has the pointer: real, or moved by the tester's hand while a test runs
    info["pointerOver"] = component->isMouseOver(true);
    info["enabled"] = component->isEnabled();
    // Focus often belongs to a part of a control (a text field's inner editor): the control has
    // focus when focus is in it, and is focusable when the keyboard can reach it or such a part.
    info["hasFocus"] = component->hasKeyboardFocus(true);
    info["focusable"] =
        component->getWantsKeyboardFocus() || juce::KeyboardFocusTraverser().getDefaultComponent(component) != nullptr;

    auto const bounds = component->getBounds();
    info["bounds"] = {
        {"x", bounds.getX()}, {"y", bounds.getY()}, {"width", bounds.getWidth()}, {"height", bounds.getHeight()}};

    auto const screenBounds = component->getScreenBounds();
    info["screenBounds"] = {{"x", screenBounds.getX()},
                            {"y", screenBounds.getY()},
                            {"width", screenBounds.getWidth()},
                            {"height", screenBounds.getHeight()}};

    // What hovering the element shows, while tooltips are on
    if (auto* tooltipClient = dynamic_cast<juce::TooltipClient*>(component))
        info["tooltip"] = tooltipClient->getTooltip().toStdString();

    appendComponentTypeInfo(info, component);
    return info;
}

} // namespace multiscoper::test
