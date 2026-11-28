/*
    MultiScoper - Frame presentation: a view redraws only when what it shows changed

    Bug caught: every waveform repainted on every display refresh whether or not its
    frame had changed, and in GPU mode each of those repaints also made the GL context
    redraw the whole scene, so an idle editor with three silent traces kept most of a
    CPU core busy. These tests pin down what counts as a new frame.
*/

#include "ui/controllers/FramePacer.h"
#include "ui/panels/WaveformComponent.h"
#include "ui/panels/WaveformPresenter.h"

#include "MultiScoperTestFixtures.h"
#include "helpers/MockCaptureBuffer.h"
#include "rendering/ShaderRegistry.h"

#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <vector>

using namespace multiscoper;
using multiscoper::test::MockCaptureBuffer;
using multiscoper::test::MockThemeService;

namespace
{
constexpr int kBufferSamples = 2048;

std::vector<float> sine(float amplitude)
{
    std::vector<float> out(static_cast<size_t>(kBufferSamples));
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = amplitude * std::sin(2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / 64.0f);
    return out;
}

void fill(MockCaptureBuffer& buffer, float amplitude)
{
    buffer.leftData = sine(amplitude);
    buffer.rightData = sine(amplitude * 0.5f);
}
} // namespace

class PresenterFrameRevisionTest : public ::testing::Test
{
protected:
    WaveformPresenter presenter;
    std::shared_ptr<MockCaptureBuffer> buffer = std::make_shared<MockCaptureBuffer>();

    void SetUp() override
    {
        fill(*buffer, 0.5f);
        buffer->metadata.numSamples = 512;
        presenter.setCaptureBuffer(buffer);
        presenter.setDisplaySamples(1024);
        presenter.setDisplayWidth(100);
        presenter.setAutoScale(false);
    }
};

TEST_F(PresenterFrameRevisionTest, RepeatedInputIsNotANewFrame)
{
    presenter.process();
    const auto first = presenter.getFrameRevision();
    EXPECT_GT(first, 0u) << "the first audio is a new frame";

    for (int i = 0; i < 5; ++i)
        presenter.process();

    EXPECT_EQ(presenter.getFrameRevision(), first) << "a stopped host or silence repeats the same frame";
}

TEST_F(PresenterFrameRevisionTest, NewAudioIsANewFrame)
{
    presenter.process();
    const auto before = presenter.getFrameRevision();

    fill(*buffer, 0.25f);
    presenter.process();

    EXPECT_GT(presenter.getFrameRevision(), before);
}

TEST_F(PresenterFrameRevisionTest, SettingsThatChangeTheTraceMakeANewFrame)
{
    presenter.process();
    auto revision = presenter.getFrameRevision();

    presenter.setGainDb(6.0f);
    presenter.process();
    EXPECT_GT(presenter.getFrameRevision(), revision) << "display gain";

    revision = presenter.getFrameRevision();
    presenter.setProcessingMode(ProcessingMode::Mono);
    presenter.process();
    EXPECT_GT(presenter.getFrameRevision(), revision) << "processing mode";
}

TEST_F(PresenterFrameRevisionTest, AnAutoScaleGlideIsMotionUntilItSettles)
{
    presenter.setAutoScale(true);
    auto revision = presenter.getFrameRevision();
    int newFrames = 0;
    for (int i = 0; i < 1000; ++i)
    {
        presenter.process();
        if (presenter.getFrameRevision() != revision)
            ++newFrames;
        revision = presenter.getFrameRevision();
    }
    EXPECT_GT(newFrames, 10) << "the trace grows on screen while the scale glides";

    for (int i = 0; i < 10; ++i)
        presenter.process();
    EXPECT_EQ(presenter.getFrameRevision(), revision) << "a settled scale on steady input stops producing frames";
}

class WaveformFrameTest : public ::testing::Test
{
protected:
    MockThemeService theme;
    ShaderRegistry shaders;
    FramePacer pacer;
    std::shared_ptr<MockCaptureBuffer> buffer = std::make_shared<MockCaptureBuffer>();
    WaveformComponent waveform{theme, shaders, pacer};

    void SetUp() override
    {
        fill(*buffer, 0.5f);
        waveform.setCaptureBuffer(buffer);
        waveform.setAutoScale(false);
        waveform.setDisplaySamples(1024);
        waveform.setSize(300, 200);
        waveform.setVisible(true);
        ASSERT_TRUE(waveform.advanceFrame()) << "the first tick presents";
    }
};

TEST_F(WaveformFrameTest, AnUnchangedSignalPresentsNothingNew)
{
    for (int tick = 0; tick < 5; ++tick)
        EXPECT_FALSE(waveform.advanceFrame()) << "tick " << tick;
}

TEST_F(WaveformFrameTest, NewAudioPresentsOneFrame)
{
    fill(*buffer, 0.25f);

    EXPECT_TRUE(waveform.advanceFrame());
    EXPECT_NEAR(waveform.getPeakLevel(), 0.25f, 0.01f);
    EXPECT_FALSE(waveform.advanceFrame());
}

TEST_F(WaveformFrameTest, ASettingChangePresentsAFrameWithoutNewAudio)
{
    waveform.setColour(juce::Colours::orange);
    EXPECT_TRUE(waveform.advanceFrame()) << "colour";
    waveform.setColour(juce::Colours::orange);
    EXPECT_FALSE(waveform.advanceFrame()) << "setting the same colour again changes nothing";

    waveform.setLineWidth(3.0f);
    EXPECT_TRUE(waveform.advanceFrame()) << "line width";
    waveform.setVisualPresetId("neon");
    EXPECT_TRUE(waveform.advanceFrame()) << "visual preset";
    waveform.setHighlighted(true);
    EXPECT_TRUE(waveform.advanceFrame()) << "selection highlight";
    waveform.setSize(320, 180);
    EXPECT_TRUE(waveform.advanceFrame()) << "size";
}

TEST_F(WaveformFrameTest, ARequestedFramePresentsOnce)
{
    waveform.requestFrame();

    EXPECT_TRUE(waveform.advanceFrame());
    EXPECT_FALSE(waveform.advanceFrame());
}

TEST_F(WaveformFrameTest, AHiddenViewReportsTheHideOnceAndSkipsTheAudioWork)
{
    waveform.setVisible(false);
    EXPECT_TRUE(waveform.advanceFrame()) << "the GL scene has to learn the view is gone";

    fill(*buffer, 0.9f);
    EXPECT_FALSE(waveform.advanceFrame());
    EXPECT_NEAR(waveform.getPeakLevel(), 0.5f, 0.01f) << "a hidden view must not process audio";

    waveform.setVisible(true);
    EXPECT_TRUE(waveform.advanceFrame());
    EXPECT_NEAR(waveform.getPeakLevel(), 0.9f, 0.01f);
}

TEST_F(WaveformFrameTest, AHeldDisplayPresentsNothingNewUntilReleased)
{
    waveform.setHoldDisplay(true);
    fill(*buffer, 0.9f);
    EXPECT_FALSE(waveform.advanceFrame());

    waveform.setHoldDisplay(false);
    EXPECT_TRUE(waveform.advanceFrame());
}

TEST_F(WaveformFrameTest, AFrameProcessedForAReaderIsStillPresented)
{
    fill(*buffer, 0.25f);
    waveform.forceUpdateWaveformData();

    EXPECT_TRUE(waveform.advanceFrame()) << "a harness or test read must not swallow the redraw";
}

TEST_F(WaveformFrameTest, ASoftwareViewIsOpaqueAndAGpuViewIsNot)
{
    EXPECT_TRUE(waveform.isOpaque()) << "a software frame fills the view with the pane background";

    waveform.setGpuRenderingEnabled(true);
    EXPECT_FALSE(waveform.isOpaque()) << "a GPU view has to let the GL trace show through";
}

TEST_F(WaveformFrameTest, AScreenReaderHearsPeakAndRmsInDecibels)
{
    auto handler = waveform.createAccessibilityHandler();
    ASSERT_NE(handler, nullptr);

    // A 0.5 full-scale sine: peak -6.0 dB, RMS 0.5 / sqrt(2) = -9.0 dB
    EXPECT_EQ(handler->getDescription(), "Peak: -6.0 dB, RMS: -9.0 dB");

    waveform.setCaptureBuffer(nullptr);
    waveform.forceUpdateWaveformData();
    EXPECT_EQ(handler->getDescription(), "No Signal");
}
