/*
    MultiScoper Test Harness - HTTP Server: UI Keyboard, Focus, Wait & Element Query Handlers
*/

#include "TestElementRegistry.h"
#include "TestHttpServer.h"

#include <map>
#include <optional>
#include <string_view>

namespace multiscoper::test
{

namespace
{

// Maps a key name string to a JUCE key code. Returns 0 on unknown key.
int mapKeyNameToCode(const std::string& key)
{
    // Built on first use: JUCE defines the KeyPress codes in another translation unit.
    static const std::map<std::string_view, int, std::less<>> namedKeys{
        {"escape", juce::KeyPress::escapeKey},
        {"enter", juce::KeyPress::returnKey},
        {"return", juce::KeyPress::returnKey},
        {"space", juce::KeyPress::spaceKey},
        {"tab", juce::KeyPress::tabKey},
        {"backspace", juce::KeyPress::backspaceKey},
        {"delete", juce::KeyPress::deleteKey},
        {"up", juce::KeyPress::upKey},
        {"down", juce::KeyPress::downKey},
        {"left", juce::KeyPress::leftKey},
        {"right", juce::KeyPress::rightKey},
        {"home", juce::KeyPress::homeKey},
        {"end", juce::KeyPress::endKey},
        {"pageup", juce::KeyPress::pageUpKey},
        {"pagedown", juce::KeyPress::pageDownKey},
        {"f1", juce::KeyPress::F1Key},
        {"f2", juce::KeyPress::F2Key},
        {"f3", juce::KeyPress::F3Key},
        {"f4", juce::KeyPress::F4Key},
        {"f5", juce::KeyPress::F5Key},
        {"f6", juce::KeyPress::F6Key},
        {"f7", juce::KeyPress::F7Key},
        {"f8", juce::KeyPress::F8Key},
        {"f9", juce::KeyPress::F9Key},
        {"f10", juce::KeyPress::F10Key},
        {"f11", juce::KeyPress::F11Key},
        {"f12", juce::KeyPress::F12Key},
    };

    if (auto const named = namedKeys.find(key); named != namedKeys.end())
        return named->second;
    if (key.length() == 1)
        return key[0];
    return 0;
}

} // anonymous namespace

void TestHttpServer::setupUIKeyboardRoutes()
{
    // Keyboard
    server_->Post("/ui/keyPress",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUIKeyPress(req, res); });
    server_->Post("/ui/typeText",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUITypeText(req, res); });
    server_->Post("/ui/clearText",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUIClearText(req, res); });

    // Focus
    server_->Post("/ui/focus",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUIFocus(req, res); });
    server_->Get("/ui/focused",
                 [this](const httplib::Request& req, httplib::Response& res) { handleUIGetFocused(req, res); });
    server_->Post("/ui/focusNext",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUIFocusNext(req, res); });
    server_->Post("/ui/focusPrevious",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUIFocusPrevious(req, res); });

    // Wait
    server_->Post("/ui/waitForElement",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUIWaitForElement(req, res); });
    server_->Post("/ui/waitForVisible",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUIWaitForVisible(req, res); });
    server_->Post("/ui/waitForEnabled",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUIWaitForEnabled(req, res); });

    // State queries
    server_->Get("/ui/state", [this](const httplib::Request& req, httplib::Response& res) { handleUIState(req, res); });
    server_->Get("/ui/elements",
                 [this](const httplib::Request& req, httplib::Response& res) { handleUIElements(req, res); });
    server_->Get(R"(/ui/element/(.+))",
                 [this](const httplib::Request& req, httplib::Response& res) { handleUIElement(req, res); });
}

void TestHttpServer::handleUIKeyPress(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const key = body.value("key", "");
        std::string const elementId = body.value("elementId", "");
        bool const shift = body.value("shift", false);
        bool const alt = body.value("alt", false);
        bool const ctrl = body.value("ctrl", false);

        int const keyCode = mapKeyNameToCode(key);
        if (keyCode == 0)
        {
            res.set_content(errorResponse("Unknown key: " + key).dump(), "application/json");
            return;
        }

        bool success = false;
        if (shift || alt || ctrl)
        {
            ModifierKeyState mods;
            mods.shift = shift;
            mods.alt = alt;
            mods.ctrl = ctrl;
            success = uiController_.pressKeyWithModifiers(keyCode, mods, elementId);
        }
        else
        {
            success = uiController_.pressKey(keyCode, elementId);
        }

        if (success)
            res.set_content(successResponse().dump(), "application/json");
        else
            res.set_content(errorResponse("Failed to press key").dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUITypeText(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");
        std::string const text = body.value("text", "");

        if (uiController_.typeText(elementId, text))
            res.set_content(successResponse().dump(), "application/json");
        else
            res.set_content(errorResponse("Element not found or not a text input").dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUIClearText(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");

        if (uiController_.clearText(elementId))
            res.set_content(successResponse().dump(), "application/json");
        else
            res.set_content(errorResponse("Element not found or not a text input").dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUIFocus(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");

        if (uiController_.setFocus(elementId))
            res.set_content(successResponse().dump(), "application/json");
        else
            res.set_content(errorResponse("Element not found: " + elementId).dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUIGetFocused(const httplib::Request& /*unused*/, httplib::Response& res)
{
    auto const focusedId = uiController_.getFocusedElementId();
    json data;
    data["elementId"] = focusedId.toStdString();
    data["hasFocus"] = focusedId.isNotEmpty();
    res.set_content(successResponse(data).dump(), "application/json");
}

void TestHttpServer::handleUIFocusNext(const httplib::Request& /*unused*/, httplib::Response& res)
{
    if (uiController_.focusNext())
    {
        json data;
        data["focusedElement"] = uiController_.getFocusedElementId().toStdString();
        res.set_content(successResponse(data).dump(), "application/json");
    }
    else
    {
        res.set_content(errorResponse("No focused element").dump(), "application/json");
    }
}

void TestHttpServer::handleUIFocusPrevious(const httplib::Request& /*unused*/, httplib::Response& res)
{
    if (uiController_.focusPrevious())
    {
        json data;
        data["focusedElement"] = uiController_.getFocusedElementId().toStdString();
        res.set_content(successResponse(data).dump(), "application/json");
    }
    else
    {
        res.set_content(errorResponse("No focused element").dump(), "application/json");
    }
}

void TestHttpServer::handleUIWaitForElement(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");
        int const timeoutMs = body.value("timeoutMs", 5000);

        json data;
        data["found"] = uiController_.waitForElement(elementId, timeoutMs);
        data["elementId"] = elementId;
        res.set_content(successResponse(data).dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUIWaitForVisible(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");
        int const timeoutMs = body.value("timeoutMs", 5000);

        json data;
        data["visible"] = uiController_.waitForVisible(elementId, timeoutMs);
        data["elementId"] = elementId;
        res.set_content(successResponse(data).dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUIWaitForEnabled(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");
        int const timeoutMs = body.value("timeoutMs", 5000);

        json data;
        data["enabled"] = uiController_.waitForEnabled(elementId, timeoutMs);
        data["elementId"] = elementId;
        res.set_content(successResponse(data).dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUIState(const httplib::Request& /*unused*/, httplib::Response& res)
{
    auto const state = uiController_.getUIState();
    res.set_content(successResponse(state).dump(), "application/json");
}

void TestHttpServer::handleUIElement(const httplib::Request& req, httplib::Response& res)
{
    std::string const elementId = req.matches[1];

    // Resolve the optional track scope on the request thread but apply it
    // inside the async closure so that a concurrent request cannot mutate
    // the shared controller scope between dispatch and execution.
    std::optional<int> trackScope;
    if (req.has_param("trackId"))
    {
        trackScope = tryResolveTrackId(req, res);
        if (!trackScope)
            return; // tryResolveTrackId has answered 400
    }

    // Run on message thread — component queries (isVisible, isShowing,
    // getBounds) must only be called there to avoid data races.
    // Capture by shared_ptr so if we time out and return, the lambda can
    // still execute later without touching dead stack memory.
    auto const info = std::make_shared<json>();
    auto const done = std::make_shared<juce::WaitableEvent>();
    auto& ctrl = uiController_;
    TestDAW* dawPtr = &daw_;
    juce::MessageManager::callAsync([info, done, &ctrl, elementId, trackScope, dawPtr] {
        // setTrackScope/getElementInfo can throw. Guarantee clearTrackScope
        // and done->signal() run on every path so we never leave the UI
        // controller pinned to the wrong track and never deadlock the HTTP
        // worker waiting on an event that's never signalled. The error JSON
        // is constructed inline to avoid capturing `this` just to reach
        // TestHttpServer::errorResponse — the handler below the callAsync
        // only checks `info->contains("error")`, so this shape is enough.
        try
        {
            if (trackScope.has_value())
                ctrl.setTrackScope(*trackScope, dawPtr);
            *info = ctrl.getElementInfo(juce::String(elementId));
        }
        catch (const std::exception& e)
        {
            *info = json{{"success", false}, {"error", std::string(e.what())}};
        }
        catch (...)
        {
            *info = json{{"success", false}, {"error", "unknown exception in getElementInfo"}};
        }
        if (trackScope.has_value())
            ctrl.clearTrackScope();
        done->signal();
    });
    bool const waited = done->wait(3000);

    if (!waited)
    {
        fprintf(stderr, "[UIElement] TIMEOUT for %s\n", elementId.c_str());
        res.status = 504;
        res.set_content(errorResponse("Timeout waiting for message thread: " + elementId).dump(), "application/json");
        return;
    }
    fprintf(stderr, "[UIElement] callAsync completed for %s, info.contains(error)=%d\n", elementId.c_str(),
            info->contains("error") ? 1 : 0);

    if (info->contains("error"))
    {
        res.status = 404;
        res.set_content(errorResponse("Element not found: " + elementId).dump(), "application/json");
        return;
    }

    res.set_content(successResponse(*info).dump(), "application/json");
}

void TestHttpServer::handleUIElements(const httplib::Request& /*unused*/, httplib::Response& res)
{
    // Build the response on the message thread because component methods
    // (isVisible, isEnabled, getBounds) must only be called there.
    // Capture by shared_ptr so a late-firing lambda cannot touch dead stack.
    auto const data = std::make_shared<json>();
    auto const done = std::make_shared<juce::WaitableEvent>();

    juce::MessageManager::callAsync([data, done] {
        (*data)["count"] = 0;
        (*data)["elements"] = json::array();

        // getAllElements() uses SafePointer internally — dead components
        // are automatically filtered out and cleaned from the registry.
        auto const elements = TestElementRegistry::getInstance().getAllElements();
        for (const auto& [testId, component] : elements)
        {
            json elementInfo;
            elementInfo["testId"] = testId.toStdString();
            elementInfo["visible"] = component->isVisible();
            elementInfo["enabled"] = component->isEnabled();

            auto const bounds = component->getBounds();
            elementInfo["bounds"] = {{"x", bounds.getX()},
                                     {"y", bounds.getY()},
                                     {"width", bounds.getWidth()},
                                     {"height", bounds.getHeight()}};

            (*data)["elements"].push_back(elementInfo);
        }

        (*data)["count"] = static_cast<int>((*data)["elements"].size());
        done->signal();
    });

    if (!done->wait(5000))
    {
        res.status = 504;
        res.set_content(errorResponse("Timeout waiting for UI elements enumeration").dump(), "application/json");
        return;
    }
    res.set_content(successResponse(*data).dump(), "application/json");
}

} // namespace multiscoper::test
