/*
    MultiScoper - Display names

    Oscillator and pane names come from typing, API calls and saved sessions, and are
    shown in single-line labels and text fields. They are stored in the one form
    every one of those can show.
*/

#pragma once

#include <juce_core/juce_core.h>

namespace multiscoper
{

/// A name as one line of printable text: each run of control characters (line
/// breaks, tabs) becomes a single space; everything else is kept as given.
[[nodiscard]] inline juce::String toSingleLineName(const juce::String& name)
{
    juce::String result;
    result.preallocateBytes(name.getNumBytesAsUTF8());
    bool previousWasControl = false;
    for (auto p = name.getCharPointer(); !p.isEmpty();)
    {
        const juce::juce_wchar c = p.getAndAdvance();
        const bool isControl = c < 0x20 || c == 0x7f;
        if (!isControl)
            result += c;
        else if (!previousWasControl)
            result += static_cast<juce::juce_wchar>(' ');
        previousWasControl = isControl;
    }
    return result;
}

} // namespace multiscoper
