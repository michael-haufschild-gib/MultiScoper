/*
    MultiScoper - Goniometer screen geometry tests
*/

#include "rendering/GoniometerGeometry.h"

#include <cmath>
#include <gtest/gtest.h>
#include <vector>

using namespace multiscoper;

namespace
{
const juce::Rectangle<float> kBounds{100.0f, 50.0f, 400.0f, 200.0f}; // Wide pane: height limits the circle
} // namespace

TEST(GoniometerGeometryTest, FrameIsACentredCircleThatFitsTheShortSide)
{
    const auto frame = goniometerFrameFor(kBounds);
    EXPECT_EQ(frame.centre, kBounds.getCentre());
    EXPECT_GT(frame.radius, 0.0f);
    EXPECT_LE(frame.radius * 2.0f, kBounds.getHeight());
    EXPECT_GT(frame.radius * 2.0f, kBounds.getHeight() * 0.8f);
}

TEST(GoniometerGeometryTest, FullScaleMonoReachesTheTopAndPolarityFlipLiesFlat)
{
    const auto frame = goniometerFrameFor(kBounds);

    const auto mono = goniometerPoint(frame, 1.0f, 1.0f, 1.0f);
    EXPECT_FLOAT_EQ(mono.x, frame.centre.x);
    EXPECT_FLOAT_EQ(mono.y, frame.centre.y - frame.radius);

    const auto flipped = goniometerPoint(frame, -1.0f, 1.0f, 1.0f);
    EXPECT_FLOAT_EQ(flipped.y, frame.centre.y);
    EXPECT_FLOAT_EQ(flipped.x, frame.centre.x + frame.radius) << "positive right channel leans right";
}

TEST(GoniometerGeometryTest, LeftOnlySignalTracesTheUpperLeftDiagonal)
{
    const auto frame = goniometerFrameFor(kBounds);
    const auto p = goniometerPoint(frame, 0.8f, 0.0f, 1.0f);
    EXPECT_LT(p.x, frame.centre.x);
    EXPECT_LT(p.y, frame.centre.y);
    EXPECT_NEAR(frame.centre.x - p.x, frame.centre.y - p.y, 1e-4f) << "45 degrees";
}

TEST(GoniometerGeometryTest, GainScalesAndOverloadsStayInsideTheFrame)
{
    const auto frame = goniometerFrameFor(kBounds);
    const auto quiet = goniometerPoint(frame, 0.25f, 0.25f, 2.0f);
    EXPECT_FLOAT_EQ(quiet.y, frame.centre.y - (0.5f * frame.radius));

    const auto overload = goniometerPoint(frame, 4.0f, 4.0f, 1.0f);
    EXPECT_FLOAT_EQ(overload.y, frame.centre.y - frame.radius);
}

TEST(GoniometerGeometryTest, TraceHasOnePointPerPairOfTheShorterChannel)
{
    const std::vector<float> left{0.1f, 0.2f, 0.3f};
    const std::vector<float> right{0.1f, 0.2f};
    std::vector<juce::Point<float>> trace;
    buildGoniometerTrace(trace, left, right, kBounds, 1.0f);
    ASSERT_EQ(trace.size(), 2u);
    EXPECT_EQ(trace[1], goniometerPoint(goniometerFrameFor(kBounds), 0.2f, 0.2f, 1.0f));
}

TEST(GoniometerGeometryTest, AxesAndCircleSitOnTheFrame)
{
    const auto frame = goniometerFrameFor(kBounds);
    for (const auto& line : goniometerAxes(frame))
    {
        EXPECT_NEAR(line.from.getDistanceFrom(frame.centre), frame.radius, 1e-3f);
        EXPECT_NEAR(line.to.getDistanceFrom(frame.centre), frame.radius, 1e-3f);
    }

    const auto circle = goniometerCircle(frame, 32);
    ASSERT_EQ(circle.size(), 33u);
    EXPECT_NEAR(circle.front().getDistanceFrom(circle.back()), 0.0f, 1e-3f) << "closed";
    for (const auto& p : circle)
        EXPECT_NEAR(p.getDistanceFrom(frame.centre), frame.radius, 1e-3f);
}
