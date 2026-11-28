/*
    MultiScoper - User data directory
    The one place that says where the user's preferences, themes and presets live.
*/

#pragma once

#include <juce_core/juce_core.h>

namespace multiscoper
{

/// ~/Library/Application Support/MultiScoper on macOS; the app-data folder's MultiScoper elsewhere.
/// Holds preferences.xml, themes/ and presets/. Shared by every instance and every host.
[[nodiscard]] inline juce::File userDataDirectory()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
#if JUCE_MAC
        .getChildFile("Application Support")
#endif
        .getChildFile("MultiScoper");
}

} // namespace multiscoper
