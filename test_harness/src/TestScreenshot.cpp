/*
    MultiScoper Test Harness - Screenshot Capture
*/

#include "TestScreenshot.h"

#include <juce_graphics/juce_graphics.h>

#include <algorithm>
#include <cstddef>
#include <vector>

namespace multiscoper::test::screenshot
{

#if !JUCE_MAC
std::uint32_t nativeWindowId(juce::Component*) { return 0; }

bool captureNativeWindow(std::uint32_t, const juce::File&) { return false; }
#endif

juce::Image getComponentImage(juce::Component* component)
{
    if (component == nullptr)
        return {};

    return component->createComponentSnapshot(component->getLocalBounds(), true, 1.0f);
}

juce::Colour medianColour(const juce::Image& image, juce::Rectangle<int> region)
{
    const auto area = region.getIntersection(image.getBounds());
    if (area.isEmpty())
        return {};

    std::vector<std::uint8_t> red;
    std::vector<std::uint8_t> green;
    std::vector<std::uint8_t> blue;
    const auto count = static_cast<size_t>(area.getWidth()) * static_cast<size_t>(area.getHeight());
    red.reserve(count);
    green.reserve(count);
    blue.reserve(count);
    const juce::Image::BitmapData pixels(image, area.getX(), area.getY(), area.getWidth(), area.getHeight());
    for (int y = 0; y < area.getHeight(); ++y)
    {
        for (int x = 0; x < area.getWidth(); ++x)
        {
            const auto c = pixels.getPixelColour(x, y);
            red.push_back(c.getRed());
            green.push_back(c.getGreen());
            blue.push_back(c.getBlue());
        }
    }
    const auto median = [](std::vector<std::uint8_t>& v) {
        auto const mid = v.begin() + static_cast<std::ptrdiff_t>(v.size() / 2);
        std::nth_element(v.begin(), mid, v.end());
        return *mid;
    };
    return {median(red), median(green), median(blue)};
}

juce::Colour brightestColour(const juce::Image& image, juce::Rectangle<int> region)
{
    const auto area = region.getIntersection(image.getBounds());
    if (area.isEmpty())
        return {};

    const juce::Image::BitmapData pixels(image, area.getX(), area.getY(), area.getWidth(), area.getHeight());
    juce::Colour brightest = pixels.getPixelColour(0, 0);
    for (int y = 0; y < area.getHeight(); ++y)
    {
        for (int x = 0; x < area.getWidth(); ++x)
        {
            const auto c = pixels.getPixelColour(x, y);
            if (c.getPerceivedBrightness() > brightest.getPerceivedBrightness())
                brightest = c;
        }
    }
    return brightest;
}

bool saveImage(const juce::Image& image, const juce::File& file)
{
    if (image.isNull())
        return false;

    file.getParentDirectory().createDirectory();

    juce::FileOutputStream stream(file);
    if (!stream.openedOk())
        return false;

    juce::PNGImageFormat pngFormat;
    return pngFormat.writeImageToStream(image, stream);
}

juce::Image loadImage(const juce::File& file)
{
    if (!file.existsAsFile())
        return {};

    juce::FileInputStream stream(file);
    if (!stream.openedOk())
        return {};

    juce::PNGImageFormat pngFormat;
    return pngFormat.decodeImage(stream);
}

} // namespace multiscoper::test::screenshot
