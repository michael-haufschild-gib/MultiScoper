/*
    MultiScoper - Timing Engine Tests (signed trigger level, display trigger)
*/

#include "test_timing_engine_fixture.h"

TEST_F(TimingEngineTest, TriggerThresholdAcceptsNegativeLevels)
{
    engine.setTriggerThreshold(-0.5f);
    EXPECT_FLOAT_EQ(engine.getConfig().triggerThreshold, -0.5f);
}

TEST_F(TimingEngineTest, TriggerThresholdClamping_Below)
{
    engine.setTriggerThreshold(-1.5f);
    EXPECT_FLOAT_EQ(engine.getConfig().triggerThreshold, -1.0f);
}

TEST_F(TimingEngineTest, FallingEdgeFiresAtNegativeLevel)
{
    engine.setWaveformTriggerMode(WaveformTriggerMode::FallingEdge);
    engine.setTriggerThreshold(-0.5f);

    // Falls from +0.2 to -0.8: crosses -0.5 on the way down.
    EXPECT_TRUE(engine.processBlock(generateStep(64, 0.2f, -0.8f, 32)));

    engine.setWaveformTriggerMode(WaveformTriggerMode::None);
    engine.setWaveformTriggerMode(WaveformTriggerMode::FallingEdge);
    // Falls from +0.2 to -0.3: never reaches -0.5.
    EXPECT_FALSE(engine.processBlock(generateStep(64, 0.2f, -0.3f, 32)));
}

TEST_F(TimingEngineTest, LevelModeUsesMagnitudeOfNegativeLevel)
{
    engine.setWaveformTriggerMode(WaveformTriggerMode::Level);
    engine.setTriggerThreshold(-0.5f);

    EXPECT_FALSE(engine.processBlock(generateStep(64, 0.0f, 0.3f, 32)));
    EXPECT_TRUE(engine.processBlock(generateStep(64, 0.0f, -0.7f, 32)));
}

TEST_F(TimingEngineTest, DisplayTriggerFollowsEdgeModesOnly)
{
    engine.setTriggerThreshold(-0.25f);
    engine.setTriggerHysteresis(0.05f);

    engine.setWaveformTriggerMode(WaveformTriggerMode::FallingEdge);
    auto const trigger = engine.getDisplayTrigger();
    EXPECT_TRUE(trigger.enabled);
    EXPECT_EQ(trigger.edge, TriggerEdge::Falling);
    EXPECT_FLOAT_EQ(trigger.level, -0.25f);
    EXPECT_FLOAT_EQ(trigger.hysteresis, 0.05f);

    engine.setWaveformTriggerMode(WaveformTriggerMode::BothEdges);
    EXPECT_EQ(engine.getDisplayTrigger().edge, TriggerEdge::Both);

    for (auto const mode : {WaveformTriggerMode::None, WaveformTriggerMode::Level, WaveformTriggerMode::Midi,
                            WaveformTriggerMode::Manual})
    {
        engine.setWaveformTriggerMode(mode);
        EXPECT_FALSE(engine.getDisplayTrigger().enabled) << static_cast<int>(mode);
    }
}

TEST_F(TimingEngineTest, SwitchingTriggerModeDropsLatchedDetection)
{
    engine.setWaveformTriggerMode(WaveformTriggerMode::RisingEdge);
    engine.setTriggerThreshold(0.0f);
    ASSERT_TRUE(engine.processBlock(generateStep(64, -0.5f, 0.5f, 32)));

    // The rising-edge hit must not leak into restart-on-note as a phantom note.
    engine.setWaveformTriggerMode(WaveformTriggerMode::Midi);
    EXPECT_FALSE(engine.checkAndClearTrigger());
}
