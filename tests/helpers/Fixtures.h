/*
    MultiScoper - Common Test Fixtures
    Reusable test fixture base classes for reducing setup boilerplate
*/

#pragma once

#include "core/MultiScoperState.h"
#include "core/Oscillator.h"

#include "OscillatorBuilder.h"
#include "StateBuilder.h"

#include <gtest/gtest.h>
#include <memory>

namespace multiscoper::test
{

/**
 * Base fixture for State persistence tests
 * Provides MultiScoperState instances
 */
class StateTestFixture : public ::testing::Test
{
protected:
    void SetUp() override { state = std::make_unique<MultiScoperState>(); }

    void TearDown() override { state.reset(); }

    /**
     * Create a state with oscillators
     */
    std::unique_ptr<MultiScoperState> createStateWithOscillators(int count)
    {
        auto builder = StateBuilder();

        for (int i = 0; i < count; ++i)
        {
            auto osc = OscillatorBuilder()
                           .withName(juce::String("Oscillator ") + juce::String(i + 1))
                           .withOrderIndex(i)
                           .build();
            builder.withOscillator(osc);
        }

        return builder.buildUnique();
    }

    /**
     * Serialize and deserialize state (round-trip test helper)
     */
    std::unique_ptr<MultiScoperState> roundTripState(MultiScoperState& original)
    {
        juce::String const xml = original.toXmlString();
        auto restored = std::make_unique<MultiScoperState>();
        if (!restored->fromXmlString(xml))
            ADD_FAILURE() << "round trip: the saved state did not load";
        return restored;
    }

    std::unique_ptr<MultiScoperState> state;
};

} // namespace multiscoper::test
