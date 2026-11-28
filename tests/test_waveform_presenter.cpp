#include "core/SharedCaptureBuffer.h"
#include "ui/panels/WaveformPresenter.h"

#include "helpers/MockCaptureBuffer.h"

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <vector>

using namespace multiscoper;
using multiscoper::test::MockCaptureBuffer;

class WaveformPresenterTest : public ::testing::Test
{
protected:
    WaveformPresenter presenter;
    std::shared_ptr<MockCaptureBuffer> buffer;

    void SetUp() override
    {
        buffer = std::make_shared<MockCaptureBuffer>();
        // Fill with some dummy data
        buffer->leftData.assign(2048, 0.5f);
        buffer->rightData.assign(2048, -0.5f);
        buffer->metadata.timestamp = 0;
        buffer->metadata.numSamples = 512;

        presenter.setCaptureBuffer(buffer);
        presenter.setDisplaySamples(1024);
        presenter.setDisplayWidth(100);
    }
};

TEST_F(WaveformPresenterTest, ProcessReadsBuffer)
{
    presenter.process();

    EXPECT_TRUE(presenter.hasData());
    EXPECT_FALSE(presenter.getDisplayBuffer1().empty());

    // Check that data matches input (decimated/processed)
    // Input is constant 0.5, so output should be 0.5
    // Note: SignalProcessor might process in place
    // Decimator might average or pick max/min
    EXPECT_NEAR(presenter.getDisplayBuffer1()[0], 0.5f, 0.01f);
}

TEST_F(WaveformPresenterTest, ProcessingModeMono)
{
    presenter.setProcessingMode(ProcessingMode::Mono);
    presenter.process();

    EXPECT_FALSE(presenter.isStereo());
    // Mono mix: (L+R)/2 = (0.5 + -0.5)/2 = 0
    EXPECT_NEAR(presenter.getDisplayBuffer1()[0], 0.0f, 0.01f);
}

TEST_F(WaveformPresenterTest, AutoScaleLogic)
{
    presenter.setAutoScale(true);

    // Input peak is 0.5 (constant 0.5 signal)
    // Target scale should be ~ 0.9 / 0.5 = 1.8

    // Process multiple times to allow smoothing to settle
    for (int i = 0; i < 200; ++i)
    {
        presenter.process();
    }

    float const scale = presenter.getEffectiveScale();
    EXPECT_GT(scale, 1.0f);
    EXPECT_NEAR(scale, 1.8f, 0.1f) << "Scale: " << scale << ", Peak: " << presenter.getPeakLevel();
}

TEST_F(WaveformPresenterTest, ManualScaleDoesNotChange)
{
    presenter.setAutoScale(false);
    presenter.process();

    EXPECT_EQ(presenter.getEffectiveScale(), 1.0f);
}

TEST_F(WaveformPresenterTest, GainProcessing)
{
    // +6dB = 2.0x
    presenter.setGainDb(6.0f);
    presenter.setAutoScale(false);

    presenter.process();

    // Input 0.5 * 2.0 = 1.0
    EXPECT_NEAR(presenter.getDisplayBuffer1()[0], 1.0f, 0.01f);
}

TEST_F(WaveformPresenterTest, RestartRequestWaitsUntilTriggerTimestampIsReached)
{
    buffer->metadata.timestamp = 9000;
    buffer->metadata.numSamples = 128;

    presenter.requestRestartAtTimestamp(10000);
    presenter.process();

    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 0);
    EXPECT_EQ(buffer->lastRequestedSamplesRight, 0);
    EXPECT_FALSE(presenter.hasData());
}

TEST_F(WaveformPresenterTest, RestartRequestClampsReadWindowUntilDisplayWindowIsFilled)
{
    presenter.requestRestartAtTimestamp(10000);

    buffer->metadata.timestamp = 10000;
    buffer->metadata.numSamples = 128;
    presenter.process();
    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 128);
    EXPECT_EQ(buffer->lastRequestedSamplesRight, 128);

    buffer->metadata.timestamp = 10128;
    buffer->metadata.numSamples = 256;
    presenter.process();
    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 384);

    buffer->metadata.timestamp = 15000;
    buffer->metadata.numSamples = 1024;
    presenter.process();
    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 1024);

    // Restart budget should be cleared once full window is available.
    buffer->metadata.timestamp = 17000;
    buffer->metadata.numSamples = 64;
    presenter.process();
    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 1024);
}

TEST_F(WaveformPresenterTest, RestartRequestNewerTriggerOverridesPendingWindow)
{
    presenter.requestRestartAtTimestamp(10000);

    buffer->metadata.timestamp = 10000;
    buffer->metadata.numSamples = 128;
    presenter.process();
    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 128);

    // Newer trigger arrives before the first restart window fills.
    presenter.requestRestartAtTimestamp(10200);

    // Until we reach the new trigger timestamp, presenter should wait.
    buffer->metadata.timestamp = 10100;
    buffer->metadata.numSamples = 64;
    presenter.process();
    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 128);
    EXPECT_FALSE(presenter.hasData());

    // Once we pass the newer trigger point, the window is recalculated from it.
    buffer->metadata.timestamp = 10200;
    buffer->metadata.numSamples = 96;
    presenter.process();
    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 96);
}

TEST_F(WaveformPresenterTest, RestartBurstEventuallyReturnsToFullWindowWhenTriggersStop)
{
    presenter.requestRestartAtTimestamp(10000);

    // Simulate rapid trigger bursts by repeatedly replacing restart timestamp
    // with a newer boundary while timeline advances.
    buffer->metadata.timestamp = 10020;
    buffer->metadata.numSamples = 80;
    presenter.process();
    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 100);

    presenter.requestRestartAtTimestamp(10100);
    buffer->metadata.timestamp = 10110;
    buffer->metadata.numSamples = 90;
    presenter.process();
    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 100);

    presenter.requestRestartAtTimestamp(10200);
    buffer->metadata.timestamp = 10230;
    buffer->metadata.numSamples = 70;
    presenter.process();
    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 100);

    // After bursts stop and enough samples accrue, presenter must converge
    // back to full display window reads.
    buffer->metadata.timestamp = 11250;
    buffer->metadata.numSamples = 1024;
    presenter.process();
    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 1024);

    buffer->metadata.timestamp = 13000;
    buffer->metadata.numSamples = 64;
    presenter.process();
    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 1024);
}

TEST_F(WaveformPresenterTest, RestartRequestWithZeroTimestampAnchorsToCurrentFrameEnd)
{
    buffer->metadata.timestamp = 5000;
    buffer->metadata.numSamples = 128;

    presenter.requestRestartAtTimestamp(0);
    presenter.process();

    // First process anchors to current frame end and waits for post-anchor data.
    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 0);
    EXPECT_FALSE(presenter.hasData());

    buffer->metadata.timestamp = 5128;
    buffer->metadata.numSamples = 64;
    presenter.process();
    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 64);
}

TEST_F(WaveformPresenterTest, RestartRequestWithNegativeTimestampAnchorsToCurrentFrameEnd)
{
    buffer->metadata.timestamp = 7000;
    buffer->metadata.numSamples = 64;

    presenter.requestRestartAtTimestamp(-2);
    presenter.process();

    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 0);
    EXPECT_FALSE(presenter.hasData());

    buffer->metadata.timestamp = 7064;
    buffer->metadata.numSamples = 96;
    presenter.process();
    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 96);
}

TEST_F(WaveformPresenterTest, RestartRequestKeepsFixedDisplayWindowWithTrailingSilence)
{
    presenter.setDisplaySamples(8);
    presenter.setDisplayWidth(2); // targetSamples = 4
    presenter.setAutoScale(false);

    buffer->leftData = {1.0f, 0.0f};
    buffer->rightData = {1.0f, 0.0f};
    buffer->metadata.timestamp = 1000;
    buffer->metadata.numSamples = 2;

    presenter.requestRestartAtTimestamp(1000);
    presenter.process();

    const auto& display = presenter.getDisplayBuffer1();
    ASSERT_EQ(display.size(), 4u);
    EXPECT_NEAR(display[0], 1.0f, 0.01f);
    EXPECT_NEAR(display[1], 0.0f, 0.01f);
    EXPECT_NEAR(display[2], 0.0f, 0.01f);
    EXPECT_NEAR(display[3], 0.0f, 0.01f);
}

TEST_F(WaveformPresenterTest, NoSamplesReadClearsPreviouslyRenderedData)
{
    presenter.process();
    ASSERT_TRUE(presenter.hasData());

    buffer->leftData.clear();
    buffer->rightData.clear();
    presenter.process();

    EXPECT_FALSE(presenter.hasData());
    EXPECT_FLOAT_EQ(presenter.getPeakLevel(), 0.0f);
    EXPECT_FLOAT_EQ(presenter.getRMSLevel(), 0.0f);
}

// === Edge trigger ===

namespace
{

std::vector<float> sineFrame(int numSamples, double cyclesPerSample, double phaseOffsetSamples, float amplitude = 0.8f)
{
    std::vector<float> out(static_cast<size_t>(numSamples));
    for (int i = 0; i < numSamples; ++i)
    {
        const double phase = 2.0 * std::numbers::pi * cyclesPerSample * (static_cast<double>(i) + phaseOffsetSamples);
        out[static_cast<size_t>(i)] = amplitude * static_cast<float>(std::sin(phase));
    }
    return out;
}

float maxAbsDifference(const std::vector<float>& a, const std::vector<float>& b)
{
    float worst = 0.0f;
    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i)
        worst = std::max(worst, std::abs(a[i] - b[i]));
    return worst;
}

DisplayTriggerSettings risingZeroCross()
{
    return {.enabled = true, .edge = TriggerEdge::Rising, .level = 0.0f, .hysteresis = 0.01f};
}

} // namespace

// A periodic tone captured at different moments must render the same picture when
// triggered; without the trigger the picture slides as the capture phase changes.
TEST_F(WaveformPresenterTest, TriggeredFramesOfPeriodicSignalRenderIdentically)
{
    constexpr double kCyclesPerSample = 1.0 / 97.3; // Not an integer period
    presenter.setAutoScale(false);
    // Wider than the window: the display path interpolates instead of peak-picking,
    // so the comparison measures alignment, not bucket boundaries.
    presenter.setDisplayWidth(1024);

    auto const renderAtPhase = [&](double phase) {
        buffer->leftData = sineFrame(4096, kCyclesPerSample, phase);
        buffer->rightData = buffer->leftData;
        presenter.process();
        return presenter.getDisplayBuffer1();
    };

    const auto freeA = renderAtPhase(0.0);
    const auto freeB = renderAtPhase(41.6);
    EXPECT_FALSE(presenter.isFrameTriggered());
    EXPECT_GT(maxAbsDifference(freeA, freeB), 0.3f);

    presenter.setTrigger(risingZeroCross());
    const auto trigA = renderAtPhase(0.0);
    EXPECT_TRUE(presenter.isFrameTriggered());
    const auto trigB = renderAtPhase(41.6);
    EXPECT_TRUE(presenter.isFrameTriggered());
    const auto trigC = renderAtPhase(73.1);

    ASSERT_EQ(trigA.size(), freeA.size());
    EXPECT_LT(maxAbsDifference(trigA, trigB), 0.01f);
    EXPECT_LT(maxAbsDifference(trigA, trigC), 0.01f);
}

// Display gain zooms the view; the trigger level stays a level of the signal, as on
// the axis labels and the crosshair.
TEST_F(WaveformPresenterTest, DisplayGainDoesNotMoveTheTriggerLevel)
{
    presenter.setAutoScale(false);
    presenter.setGainDb(20.0f * std::log10(2.0f));
    buffer->leftData = sineFrame(4096, 1.0 / 97.3, 0.0, 0.4f);
    buffer->rightData = buffer->leftData;

    presenter.setTrigger({.enabled = true, .edge = TriggerEdge::Rising, .level = 0.6f, .hysteresis = 0.01f});
    presenter.process();
    EXPECT_FALSE(presenter.isFrameTriggered()) << "a 0.4 signal never reaches 0.6, though the 2x view shows 0.8";
    EXPECT_NEAR(presenter.getSignalScale(), 2.0f, 1e-4f);

    presenter.setTrigger({.enabled = true, .edge = TriggerEdge::Rising, .level = 0.3f, .hysteresis = 0.01f});
    presenter.process();
    EXPECT_TRUE(presenter.isFrameTriggered());
}

TEST_F(WaveformPresenterTest, TriggerReadsSearchHistoryInFrontOfTheWindow)
{
    presenter.setTrigger(risingZeroCross());
    presenter.process();

    // 1024 display + 1024 search history + 1 interpolation sample.
    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 1024 + 1024 + 1);

    presenter.setTrigger({});
    presenter.process();
    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 1024);
}

TEST_F(WaveformPresenterTest, TriggerWithoutCrossingShowsNewestSamples)
{
    // A positive, falling ramp never crosses zero: the frame must be the newest
    // 1024 samples (the tail), not the oldest ones that were read as history.
    std::vector<float> ramp(2049);
    for (size_t i = 0; i < ramp.size(); ++i)
        ramp[i] = 0.9f - (0.8f * static_cast<float>(i) / static_cast<float>(ramp.size() - 1));
    buffer->leftData = ramp;
    buffer->rightData = ramp;

    presenter.setTrigger(risingZeroCross());
    presenter.process();

    EXPECT_FALSE(presenter.isFrameTriggered());
    ASSERT_TRUE(presenter.hasData());
    EXPECT_NEAR(presenter.getPeakLevel(), ramp[ramp.size() - 1024], 1e-4f);
}

TEST_F(WaveformPresenterTest, StereoTriggerFallsBackToRightChannelWhenLeftIsSilent)
{
    presenter.setDisplayWidth(1024);
    presenter.setTrigger(risingZeroCross());

    auto const renderRightAtPhase = [&](double phase) {
        buffer->leftData.assign(4096, 0.0f);
        buffer->rightData = sineFrame(4096, 1.0 / 61.7, phase);
        presenter.process();
        EXPECT_TRUE(presenter.isFrameTriggered());
        return presenter.getDisplayBuffer2();
    };

    const auto first = renderRightAtPhase(10.0);
    const auto second = renderRightAtPhase(37.9);

    ASSERT_FALSE(first.empty());
    EXPECT_NEAR(first.front(), 0.0f, 0.01f); // Window opens on the rising zero crossing
    EXPECT_LT(maxAbsDifference(first, second), 0.01f);
}

TEST_F(WaveformPresenterTest, RestartWindowTakesPrecedenceOverTrigger)
{
    buffer->leftData = sineFrame(4096, 1.0 / 64.0, 0.0);
    buffer->rightData = buffer->leftData;
    presenter.setTrigger(risingZeroCross());

    presenter.requestRestartAtTimestamp(10000);
    buffer->metadata.timestamp = 10000;
    buffer->metadata.numSamples = 128;
    presenter.process();

    EXPECT_EQ(buffer->lastRequestedSamplesLeft, 128);
    EXPECT_FALSE(presenter.isFrameTriggered());

    // Once the restart window has filled, triggering resumes.
    buffer->metadata.timestamp = 12000;
    buffer->metadata.numSamples = 1024;
    presenter.process();
    presenter.process();
    EXPECT_TRUE(presenter.isFrameTriggered());
}

TEST_F(WaveformPresenterTest, DisablingTriggerClearsTriggeredState)
{
    buffer->leftData = sineFrame(4096, 1.0 / 64.0, 0.0);
    buffer->rightData = buffer->leftData;
    presenter.setTrigger(risingZeroCross());
    presenter.process();
    ASSERT_TRUE(presenter.isFrameTriggered());

    presenter.setTrigger({});
    EXPECT_FALSE(presenter.isFrameTriggered());
    EXPECT_FALSE(presenter.getTrigger().enabled);
}

// Bug caught: a mono source writes only capture channel 0, but the presenter read
// channel 1 anyway, so Side showed L/2 instead of silence and Mid showed L/2.
TEST_F(WaveformPresenterTest, MonoSourceIgnoresTheUnwrittenRightChannel)
{
    presenter.setAutoScale(false);
    buffer->leftData.assign(2048, 0.6f);
    buffer->rightData.assign(2048, -0.2f); // Leftover data in the unwritten channel
    buffer->metadata.numChannels = 1;

    presenter.setProcessingMode(ProcessingMode::Side);
    presenter.process();
    ASSERT_FALSE(presenter.getDisplayBuffer1().empty());
    EXPECT_FLOAT_EQ(presenter.getPeakLevel(), 0.0f) << "a mono source has no side signal";

    presenter.setProcessingMode(ProcessingMode::Mid);
    presenter.process();
    EXPECT_NEAR(presenter.getPeakLevel(), 0.6f, 1e-5f) << "mid of a mono source is the source itself";

    presenter.setProcessingMode(ProcessingMode::FullStereo);
    presenter.process();
    ASSERT_EQ(presenter.getDisplayBuffer2().size(), presenter.getDisplayBuffer1().size());
    EXPECT_EQ(presenter.getDisplayBuffer2(), presenter.getDisplayBuffer1()) << "both traces show the mono source";
}
