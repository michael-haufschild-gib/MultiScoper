/*
    MultiScoper - Stereo field (goniometer) math tests
*/

#include "core/dsp/StereoField.h"

#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <vector>

using namespace multiscoper;

namespace
{
void expectPoint(StereoFieldPoint point, float side, float mid)
{
    EXPECT_FLOAT_EQ(point.side, side);
    EXPECT_FLOAT_EQ(point.mid, mid);
}
} // namespace

TEST(StereoFieldTest, MonoIsVerticalAndOutOfPhaseIsHorizontal)
{
    expectPoint(toStereoField(0.8f, 0.8f), 0.0f, 0.8f);
    expectPoint(toStereoField(-0.5f, -0.5f), 0.0f, -0.5f);
    expectPoint(toStereoField(0.6f, -0.6f), -0.6f, 0.0f);
}

TEST(StereoFieldTest, LeftOnlyLeansUpperLeftAndRightOnlyUpperRight)
{
    const auto left = toStereoField(1.0f, 0.0f);
    EXPECT_LT(left.side, 0.0f);
    EXPECT_GT(left.mid, 0.0f);
    EXPECT_FLOAT_EQ(std::abs(left.side), left.mid) << "left-only lies on the 45 degree L axis";

    const auto right = toStereoField(0.0f, 1.0f);
    EXPECT_GT(right.side, 0.0f);
    EXPECT_FLOAT_EQ(right.side, right.mid) << "right-only lies on the 45 degree R axis";
}

TEST(StereoFieldTest, DecimationKeepsEveryOutputPairFromOneInputIndex)
{
    // R is a fixed function of L for every input index; any cross-index pairing breaks it.
    constexpr std::size_t count = 10000;
    std::vector<float> left(count);
    std::vector<float> right(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto phase = static_cast<float>(i) * 0.0137f;
        left[i] = std::sin(phase);
        right[i] = 0.5f * std::sin(phase) + 0.25f;
    }

    std::vector<float> outLeft;
    std::vector<float> outRight;
    decimateStereoPairs(left, right, 512, outLeft, outRight);

    ASSERT_EQ(outLeft.size(), 512u);
    ASSERT_EQ(outRight.size(), 512u);
    for (std::size_t i = 0; i < outLeft.size(); ++i)
        EXPECT_NEAR(outRight[i], (0.5f * outLeft[i]) + 0.25f, 1e-6f) << "pair " << i;
}

TEST(StereoFieldTest, DecimationKeepsTheLoudestPairOfEachBucket)
{
    std::vector<float> left(100, 0.1f);
    std::vector<float> right(100, 0.1f);
    left[37] = 0.9f;
    right[37] = -0.7f;

    std::vector<float> outLeft;
    std::vector<float> outRight;
    decimateStereoPairs(left, right, 10, outLeft, outRight);

    ASSERT_EQ(outLeft.size(), 10u);
    EXPECT_FLOAT_EQ(outLeft[3], 0.9f) << "bucket 3 covers indices 30..39";
    EXPECT_FLOAT_EQ(outRight[3], -0.7f);
    EXPECT_FLOAT_EQ(outLeft[2], 0.1f);
}

TEST(StereoFieldTest, ShortInputIsCopiedAndMismatchedLengthsUseTheShorter)
{
    const std::vector<float> left{0.1f, 0.2f, 0.3f, 0.4f};
    const std::vector<float> right{-0.1f, -0.2f, -0.3f};

    std::vector<float> outLeft;
    std::vector<float> outRight;
    decimateStereoPairs(left, right, 64, outLeft, outRight);

    EXPECT_EQ(outLeft, (std::vector<float>{0.1f, 0.2f, 0.3f}));
    EXPECT_EQ(outRight, (std::vector<float>{-0.1f, -0.2f, -0.3f}));

    decimateStereoPairs({}, right, 64, outLeft, outRight);
    EXPECT_TRUE(outLeft.empty());
    EXPECT_TRUE(outRight.empty());
}
