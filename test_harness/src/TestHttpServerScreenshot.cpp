/*
    MultiScoper Test Harness - HTTP Server: Screenshot Handler
*/

#include "TestHttpServer.h"
#include "TestScreenshot.h"

namespace multiscoper::test
{

void TestHttpServer::setupScreenshotRoutes()
{
    server_->Post("/screenshot",
                  [this](const httplib::Request& req, httplib::Response& res) { handleScreenshot(req, res); });
}

void TestHttpServer::handleScreenshot(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto body = json::parse(req.body);
        const juce::File outputFile(juce::String(body.value("path", "/tmp/screenshot.png")));
        auto const target = std::make_shared<ScreenshotTarget>();
        target->element = juce::String(body.value("element", "window"));
        if (body.contains("probe"))
        {
            const auto& p = body["probe"];
            target->probe = juce::Rectangle<int>(p.value("x", 0), p.value("y", 0), p.value("w", 0), p.value("h", 0));
        }

        const auto result = captureScreenshot(target, outputFile);
        if (!result)
        {
            res.set_content(errorResponse("Failed to capture screenshot").dump(), "application/json");
            return;
        }
        json data;
        data["path"] = outputFile.getFullPathName().toStdString();
        data["method"] = result->method;
        if (result->probe)
        {
            const auto rgb = [](juce::Colour c) {
                return json{{"r", c.getRed()}, {"g", c.getGreen()}, {"b", c.getBlue()}};
            };
            data["probe"] = rgb(*result->probe);
            if (result->probeBrightest)
                data["probe"]["brightest"] = rgb(*result->probeBrightest);
        }
        res.set_content(successResponse(data).dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::resolveScreenshotTarget(ScreenshotTarget& target)
{
    if (target.element != "window")
    {
        target.wantSnapshot = true;
        if (auto* component = TestElementRegistry::getInstance().findValidElement(target.element))
            target.snapshot = screenshot::getComponentImage(component);
        return;
    }

    auto const* editor = daw_.getPrimaryEditor();
    auto* window = editor != nullptr ? editor->getTopLevelComponent() : nullptr;
    if (window == nullptr)
        return;

    // A native capture spans the whole window frame (title bar included); a
    // snapshot spans the top-level component at scale 1.
    target.windowId = target.wantSnapshot ? 0 : screenshot::nativeWindowId(window);
    juce::BorderSize<int> frame; // None while the window manager has not reported it (Linux, briefly)
    if (auto const* peer = window->getPeer(); peer != nullptr && target.windowId != 0)
    {
        if (auto const size = peer->getFrameSizeIfPresent())
            frame = *size;
    }
    if (target.probe)
        target.probeInImage = window->getLocalArea(editor, *target.probe).translated(frame.getLeft(), frame.getTop());
    target.imageWidthPoints = window->getWidth() + frame.getLeftAndRight();
    if (target.windowId == 0)
        target.snapshot = screenshot::getComponentImage(window);
}

std::optional<TestHttpServer::ScreenshotResult>
TestHttpServer::captureScreenshot(const std::shared_ptr<ScreenshotTarget>& target, const juce::File& outputFile)
{
    // Component work runs on the message thread; the native capture is a child
    // process and runs here, so the UI keeps painting while the window server
    // grabs the frame.
    const auto resolve = [this, target] { resolveScreenshotTarget(*target); };
    if (!runOnMessageThreadBlocking(resolve, 5000, "captureScreenshot.resolve"))
        return std::nullopt;

    ScreenshotResult result;
    juce::Image image;
    if (target->windowId != 0 && screenshot::captureNativeWindow(target->windowId, outputFile))
    {
        result.method = "nativeWindow";
        if (target->probe)
            image = screenshot::loadImage(outputFile);
    }
    else
    {
        if (target->windowId != 0)
        {
            // Native capture failed (e.g. no screen-recording permission): paint snapshot instead
            target->wantSnapshot = true;
            if (!runOnMessageThreadBlocking(resolve, 5000, "captureScreenshot.snapshot"))
                return std::nullopt;
        }
        if (!target->snapshot.isValid() || !screenshot::saveImage(target->snapshot, outputFile))
            return std::nullopt;
        result.method = "componentSnapshot";
        image = target->snapshot;
    }

    if (target->probe && image.isValid() && target->imageWidthPoints > 0)
    {
        const float scale = static_cast<float>(image.getWidth()) / static_cast<float>(target->imageWidthPoints);
        const auto area = (target->probeInImage.toFloat() * scale).toNearestInt().getIntersection(image.getBounds());
        if (!area.isEmpty())
        {
            result.probe = screenshot::medianColour(image, area);
            result.probeBrightest = screenshot::brightestColour(image, area);
        }
    }
    return result;
}

} // namespace multiscoper::test
