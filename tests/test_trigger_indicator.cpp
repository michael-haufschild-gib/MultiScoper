/*
    MultiScoper - Trigger indicator tests

    Layout maths, plus WaveformComponent frames painted into an image and checked as a
    user sees them: the level marker where the trace draws that value, and the
    TRIG'D / AUTO badge in its state colour.
*/

#include "ui/controllers/FramePacer.h"
#include "ui/panels/TriggerIndicator.h"
#include "ui/panels/WaveformComponent.h"

#include "MultiScoperTestFixtures.h"
#include "helpers/MockCaptureBuffer.h"
#include "rendering/ShaderRegistry.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <gtest/gtest.h>
#include <map>
#include <numbers>
#include <vector>

using namespace multiscoper;
using multiscoper::test::MockCaptureBuffer;
using multiscoper::test::MockThemeService;

namespace
{
constexpr int kWidth = 300;
constexpr int kHeight = 200;
// 9 px antialiased caption text: its stems give a handful of pixels at least half covered
// by the ink; nothing else in these frames is drawn in the badge colours.
constexpr int kTextPixels = 5;
const juce::Rectangle<float> kArea{0.0f, 0.0f, static_cast<float>(kWidth), static_cast<float>(kHeight)};

std::vector<float> sine(int count, float amplitude)
{
    std::vector<float> out(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i)
        out[static_cast<size_t>(i)] =
            amplitude * std::sin(2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / 64.0f);
    return out;
}

/// Pixel within a small distance of a theme colour (antialiased edges blend away). Not
/// "near": <windows.h> defines near (and far) as empty macros.
auto nearColour(juce::Colour target)
{
    return [target](juce::Colour c) {
        return std::abs(c.getRed() - target.getRed()) <= 30 && std::abs(c.getGreen() - target.getGreen()) <= 30 &&
               std::abs(c.getBlue() - target.getBlue()) <= 30;
    };
}

/// The colour most of a region shows: a badge's own background (its text and border are thin)
juce::Colour dominantColour(const juce::Image& image, juce::Rectangle<int> region)
{
    std::map<juce::uint32, int> counts;
    for (int y = region.getY(); y < region.getBottom(); ++y)
        for (int x = region.getX(); x < region.getRight(); ++x)
            ++counts[image.getPixelAt(x, y).getARGB()];
    auto const most = std::ranges::max_element(counts, {}, [](const auto& entry) { return entry.second; });
    return juce::Colour(most->first);
}

/// Pixel drawn in ink over background with at least half coverage: it lies on the blend from
/// background to ink, at least halfway along. Exact ink pixels depend on the rasteriser (glyph
/// outlines drawn unhinted, as on Linux, rarely cover a pixel fully); half-covered stems do not.
std::function<bool(juce::Colour)> inkOver(juce::Colour background, juce::Colour ink)
{
    auto const rgb = [](juce::Colour c) { return std::array{c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue()}; };
    return [bg = rgb(background), in = rgb(ink), rgb](juce::Colour c) {
        auto const p = rgb(c);
        float along = 0.0f;
        float length = 0.0f;
        for (size_t k = 0; k < 3; ++k)
        {
            along += (p[k] - bg[k]) * (in[k] - bg[k]);
            length += (in[k] - bg[k]) * (in[k] - bg[k]);
        }
        float const coverage = along / length;
        float offLine = 0.0f;
        for (size_t k = 0; k < 3; ++k)
        {
            float const residual = p[k] - bg[k] - (coverage * (in[k] - bg[k]));
            offLine += residual * residual;
        }
        return coverage >= 0.5f && std::sqrt(offLine) <= 30.0f / 255.0f;
    };
}

int countPixels(const juce::Image& image, juce::Rectangle<int> region, const std::function<bool(juce::Colour)>& match)
{
    int count = 0;
    for (int y = region.getY(); y < region.getBottom(); ++y)
        for (int x = region.getX(); x < region.getRight(); ++x)
            if (match(image.getPixelAt(x, y)))
                ++count;
    return count;
}
} // namespace

TEST(TriggerIndicatorLayout, LevelSitsWhereTheTraceDrawsThatValue)
{
    const auto layout = layoutTriggerIndicator(kArea, 0.5f, 1.0f, false);
    EXPECT_EQ(layout.lanes, 1);
    EXPECT_FLOAT_EQ(layout.levelY[0], 50.0f) << "centre 100 - 0.5 * half-height 100";
    EXPECT_FLOAT_EQ(layoutTriggerIndicator(kArea, 0.25f, 2.0f, false).levelY[0], 50.0f) << "scale zooms like the trace";
    EXPECT_FLOAT_EQ(layoutTriggerIndicator(kArea, 0.0f, 3.0f, false).levelY[0], 100.0f);
}

TEST(TriggerIndicatorLayout, StereoMarksTheLevelInEachLane)
{
    const auto layout = layoutTriggerIndicator(kArea, 0.5f, 1.0f, true);
    ASSERT_EQ(layout.lanes, 2);
    EXPECT_FLOAT_EQ(layout.levelY[0], 25.0f);
    EXPECT_FLOAT_EQ(layout.levelY[1], 125.0f);
}

TEST(TriggerIndicatorLayout, OffScaleLevelStaysInsideItsLaneAndTheBadgeInsideThePlot)
{
    const auto layout = layoutTriggerIndicator(kArea, 1.0f, 4.0f, true);
    EXPECT_FLOAT_EQ(layout.levelY[0], 0.0f);
    EXPECT_FLOAT_EQ(layout.levelY[1], 100.0f);
    EXPECT_FLOAT_EQ(layoutTriggerIndicator(kArea, -1.0f, 4.0f, false).levelY[0], 200.0f);
    EXPECT_TRUE(kArea.contains(layout.badge));
}

class WaveformTriggerIndicatorTest : public ::testing::Test
{
protected:
    MockThemeService theme;
    ShaderRegistry shaders;
    FramePacer pacer;
    std::shared_ptr<MockCaptureBuffer> buffer = std::make_shared<MockCaptureBuffer>();
    WaveformComponent waveform{theme, shaders, pacer};
    juce::Rectangle<int> badge = layoutTriggerIndicator(kArea, 0.0f, 1.0f, false).badge.toNearestInt();
    std::function<bool(juce::Colour)> isActive =
        nearColour(theme.getCurrentTheme().controlActive); // TRIG'D, level marker

    void SetUp() override
    {
        waveform.setCaptureBuffer(buffer);
        waveform.setProcessingMode(ProcessingMode::Mono);
        waveform.setAutoScale(false);
        waveform.setShowGrid(false);
        waveform.setColour(juce::Colour(0xFF0000FF));
        waveform.setDisplaySamples(512);
        waveform.setSize(kWidth, kHeight);
    }

    /// Badge pixels inked in the given colour (inkOver the badge's own background)
    int badgeInk(const juce::Image& image, juce::Colour ink) const
    {
        return countPixels(image, badge, inkOver(dominantColour(image, badge), ink));
    }

    [[nodiscard]] juce::Colour active() const { return theme.getCurrentTheme().controlActive; }
    [[nodiscard]] juce::Colour warning() const { return theme.getCurrentTheme().statusWarning; }

    void trigger(bool enabled, float level)
    {
        DisplayTriggerSettings settings;
        settings.enabled = enabled;
        settings.edge = TriggerEdge::Rising;
        settings.level = level;
        waveform.setTrigger(settings);
    }

    juce::Image paintFrame(const std::vector<float>& signal)
    {
        buffer->leftData = signal;
        buffer->rightData = signal;
        waveform.forceUpdateWaveformData();
        juce::Image image(juce::Image::ARGB, kWidth, kHeight, true);
        juce::Graphics g(image);
        waveform.paintEntireComponent(g, false);
        return image;
    }
};

TEST_F(WaveformTriggerIndicatorTest, ATriggeredFrameShowsTrigdAndTheLevelWhereTheTraceCrossesIt)
{
    trigger(true, 0.25f);
    const auto image = paintFrame(sine(4096, 0.8f));

    ASSERT_TRUE(waveform.isFrameTriggered());
    EXPECT_GT(badgeInk(image, active()), kTextPixels) << "TRIG'D badge in the active colour";
    EXPECT_EQ(badgeInk(image, warning()), 0);
    // Level 0.25 at unit scale: 100 - 0.25 * 100 = 75 px
    EXPECT_TRUE(isActive(image.getPixelAt(1, 75))) << "edge marker at the level";
    EXPECT_FALSE(isActive(image.getPixelAt(1, 40))) << "and nowhere else on the edge";
}

TEST_F(WaveformTriggerIndicatorTest, AFrameWithoutACrossingShowsAuto)
{
    trigger(true, 0.25f);
    const auto image = paintFrame(std::vector<float>(4096, 0.1f)); // Never reaches the level

    ASSERT_FALSE(waveform.isFrameTriggered());
    EXPECT_GT(badgeInk(image, warning()), kTextPixels) << "AUTO badge in the warning colour";
    EXPECT_EQ(badgeInk(image, active()), 0);
}

TEST_F(WaveformTriggerIndicatorTest, NothingIsDrawnWithTheTriggerOffOrOnAGoniometer)
{
    trigger(false, 0.25f);
    EXPECT_EQ(countPixels(paintFrame(sine(4096, 0.8f)), {0, 0, kWidth, kHeight}, isActive), 0);

    trigger(true, 0.25f);
    waveform.setProcessingMode(ProcessingMode::Goniometer);
    const auto gonio = paintFrame(sine(4096, 0.8f));
    EXPECT_EQ(badgeInk(gonio, active()) + badgeInk(gonio, warning()), 0) << "an XY plot has no trigger";
}
