/*
    MultiScoper - Editor test helpers
    Locate sidebar sections and waveform state inside a live plugin editor.
*/

#pragma once

#include "core/dsp/TriggerLocator.h"
#include "ui/layout/PaneComponent.h"
#include "ui/layout/pane/PaneBody.h"
#include "ui/layout/pane/WaveformStack.h"
#include "ui/layout/sections/TimingSidebarSection.h"

#include "plugin/PluginEditor.h"

#include <vector>

namespace multiscoper::test
{

inline TimingSidebarSection* findTimingSection(juce::Component& root)
{
    if (auto* section = dynamic_cast<TimingSidebarSection*>(&root))
        return section;

    for (auto* child : root.getChildren())
    {
        if (child == nullptr)
            continue;

        if (auto* section = findTimingSection(*child))
            return section;
    }

    return nullptr;
}

inline std::vector<DisplayTriggerSettings> collectWaveformTriggers(MultiScoperPluginEditor& editor)
{
    std::vector<DisplayTriggerSettings> triggers;
    for (const auto& pane : editor.getPaneComponents())
    {
        auto* body = pane != nullptr ? pane->getBody() : nullptr;
        auto* stack = body != nullptr ? body->getWaveformStack() : nullptr;
        if (stack == nullptr)
            continue;
        for (size_t i = 0; i < stack->getOscillatorCount(); ++i)
        {
            if (auto* waveform = stack->getWaveformAt(i))
                triggers.push_back(waveform->getTrigger());
        }
    }
    return triggers;
}

} // namespace multiscoper::test
