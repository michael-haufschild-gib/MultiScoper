/*
    MultiScoper - Spring wall-clock advance tests
    Animations advance by elapsed time, so a transition lasts as long when the
    UI thread delivers frames late as it does at 60 fps, and time spent at rest
    never makes the next motion jump.
*/

#include "ui/components/SpringAnimation.h"

#include <cmath>
#include <gtest/gtest.h>
#include <utility>
#include <vector>

using namespace multiscoper;

namespace
{
constexpr double FRAME_60_MS = 1000.0 / 60.0;

/// Starts a 0 → 1 motion at t = 0 and advances every frameMs; returns the position once untilMs has elapsed.
float positionAt(SpringAnimation spring, double frameMs, double untilMs)
{
    spring.setTarget(1.0f, 0.0f);
    spring.advance(0.0);
    for (int frame = 1; static_cast<double>(frame) * frameMs <= untilMs + 1e-6; ++frame)
        spring.advance(static_cast<double>(frame) * frameMs);
    return spring.position;
}

/// Wall-clock milliseconds a 0 → 1 motion needs to settle when advanced every frameMs.
double settleTimeMs(SpringAnimation spring, double frameMs)
{
    spring.setTarget(1.0f, 0.0f);
    spring.advance(0.0);
    double now = 0.0;
    while (!spring.isSettled() && now < 10000.0)
    {
        now += frameMs;
        spring.advance(now);
    }
    return now;
}

/// The position after a fresh 0 → 1 motion integrates the given number of nominal frames.
float positionAfterNominalFrames(SpringAnimation spring, int frames)
{
    spring.setTarget(1.0f, 0.0f);
    for (int i = 0; i < frames; ++i)
        spring.update(SpringAnimation::NOMINAL_FRAME_SECONDS);
    return spring.position;
}

std::vector<std::pair<const char*, SpringAnimation>> presets()
{
    return {{"popup", SpringPresets::springPopup()},
            {"switch", SpringPresets::springSwitch()},
            {"medium ease-out", SpringPresets::medium()},
            {"slow ease-out", SpringPresets::slow()}};
}
} // namespace

TEST(SpringWallClock, AMotionReachesTheSamePointAtTheSameTimeAtFifteenFramesPerSecond)
{
    for (const auto& [name, spring] : presets())
    {
        // 15 fps is what a 56 ms software frame gives; 4 frames of 60 fps per tick.
        float const at60 = positionAt(spring, FRAME_60_MS, 200.0);
        float const at15 = positionAt(spring, 4.0 * FRAME_60_MS, 200.0);
        EXPECT_NEAR(at15, at60, 1e-4f) << name;
        EXPECT_GT(at60, 0.5f) << name << ": 200 ms in, the motion is well under way";
    }
}

TEST(SpringWallClock, AMotionSettlesWithinOneLateFrameOfItsSixtyFramesPerSecondDuration)
{
    for (const auto& [name, spring] : presets())
    {
        double const at60 = settleTimeMs(spring, FRAME_60_MS);
        double const at20 = settleTimeMs(spring, 50.0);
        EXPECT_LT(at60, 1500.0) << name;
        EXPECT_NEAR(at20, at60, 50.0) << name;
    }
}

TEST(SpringWallClock, TheFirstFrameAfterRestIsOneFrameHoweverLongTheIdleGap)
{
    auto spring = SpringPresets::springPopup();
    spring.advance(0.0); // at rest at 0
    spring.setTarget(1.0f);
    spring.advance(5000.0); // five seconds later the popup opens

    EXPECT_FLOAT_EQ(spring.position, positionAfterNominalFrames(SpringPresets::springPopup(), 1));
}

TEST(SpringWallClock, APositionWrittenByHandRestartsTheMotion)
{
    auto spring = SpringPresets::springPopup();
    spring.setTarget(1.0f, 0.0f);
    spring.advance(0.0);
    spring.advance(FRAME_60_MS); // moving

    // Snapped back without animating (as MultiScoperModal::hideImmediate does), then reopened later.
    spring.position = 0.0f;
    spring.velocity = 0.0f;
    spring.advance(200.0);

    EXPECT_FLOAT_EQ(spring.position, positionAfterNominalFrames(SpringPresets::springPopup(), 1));
}

TEST(SpringWallClock, ALongStallContinuesTheMotionInsteadOfFinishingIt)
{
    auto spring = SpringPresets::slow();
    spring.setTarget(1.0f, 0.0f);
    spring.advance(0.0);
    spring.advance(2000.0); // the UI thread froze for two seconds

    auto const stallFrames =
        static_cast<int>(std::lround(SpringAnimation::MAX_ADVANCE_SECONDS / SpringAnimation::NOMINAL_FRAME_SECONDS));
    EXPECT_NEAR(spring.position, positionAfterNominalFrames(SpringPresets::slow(), 1 + stallFrames), 1e-4f);
    EXPECT_LT(spring.position, 0.99f);
}

TEST(SpringWallClock, RetargetingMidMotionKeepsCountingRealTime)
{
    auto spring = SpringPresets::springSwitch();
    spring.setTarget(1.0f, 0.0f);
    spring.advance(0.0);
    spring.advance(4.0 * FRAME_60_MS);
    spring.setTarget(0.0f); // toggled back before the thumb arrived
    spring.advance(8.0 * FRAME_60_MS);

    SpringAnimation reference = SpringPresets::springSwitch();
    reference.setTarget(1.0f, 0.0f);
    for (int i = 0; i < 5; ++i)
        reference.update(SpringAnimation::NOMINAL_FRAME_SECONDS);
    reference.setTarget(0.0f);
    for (int i = 0; i < 4; ++i)
        reference.update(SpringAnimation::NOMINAL_FRAME_SECONDS);

    EXPECT_NEAR(spring.position, reference.position, 1e-4f);
    EXPECT_NEAR(spring.velocity, reference.velocity, 1e-3f);
}
