/*
    MultiScoper - Colour space contract of the OpenGL pipeline

    Bugs caught:
    - A theme colour handed to the linear pipeline without decoding (clear colour,
      vignette): GPU mode shows the background brighter/washed out vs software.
    - Decode exponent drifting from the blit's encode (1/2.2): even untouched
      colours shift on the way through the GPU.
*/

#include "rendering/ColorSpace.h"

#include <cmath>
#include <gtest/gtest.h>

namespace multiscoper
{
namespace
{

float encode(float linear) { return std::pow(linear, 1.0f / kDisplayGamma); }

} // namespace

TEST(ColorSpace, DecodesThemeColoursSoTheBlitEncodeRestoresThemExactly)
{
    // Theme pane background of "Dark Professional": what the software renderer paints.
    const juce::Colour pane(0xFF0F131A);
    const auto linear = toLinear(pane);

    // Dark sRGB values are far darker in linear light; an undecoded clear (0.059)
    // is what made the GPU background read ~#454D5A.
    EXPECT_LT(linear.red, 0.003f);
    EXPECT_NEAR(std::round(encode(linear.red) * 255.0f), 0x0F, 0.0f);
    EXPECT_NEAR(std::round(encode(linear.green) * 255.0f), 0x13, 0.0f);
    EXPECT_NEAR(std::round(encode(linear.blue) * 255.0f), 0x1A, 0.0f);
}

TEST(ColorSpace, KeepsBlackWhiteAndAlphaFixed)
{
    const auto white = toLinear(juce::Colours::white);
    EXPECT_FLOAT_EQ(white.red, 1.0f);
    EXPECT_FLOAT_EQ(white.green, 1.0f);
    EXPECT_FLOAT_EQ(white.blue, 1.0f);

    const auto black = toLinear(juce::Colours::black);
    EXPECT_FLOAT_EQ(black.red, 0.0f);

    // Alpha is coverage, not light: it must not be gamma-decoded.
    const auto translucent = toLinear(juce::Colour(0x80FF0000));
    EXPECT_NEAR(translucent.alpha, 128.0f / 255.0f, 1e-6f);
    EXPECT_FLOAT_EQ(translucent.red, 1.0f);
    EXPECT_FLOAT_EQ(translucent.green, 0.0f);
}

TEST(ColorSpace, EveryEightBitLevelRoundTrips)
{
    for (int level = 0; level < 256; ++level)
    {
        const auto v = static_cast<juce::uint8>(level);
        const auto linear = toLinear(juce::Colour(v, v, v));
        EXPECT_EQ(static_cast<int>(std::lround(encode(linear.green) * 255.0f)), level) << "level " << level;
    }
}

} // namespace multiscoper
