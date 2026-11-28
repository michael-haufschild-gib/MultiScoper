/*
    MultiScoper - Waveform lane mapping tests

    Everything that reads a level off the scope (trace, GPU shaders, trigger line, axis
    labels, crosshair) shares one mapping; these tests pin that mapping and check that
    the GPU layout and the readout text agree with it.
*/

#include "ui/layout/pane/overlays/CrosshairOverlay.h"
#include "ui/panels/SoftwareGridRenderer.h"

#include "rendering/WaveformLanes.h"
#include "rendering/WaveformShader.h"

#include <gtest/gtest.h>
#include <vector>

using namespace multiscoper;

TEST(WaveformLanes, SingleLaneSpansTheViewWithFullScaleAtItsEdges)
{
    const auto lanes = waveformLanes(10.0f, 200.0f, false);
    ASSERT_EQ(lanes.count, 1);
    EXPECT_FLOAT_EQ(lanes.at(0).centre(), 110.0f);
    EXPECT_FLOAT_EQ(sampleToLaneY(lanes.at(0), 1.0f, 1.0f), 10.0f) << "+1 at the top edge";
    EXPECT_FLOAT_EQ(sampleToLaneY(lanes.at(0), -1.0f, 1.0f), 210.0f) << "-1 at the bottom edge";
    EXPECT_FLOAT_EQ(sampleToLaneY(lanes.at(0), 0.5f, 2.0f), 10.0f) << "scale 2 puts 0.5 at the edge";
}

TEST(WaveformLanes, StereoStacksTwoEqualLanesFirstChannelOnTop)
{
    const auto lanes = waveformLanes(0.0f, 200.0f, true);
    ASSERT_EQ(lanes.count, 2);
    EXPECT_FLOAT_EQ(lanes.at(0).centre(), 50.0f);
    EXPECT_FLOAT_EQ(lanes.at(1).centre(), 150.0f);
    EXPECT_FLOAT_EQ(lanes.at(1).bottom(), 200.0f);
    EXPECT_EQ(laneIndexAt(lanes, 99.9f), 0);
    EXPECT_EQ(laneIndexAt(lanes, 100.0f), 1);
    EXPECT_EQ(laneIndexAt(lanes, -5.0f), 0) << "above the view reads the top lane";
    EXPECT_EQ(laneIndexAt(lanes, 400.0f), 1) << "below the view reads the bottom lane";
}

TEST(WaveformLanes, ReadingAHeightInvertsDrawingIt)
{
    const auto lanes = waveformLanes(0.0f, 312.0f, true);
    for (const float scale : {0.5f, 1.0f, 3.0f})
        for (const float value : {-0.9f, -0.25f, 0.0f, 0.4f, 1.0f})
            EXPECT_NEAR(laneYToSample(lanes.at(1), sampleToLaneY(lanes.at(1), value, scale), scale), value, 1e-5f);

    EXPECT_FLOAT_EQ(laneYToSample(lanes.at(0), 10.0f, 0.0f), 0.0f) << "a zero scale reads nothing, not infinity";
}

namespace
{
// Exposes the layout every shader uses (protected in the abstract base)
struct ShaderLayout : WaveformShader
{
    using WaveformShader::calculateStereoLayout;
};
} // namespace

// GPU traces drew at 0.45 of the lane while the software path, trigger line and axis
// labels used the full half-lane: a full-scale peak sat 10% short of its label.
TEST(WaveformLanes, GpuShaderLayoutDrawsLevelsWhereTheSoftwarePathDoes)
{
    ShaderRenderParams params;
    params.bounds = {0.0f, 20.0f, 400.0f, 200.0f};
    params.verticalScale = 1.5f;
    const std::vector<float> secondChannel{0.0f, 0.0f};

    for (const bool stereo : {false, true})
    {
        params.isStereo = stereo;
        float centre1 = 0.0f;
        float centre2 = 0.0f;
        float amp1 = 0.0f;
        float amp2 = 0.0f;
        ShaderLayout::calculateStereoLayout(params, &secondChannel, params.bounds.getHeight(), centre1, centre2, amp1,
                                            amp2);

        const auto lanes = waveformLanes(params.bounds.getY(), params.bounds.getHeight(), stereo);
        EXPECT_FLOAT_EQ(centre1 - (0.6f * amp1), sampleToLaneY(lanes.at(0), 0.6f, params.verticalScale));
        EXPECT_FLOAT_EQ(centre2 - (0.6f * amp2), sampleToLaneY(lanes.at(1), 0.6f, params.verticalScale));
    }
}

TEST(AmplitudeAxisLabel, ShowsTheLaneEdgeValueCompactly)
{
    EXPECT_EQ(amplitudeAxisLabel(1.0f), "+1");
    EXPECT_EQ(amplitudeAxisLabel(-1.0f), "-1");
    EXPECT_EQ(amplitudeAxisLabel(0.5f), "+0.5") << "+6 dB of gain halves the edge value";
    EXPECT_EQ(amplitudeAxisLabel(1.0f / 1.4125376f), "+0.71");
    EXPECT_EQ(amplitudeAxisLabel(10.0f), "+10") << "trailing zeros go, integer zeros stay";
    EXPECT_EQ(amplitudeAxisLabel(0.001f), "0");
}

TEST(CrosshairTooltipRows, TimeCursorLevelThenTheSourceAndEachChannelAtThatTime)
{
    using Kind = CrosshairTooltipRow::Kind;
    CrosshairReadout readout;
    readout.timeMs = 10.6667f;
    readout.cursorLane = "R";
    readout.cursorValue = 0.5f;
    readout.source = "Drum Bus";
    readout.mode = "Stereo";
    readout.colour = juce::Colours::red;
    readout.channels = {{.name = "L", .value = -0.78f}, {.name = "R", .value = -0.65f}};

    const auto rows = crosshairTooltipRows(readout);

    ASSERT_EQ(rows.size(), 5u);
    EXPECT_EQ(rows[0].label + " " + rows[0].text, "Time 10.67 ms");
    EXPECT_EQ(rows[1].label + " " + rows[1].text, "Cursor R +0.500 (-6.0 dBFS)");
    EXPECT_EQ(rows[2].kind, Kind::Source);
    EXPECT_EQ(rows[2].label + " " + rows[2].text, "Drum Bus Stereo");
    EXPECT_EQ(rows[2].swatch, juce::Colours::red) << "the swatch ties the tooltip to the trace on screen";
    EXPECT_EQ(rows[3].label + " " + rows[3].text, "L -0.780 (-2.2 dBFS)");
    EXPECT_EQ(rows[4].label + " " + rows[4].text, "R -0.650 (-3.7 dBFS)");
    EXPECT_FALSE(rows[3].emphasised);
    EXPECT_TRUE(rows[4].emphasised) << "the pointer is in the R lane";
    EXPECT_TRUE(rows[3].inSource && rows[4].inSource);
}

TEST(CrosshairTooltipRows, SingleChannelSilenceAndNoData)
{
    CrosshairReadout readout;
    readout.source = "Pad FX";
    readout.mode = "Side";
    readout.channels = {{.name = "Amp", .value = 0.0f}};

    const auto silent = crosshairTooltipRows(readout);
    ASSERT_EQ(silent.size(), 4u);
    EXPECT_EQ(silent[3].label + " " + silent[3].text, "Amp 0.000 (silent)");
    EXPECT_FALSE(silent[3].emphasised) << "one channel: nothing to tell apart";

    readout.channels.clear();
    const auto empty = crosshairTooltipRows(readout);
    ASSERT_EQ(empty.size(), 4u);
    EXPECT_EQ(empty[3].kind, CrosshairTooltipRow::Kind::Note);
    EXPECT_EQ(empty[3].label, "No data") << "no audio has arrived yet";
}

TEST(CrosshairTooltipRows, MusicalPositionLeadsAndLongWindowsReadInSeconds)
{
    CrosshairReadout readout;
    readout.timeMs = 1500.0f;
    readout.position = "2.3.25";
    readout.cursorValue = -0.25f;

    const auto rows = crosshairTooltipRows(readout);

    ASSERT_EQ(rows.size(), 5u) << "position, time, cursor, source, No data";
    EXPECT_EQ(rows[0].label + " " + rows[0].text, "Pos 2.3.25");
    EXPECT_EQ(rows[1].text, "1.500 s");
    EXPECT_EQ(rows[2].label + " " + rows[2].text, "Cursor -0.250 (-12.0 dBFS)") << "a single lane has no lane name";
}

TEST(MusicalPositionText, BarBeatAndPercentOfTheBeatCountedFromOne)
{
    EXPECT_EQ(musicalPositionText(0.0, 4), "1.1.00");
    EXPECT_EQ(musicalPositionText(6.25, 4), "2.3.25");
    EXPECT_EQ(musicalPositionText(4.5, 6), "1.5.50") << "6/8: six beats to the bar";
    EXPECT_EQ(musicalPositionText(3.999, 4), "2.1.00") << "rounds into the next beat, never 1.4.100";
    EXPECT_FALSE(musicalPositionText(1.0, 0).has_value());
    EXPECT_FALSE(musicalPositionText(-1.0, 4).has_value());
}
