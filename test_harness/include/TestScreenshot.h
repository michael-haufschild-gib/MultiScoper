/*
    MultiScoper Test Harness - Screenshot Capture
    Window and component captures behind POST /screenshot
*/

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdint>

namespace multiscoper::test::screenshot
{

/// Native id of the window hosting `component` (0 when it has none or on non-macOS).
/// Message thread only: it reads the component's peer.
std::uint32_t nativeWindowId(juce::Component* component);

/// Capture a native window by id, OpenGL surfaces included (macOS screencapture).
/// Safe on any thread; returns false when the capture fails or is unsupported.
bool captureNativeWindow(std::uint32_t windowId, const juce::File& outputFile);

/// Snapshot of a component at scale 1: its software paint only, no OpenGL output.
/// Message thread only.
juce::Image getComponentImage(juce::Component* component);

/// Per-channel median colour of `region` (robust to dithering and thin overlays).
juce::Colour medianColour(const juce::Image& image, juce::Rectangle<int> region);

/// The brightest pixel of `region` (perceived brightness), or transparent black when it is empty.
juce::Colour brightestColour(const juce::Image& image, juce::Rectangle<int> region);

/// Save an image as PNG, creating its directory; false when there is no image or the write fails.
bool saveImage(const juce::Image& image, const juce::File& file);

/// Load a PNG; a null image when the file is missing or unreadable.
juce::Image loadImage(const juce::File& file);

} // namespace multiscoper::test::screenshot
