/*
    MultiScoper - Goniometer drawing tests (software render path)

    Paints a WaveformComponent in Goniometer mode into an image and checks where the
    trace and the correlation meter land, so both orientation and meter colour are
    verified as a user sees them.
*/

#include "ui/controllers/FramePacer.h"
#include "ui/panels/WaveformComponent.h"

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
constexpr int kWidth = 300;
constexpr int kHeight = 200;
constexpr int kCentreX = kWidth / 2;
constexpr int kCentreY = kHeight / 2;
const juce::Colour kTraceColour{0xFF0000FF};

std::vector<float> sine(int count, float amplitude)
{
    std::vector<float> out(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i)
        out[static_cast<size_t>(i)] =
            amplitude * std::sin(2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / 64.0f);
    return out;
}

bool isTracePixel(juce::Colour c) { return c.getBlue() > 180 && c.getRed() < 90 && c.getGreen() < 90; }
} // namespace

class WaveformComponentGoniometerTest : public ::testing::Test
{
protected:
    MockThemeService theme;
    ShaderRegistry shaders;
    FramePacer pacer;
    std::shared_ptr<MockCaptureBuffer> buffer = std::make_shared<MockCaptureBuffer>();
    WaveformComponent waveform{theme, shaders, pacer};

    void SetUp() override
    {
        waveform.setCaptureBuffer(buffer);
        waveform.setProcessingMode(ProcessingMode::Goniometer);
        waveform.setAutoScale(false);
        waveform.setColour(kTraceColour);
        waveform.setDisplaySamples(2048);
        waveform.setSize(kWidth, kHeight);
    }

    juce::Image paintFrame(const std::vector<float>& left, const std::vector<float>& right)
    {
        buffer->leftData = left;
        buffer->rightData = right;
        waveform.forceUpdateWaveformData();

        juce::Image image(juce::Image::ARGB, kWidth, kHeight, true);
        juce::Graphics g(image);
        waveform.paintEntireComponent(g, false);
        return image;
    }

    /// Trace pixels for which predicate(x, y) holds.
    static int countTracePixels(const juce::Image& image, const std::function<bool(int, int)>& where)
    {
        int count = 0;
        for (int y = 0; y < image.getHeight(); ++y)
            for (int x = 0; x < image.getWidth(); ++x)
                if (where(x, y) && isTracePixel(image.getPixelAt(x, y)))
                    ++count;
        return count;
    }
};

TEST_F(WaveformComponentGoniometerTest, MonoSignalDrawsAVerticalLineThroughTheCentre)
{
    const auto signal = sine(2048, 0.8f);
    const auto image = paintFrame(signal, signal);

    ASSERT_TRUE(waveform.hasWaveformData());
    EXPECT_GT(countTracePixels(image, [](int x, int) { return std::abs(x - kCentreX) <= 2; }), 50);
    EXPECT_EQ(countTracePixels(image, [](int x, int) { return std::abs(x - kCentreX) > 4; }), 0)
        << "identical channels must not lean left or right";
}

TEST_F(WaveformComponentGoniometerTest, PolarityFlipDrawsAHorizontalLine)
{
    const auto left = sine(2048, 0.8f);
    auto right = left;
    for (auto& s : right)
        s = -s;
    const auto image = paintFrame(left, right);

    EXPECT_GT(countTracePixels(image, [](int, int y) { return std::abs(y - kCentreY) <= 2; }), 50);
    EXPECT_EQ(countTracePixels(image, [](int, int y) { return std::abs(y - kCentreY) > 4; }), 0);
}

TEST_F(WaveformComponentGoniometerTest, CorrelationMeterShowsPhaseProblemsInTheErrorColour)
{
    const auto& colours = theme.getCurrentTheme();
    const auto meterHasColour = [](const juce::Image& image, juce::Colour wanted) {
        for (int y = kHeight - 30; y < kHeight; ++y)
            for (int x = 0; x < kWidth; ++x)
                if (image.getPixelAt(x, y) == wanted)
                    return true;
        return false;
    };

    const auto signal = sine(2048, 0.8f);
    const auto mono = paintFrame(signal, signal);
    ASSERT_TRUE(waveform.getCorrelation().has_value());
    EXPECT_NEAR(*waveform.getCorrelation(), 1.0f, 1e-3f);
    EXPECT_TRUE(meterHasColour(mono, colours.statusActive));
    EXPECT_FALSE(meterHasColour(mono, colours.statusError));

    auto flipped = signal;
    for (auto& s : flipped)
        s = -s;
    const auto antiPhase = paintFrame(signal, flipped);
    EXPECT_NEAR(*waveform.getCorrelation(), -1.0f, 1e-3f);
    EXPECT_TRUE(meterHasColour(antiPhase, colours.statusError));
}

TEST_F(WaveformComponentGoniometerTest, SilenceHidesTheMeterAndShowsNoSignal)
{
    const std::vector<float> silence(2048, 0.0f);
    const auto image = paintFrame(silence, silence);

    EXPECT_FALSE(waveform.getCorrelation().has_value());
    const auto& colours = theme.getCurrentTheme();
    for (int y = kHeight - 30; y < kHeight; ++y)
        for (int x = 0; x < kWidth; ++x)
        {
            const auto c = image.getPixelAt(x, y);
            ASSERT_NE(c, colours.statusActive);
            ASSERT_NE(c, colours.statusError);
        }
}
