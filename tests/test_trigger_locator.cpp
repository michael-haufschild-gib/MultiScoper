/*
    MultiScoper - Trigger Locator Tests
    Edge-trigger search and sub-sample alignment used to pin periodic
    waveforms in place across display frames.
*/

#include "core/dsp/TriggerLocator.h"

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <vector>

using namespace multiscoper;

namespace
{

constexpr double kSampleRate = 48000.0;

std::vector<float> makeSine(double frequency, int numSamples, double phaseOffsetSamples = 0.0, float amplitude = 0.8f)
{
    std::vector<float> out(static_cast<size_t>(numSamples));
    for (int i = 0; i < numSamples; ++i)
    {
        const double t = (static_cast<double>(i) + phaseOffsetSamples) / kSampleRate;
        out[static_cast<size_t>(i)] = amplitude * static_cast<float>(std::sin(2.0 * std::numbers::pi * frequency * t));
    }
    return out;
}

DisplayTriggerSettings risingAt(float level, float hysteresis = 0.01f)
{
    return {.enabled = true, .edge = TriggerEdge::Rising, .level = level, .hysteresis = hysteresis};
}

std::vector<float> triggeredWindow(const std::vector<float>& capture, int window, const DisplayTriggerSettings& s)
{
    auto point = findLatestTrigger(capture, window, s);
    if (!point.has_value())
        return {};
    std::vector<float> out(static_cast<size_t>(window));
    copyFromTrigger(capture, *point, out);
    return out;
}

float maxAbsDiff(const std::vector<float>& a, const std::vector<float>& b)
{
    float worst = 0.0f;
    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i)
        worst = std::max(worst, std::abs(a[i] - b[i]));
    return worst;
}

} // namespace

// The user-visible promise: frames captured at arbitrary moments show the same
// picture once triggered, while the untriggered "latest N samples" view drifts.
TEST(TriggerLocatorTest, TriggeredFramesOfPeriodicSignalLineUpAcrossCaptureTimes)
{
    constexpr int kWindow = 512;
    constexpr int kCapture = 2048;
    const auto settings = risingAt(0.0f);

    // 437 Hz has a non-integer period (~109.8 samples at 48 kHz). Frame B is captured
    // about half a period later than A, frame C about a quarter period later.
    const auto frameA = makeSine(437.0, kCapture, 0.0);
    const auto frameB = makeSine(437.0, kCapture, 55.3);
    const auto frameC = makeSine(437.0, kCapture, 1017.2);

    const auto shownA = triggeredWindow(frameA, kWindow, settings);
    const auto shownB = triggeredWindow(frameB, kWindow, settings);
    const auto shownC = triggeredWindow(frameC, kWindow, settings);
    ASSERT_EQ(shownA.size(), static_cast<size_t>(kWindow));
    ASSERT_EQ(shownB.size(), static_cast<size_t>(kWindow));
    ASSERT_EQ(shownC.size(), static_cast<size_t>(kWindow));

    // Linear interpolation of a 437 Hz sine at 48 kHz is accurate to ~1e-3.
    EXPECT_LT(maxAbsDiff(shownA, shownB), 2e-3f);
    EXPECT_LT(maxAbsDiff(shownA, shownC), 2e-3f);

    // Control: the free-running tail of the same frames differs grossly.
    const std::vector<float> tailA(frameA.end() - kWindow, frameA.end());
    const std::vector<float> tailB(frameB.end() - kWindow, frameB.end());
    EXPECT_GT(maxAbsDiff(tailA, tailB), 0.5f);
}

TEST(TriggerLocatorTest, RisingTriggerStartsAtLevelAndClimbs)
{
    const auto capture = makeSine(220.0, 4096, 12.3);
    const auto shown = triggeredWindow(capture, 1024, risingAt(0.25f));
    ASSERT_EQ(shown.size(), 1024u);

    EXPECT_NEAR(shown[0], 0.25f, 2e-3f);
    EXPECT_GT(shown[8], shown[0]);
}

TEST(TriggerLocatorTest, FallingTriggerStartsAtLevelAndDescends)
{
    const auto capture = makeSine(220.0, 4096, 40.0);
    DisplayTriggerSettings const falling{
        .enabled = true, .edge = TriggerEdge::Falling, .level = -0.1f, .hysteresis = 0.01f};

    const auto shown = triggeredWindow(capture, 1024, falling);
    ASSERT_EQ(shown.size(), 1024u);

    EXPECT_NEAR(shown[0], -0.1f, 2e-3f);
    EXPECT_LT(shown[8], shown[0]);
}

TEST(TriggerLocatorTest, BothEdgesPicksWhicheverCrossingIsLatest)
{
    // Rising crossing at 1->2, falling crossing at 5->6; window of 2 leaves room for both.
    const std::vector<float> samples{-1.0f, -0.5f, 0.5f, 1.0f, 1.0f, 0.5f, -0.5f, -1.0f, -1.0f, -1.0f};
    DisplayTriggerSettings const both{.enabled = true, .edge = TriggerEdge::Both, .level = 0.0f, .hysteresis = 0.1f};

    auto point = findLatestTrigger(samples, 2, both);
    ASSERT_TRUE(point.has_value());
    EXPECT_EQ(point->index, 5);
    EXPECT_NEAR(point->fraction, 0.5f, 1e-6f);

    auto risingOnly = findLatestTrigger(samples, 2, risingAt(0.0f, 0.1f));
    ASSERT_TRUE(risingOnly.has_value());
    EXPECT_EQ(risingOnly->index, 1);
}

TEST(TriggerLocatorTest, SilenceDcAndOutOfRangeLevelsDoNotTrigger)
{
    const std::vector<float> silence(2048, 0.0f);
    const std::vector<float> dc(2048, 0.4f);
    const auto quiet = makeSine(100.0, 2048, 0.0, 0.2f);

    EXPECT_FALSE(findLatestTrigger(silence, 256, risingAt(0.0f)).has_value());
    EXPECT_FALSE(findLatestTrigger(dc, 256, risingAt(0.0f)).has_value());
    EXPECT_FALSE(findLatestTrigger(quiet, 256, risingAt(0.5f)).has_value());
}

TEST(TriggerLocatorTest, HysteresisIgnoresChatterAroundTheLevel)
{
    // Clean rise from -1 into a noisy plateau that chatters across zero, then up to +1.
    std::vector<float> samples{-1.0f, -1.0f, -0.5f};
    const size_t firstCrossingIndex = samples.size() - 1; // -0.5 -> +0.004
    for (int i = 0; i < 40; ++i)
        samples.push_back((i % 2 == 0) ? 0.004f : -0.004f);
    for (int i = 0; i < 10; ++i)
        samples.push_back(1.0f);
    samples.insert(samples.end(), 64, 1.0f);

    auto withHysteresis = findLatestTrigger(samples, 32, risingAt(0.0f, 0.05f));
    ASSERT_TRUE(withHysteresis.has_value());
    EXPECT_EQ(static_cast<size_t>(withHysteresis->index), firstCrossingIndex);

    auto noHysteresis = findLatestTrigger(samples, 32, risingAt(0.0f, 0.0f));
    ASSERT_TRUE(noHysteresis.has_value());
    EXPECT_GT(static_cast<size_t>(noHysteresis->index), firstCrossingIndex + 30);
}

TEST(TriggerLocatorTest, CrossingWithoutAFullWindowAfterItIsSkipped)
{
    // Rising crossings at 1->2 and 7->8; only the first has 4 samples (+1 for interpolation) after it.
    const std::vector<float> samples{-1.0f, -0.5f, 0.5f, 1.0f, 0.2f, -0.6f, -1.0f, -0.4f, 0.6f, 1.0f};

    auto point = findLatestTrigger(samples, 4, risingAt(0.0f, 0.1f));
    ASSERT_TRUE(point.has_value());
    EXPECT_EQ(point->index, 1);

    EXPECT_FALSE(findLatestTrigger(samples, static_cast<int>(samples.size()), risingAt(0.0f)).has_value());
    EXPECT_FALSE(findLatestTrigger(samples, 0, risingAt(0.0f)).has_value());
}

TEST(TriggerLocatorTest, CopyFromTriggerInterpolatesBetweenSamples)
{
    std::vector<float> ramp(16);
    for (size_t i = 0; i < ramp.size(); ++i)
        ramp[i] = static_cast<float>(i);

    std::vector<float> out(5);
    copyFromTrigger(ramp, TriggerPoint{.index = 3, .fraction = 0.25f}, out);

    for (size_t k = 0; k < out.size(); ++k)
        EXPECT_FLOAT_EQ(out[k], 3.25f + static_cast<float>(k));
}
