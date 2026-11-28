/*
    MultiScoper Test Harness - HTTP Server: UI Mouse Interaction Handlers
*/

#include "TestElementRegistry.h"
#include "TestHttpServer.h"

namespace multiscoper::test
{

void TestHttpServer::setupUIMouseRoutes()
{
    server_->Post("/ui/click",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUIClick(req, res); });
    server_->Post("/ui/doubleClick",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUIDoubleClick(req, res); });
    server_->Post("/ui/clickAtOffset",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUIClickAtOffset(req, res); });
    server_->Post("/ui/doubleClickAtOffset", [this](const httplib::Request& req, httplib::Response& res) {
        handleUIDoubleClickAtOffset(req, res);
    });
    server_->Post("/ui/rightClick",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUIRightClick(req, res); });
    server_->Post("/ui/hover",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUIHover(req, res); });
    server_->Post("/ui/select",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUISelect(req, res); });
    server_->Post("/ui/toggle",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUIToggle(req, res); });
    server_->Post("/ui/slider",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUISlider(req, res); });
    server_->Post("/ui/slider/increment",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUISliderIncrement(req, res); });
    server_->Post("/ui/slider/decrement",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUISliderDecrement(req, res); });
    server_->Post("/ui/slider/reset",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUISliderReset(req, res); });
    server_->Post("/ui/drag", [this](const httplib::Request& req, httplib::Response& res) { handleUIDrag(req, res); });
    server_->Post("/ui/dragOffset",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUIDragOffset(req, res); });
    server_->Post("/ui/scroll",
                  [this](const httplib::Request& req, httplib::Response& res) { handleUIScroll(req, res); });
}

void TestHttpServer::handleUIClick(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");

        if (body.contains("trackId"))
            uiController_.setTrackScope(body["trackId"].get<int>(), &daw_);

        bool const ok = uiController_.click(elementId);
        uiController_.clearTrackScope();

        if (ok)
            res.set_content(successResponse().dump(), "application/json");
        else
            res.set_content(errorResponse("Element not found: " + elementId).dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        uiController_.clearTrackScope();
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUIDoubleClick(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");

        if (uiController_.doubleClick(elementId))
            res.set_content(successResponse().dump(), "application/json");
        else
            res.set_content(errorResponse("Element not found: " + elementId).dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUIClickAtOffset(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");
        int const offsetX = body.value("offsetX", 0);
        int const offsetY = body.value("offsetY", 0);

        if (body.contains("trackId"))
            uiController_.setTrackScope(body["trackId"].get<int>(), &daw_);

        bool const ok = uiController_.clickAtOffset(elementId, offsetX, offsetY);
        uiController_.clearTrackScope();

        if (ok)
            res.set_content(successResponse().dump(), "application/json");
        else
            res.set_content(errorResponse("Element not found: " + elementId).dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        uiController_.clearTrackScope();
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUIDoubleClickAtOffset(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");
        int const offsetX = body.value("offsetX", 0);
        int const offsetY = body.value("offsetY", 0);

        if (body.contains("trackId"))
            uiController_.setTrackScope(body["trackId"].get<int>(), &daw_);

        bool const ok = uiController_.doubleClickAtOffset(elementId, offsetX, offsetY);
        uiController_.clearTrackScope();

        if (ok)
            res.set_content(successResponse().dump(), "application/json");
        else
            res.set_content(errorResponse("Element not found: " + elementId).dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        uiController_.clearTrackScope();
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUIRightClick(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");

        if (uiController_.rightClick(elementId))
            res.set_content(successResponse().dump(), "application/json");
        else
            res.set_content(errorResponse("Element not found: " + elementId).dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUIHover(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");
        int const durationMs = body.value("durationMs", 500);
        std::optional<juce::Point<int>> offset;
        if (body.contains("offsetX") || body.contains("offsetY"))
            offset = juce::Point<int>(body.value("offsetX", 0), body.value("offsetY", 0));

        if (uiController_.hover(elementId, durationMs, offset))
            res.set_content(successResponse().dump(), "application/json");
        else
            res.set_content(errorResponse("Element not found: " + elementId).dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUISelect(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");
        std::string const itemText = body.value("itemText", "");

        bool success = false;

        if (body.contains("itemId"))
        {
            if (body["itemId"].is_string())
            {
                std::string const itemIdStr = body["itemId"].get<std::string>();
                success = uiController_.selectById(elementId, itemIdStr);
            }
            else if (body["itemId"].is_number_integer())
            {
                int const itemId = body["itemId"].get<int>();
                success = uiController_.select(elementId, itemId);
            }
        }
        else if (!itemText.empty())
        {
            success = uiController_.selectByText(elementId, itemText);
        }

        if (success)
            res.set_content(successResponse().dump(), "application/json");
        else
            res.set_content(errorResponse("Failed to select item").dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUIToggle(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");
        bool const value = body.value("value", false);

        if (uiController_.toggle(elementId, value))
            res.set_content(successResponse().dump(), "application/json");
        else
            res.set_content(errorResponse("Element not found or not toggleable").dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUISlider(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");
        double const value = body.value("value", 0.0);

        if (uiController_.setSliderValue(elementId, value))
            res.set_content(successResponse().dump(), "application/json");
        else
            res.set_content(errorResponse("Element not found or not a slider").dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUISliderIncrement(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");

        if (uiController_.incrementSlider(elementId))
        {
            json data;
            data["value"] = uiController_.getSliderValue(elementId);
            res.set_content(successResponse(data).dump(), "application/json");
        }
        else
        {
            res.set_content(errorResponse("Element not found or not a slider").dump(), "application/json");
        }
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUISliderDecrement(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");

        if (uiController_.decrementSlider(elementId))
        {
            json data;
            data["value"] = uiController_.getSliderValue(elementId);
            res.set_content(successResponse(data).dump(), "application/json");
        }
        else
        {
            res.set_content(errorResponse("Element not found or not a slider").dump(), "application/json");
        }
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUISliderReset(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");

        if (uiController_.resetSliderToDefault(elementId))
        {
            json data;
            data["value"] = uiController_.getSliderValue(elementId);
            res.set_content(successResponse(data).dump(), "application/json");
        }
        else
        {
            res.set_content(errorResponse("Element not found or not a slider").dump(), "application/json");
        }
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUIDrag(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const from = body.value("from", "");
        std::string const to = body.value("to", "");

        bool const shift = body.value("shift", false);
        bool const alt = body.value("alt", false);
        bool const ctrl = body.value("ctrl", false);

        bool success = false;
        if (shift || alt || ctrl)
        {
            ModifierKeyState mods;
            mods.shift = shift;
            mods.alt = alt;
            mods.ctrl = ctrl;
            success = uiController_.dragWithModifiers(from, to, mods);
        }
        else
        {
            success = uiController_.drag(from, to);
        }

        // Historical note: this handler used to invoke
        // `state.reorderOscillators(from, to)` here as a workaround for
        // synthetic mouse drags not reaching the reorder listener. That
        // listener is now wired via `OscillatorPanelController::oscillatorsReordered`
        // and responds to the real mouse events simulateMouseDrag fires —
        // so the explicit call became a DOUBLE reorder that cancelled the
        // first one, breaking test_drag_between_list_items. The UI path
        // is now the only reorder driver.

        if (success)
            res.set_content(successResponse().dump(), "application/json");
        else
            res.set_content(errorResponse("Failed to drag").dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUIDragOffset(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");
        int const deltaX = body.value("deltaX", 0);
        int const deltaY = body.value("deltaY", 0);

        bool const shift = body.value("shift", false);
        bool const alt = body.value("alt", false);
        bool const ctrl = body.value("ctrl", false);

        bool success = false;
        if (shift || alt || ctrl)
        {
            ModifierKeyState mods;
            mods.shift = shift;
            mods.alt = alt;
            mods.ctrl = ctrl;
            success = uiController_.dragByOffsetWithModifiers(elementId, deltaX, deltaY, mods);
        }
        else
        {
            success = uiController_.dragByOffset(elementId, deltaX, deltaY);
        }

        if (success)
            res.set_content(successResponse().dump(), "application/json");
        else
            res.set_content(errorResponse("Failed to drag by offset").dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleUIScroll(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const elementId = body.value("elementId", "");
        float const deltaY = body.value("deltaY", 0.0f);
        float const deltaX = body.value("deltaX", 0.0f);

        bool const shift = body.value("shift", false);
        bool const alt = body.value("alt", false);
        bool const ctrl = body.value("ctrl", false);

        ScrollResult result;
        if (shift || alt || ctrl)
        {
            ModifierKeyState mods;
            mods.shift = shift;
            mods.alt = alt;
            mods.ctrl = ctrl;
            result = uiController_.scrollWithModifiers(elementId, deltaY, deltaX, mods);
        }
        else
        {
            result = uiController_.scroll(elementId, deltaY, deltaX);
        }

        if (result.success)
        {
            json data;
            data["previousValue"] = result.previousValue;
            data["newValue"] = result.newValue;
            res.set_content(successResponse(data).dump(), "application/json");
        }
        else
        {
            res.set_content(errorResponse("Failed to scroll").dump(), "application/json");
        }
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

} // namespace multiscoper::test
