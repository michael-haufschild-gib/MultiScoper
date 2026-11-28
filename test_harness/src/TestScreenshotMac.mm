/*
    MultiScoper Test Harness - macOS Native Screenshot Capture
    Uses macOS screencapture command to capture full window including OpenGL
*/

#include "TestScreenshot.h"

#include <juce_gui_basics/juce_gui_basics.h>

#if JUCE_MAC

#import <Cocoa/Cocoa.h>

namespace multiscoper::test::screenshot
{

std::uint32_t nativeWindowId(juce::Component* component)
{
    auto* peer = component != nullptr ? component->getPeer() : nullptr;
    if (peer == nullptr)
        return 0;

    NSView* view = (__bridge NSView*)peer->getNativeHandle();
    NSWindow* window = view != nil ? [view window] : nil;
    return window != nil ? static_cast<std::uint32_t>([window windowNumber]) : 0;
}

bool captureNativeWindow(std::uint32_t windowId, const juce::File& outputFile)
{
    if (windowId == 0)
        return false;

    outputFile.getParentDirectory().createDirectory();

    // Arguments go straight to the process (no shell), so a caller-supplied path
    // cannot inject commands. -l: that window only, GL surfaces included;
    // -o: no shadow; -x: no shutter sound.
    const juce::StringArray args{"/usr/sbin/screencapture", "-l" + juce::String(windowId), "-o", "-x",
                                 outputFile.getFullPathName()};
    juce::ChildProcess screencapture;
    if (!screencapture.start(args, 0))
        return false;

    constexpr int kCaptureTimeoutMs = 10000;
    if (!screencapture.waitForProcessToFinish(kCaptureTimeoutMs))
    {
        screencapture.kill();
        return false;
    }
    return screencapture.getExitCode() == 0 && outputFile.existsAsFile();
}

}  // namespace multiscoper::test::screenshot

#endif  // JUCE_MAC
