/*
    MultiScoper - Waveform Presenter goniometer (stereo field) tests
*/

#include "ui/panels/WaveformPresenter.h"

#include "helpers/MockCaptureBuffer.h"

#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <vector>

using namespace multiscoper;
using multiscoper::test::MockCaptureBuffer;

namespace
{

std::vector<float> sine(size_t count, double cyclesPerSample, double phase, float amplitude)
{
    std::vector<float> samples(count);
    for (size_t i = 0; i < count; ++i)
        samples[i] =
            amplitude *
            static_cast<float>(std::sin(2.0 * std::numbers::pi * ((static_cast<double>(i) * cyclesPerSample) + phase)));
    return samples;
}

} // namespace

class WaveformPresenterGoniometerTest : public ::testing::Test
{
protected:
    WaveformPresenter presenter;
    std::shared_ptr<MockCaptureBuffer> buffer = std::make_shared<MockCaptureBuffer>();

    void SetUp() override
    {
        presenter.setCaptureBuffer(buffer);
        presenter.setProcessingMode(ProcessingMode::Goniometer);
        presenter.setDisplaySamples(4096);
        presenter.setDisplayWidth(256); // 512 points: the 4096-sample window must be decimated
        presenter.setAutoScale(false);
    }
};

TEST_F(WaveformPresenterGoniometerTest, DecimatedTraceKeepsLeftAndRightFromTheSameInstant)
{
    // R = -0.5 * L at every instant. Per-channel peak picking would pair samples from
    // different instants and break the relation.
    buffer->leftData = sine(4096, 1.0 / 37.7, 0.0, 0.8f);
    buffer->rightData.resize(buffer->leftData.size());
    for (size_t i = 0; i < buffer->leftData.size(); ++i)
        buffer->rightData[i] = -0.5f * buffer->leftData[i];

    presenter.process();

    const auto& left = presenter.getDisplayBuffer1();
    const auto& right = presenter.getDisplayBuffer2();
    ASSERT_EQ(left.size(), 512u);
    ASSERT_EQ(right.size(), left.size());
    for (size_t i = 0; i < left.size(); ++i)
        ASSERT_NEAR(right[i], -0.5f * left[i], 1e-6f) << "point " << i;
}

TEST_F(WaveformPresenterGoniometerTest, CorrelationIsPlusOneForMonoAndMinusOneForPolarityFlip)
{
    buffer->leftData = sine(4096, 1.0 / 50.0, 0.0, 0.7f);
    buffer->rightData = buffer->leftData;
    presenter.process();
    ASSERT_TRUE(presenter.getCorrelation().has_value());
    EXPECT_NEAR(*presenter.getCorrelation(), 1.0f, 1e-3f);

    for (auto& sample : buffer->rightData)
        sample = -sample;
    presenter.process();
    ASSERT_TRUE(presenter.getCorrelation().has_value());
    EXPECT_NEAR(*presenter.getCorrelation(), -1.0f, 1e-3f);
}

TEST_F(WaveformPresenterGoniometerTest, QuarterPeriodOffsetReadsAsUncorrelated)
{
    // L and R 90 degrees apart (a circle on the goniometer) share no linear relation.
    buffer->leftData = sine(4096, 1.0 / 64.0, 0.0, 0.7f);
    buffer->rightData = sine(4096, 1.0 / 64.0, 0.25, 0.7f);
    presenter.process();
    ASSERT_TRUE(presenter.getCorrelation().has_value());
    EXPECT_NEAR(*presenter.getCorrelation(), 0.0f, 0.02f);
}

TEST_F(WaveformPresenterGoniometerTest, PeakCoversBothChannelsSoAutoScaleFitsTheWholeImage)
{
    buffer->leftData.assign(4096, 0.1f);
    buffer->rightData = sine(4096, 1.0 / 40.0, 0.0, 0.6f);
    presenter.process();
    EXPECT_NEAR(presenter.getPeakLevel(), 0.6f, 0.01f) << "the right channel is the loud one";
}

TEST_F(WaveformPresenterGoniometerTest, SilenceHasNoCorrelationReading)
{
    buffer->leftData.assign(4096, 0.0f);
    buffer->rightData.assign(4096, 0.0f);
    presenter.process();
    EXPECT_FALSE(presenter.getCorrelation().has_value());
}

TEST_F(WaveformPresenterGoniometerTest, OtherModesDoNotReportCorrelation)
{
    buffer->leftData = sine(4096, 1.0 / 50.0, 0.0, 0.7f);
    buffer->rightData = buffer->leftData;
    presenter.process();
    ASSERT_TRUE(presenter.getCorrelation().has_value());

    presenter.setProcessingMode(ProcessingMode::FullStereo);
    presenter.process();
    EXPECT_FALSE(presenter.getCorrelation().has_value());
}

TEST_F(WaveformPresenterGoniometerTest, MonoSourcePlotsAsAVerticalLine)
{
    buffer->leftData = sine(4096, 1.0 / 50.0, 0.0, 0.7f);
    buffer->rightData.assign(4096, 0.3f); // Stale audio from an earlier stereo layout
    buffer->metadata.numChannels = 1;     // The source is mono now
    presenter.process();

    const auto& left = presenter.getDisplayBuffer1();
    const auto& right = presenter.getDisplayBuffer2();
    ASSERT_FALSE(left.empty());
    ASSERT_EQ(right.size(), left.size());
    for (size_t i = 0; i < left.size(); ++i)
        ASSERT_FLOAT_EQ(toStereoField(left[i], right[i]).side, 0.0f);
}
