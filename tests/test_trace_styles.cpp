/*
    MultiScoper - Trace style tests
    Every trace style (shader) can be chosen through a visual preset, and each one's
    software renderer draws its look when GPU rendering is off.
*/

#include "rendering/ShaderRegistry.h"
#include "rendering/VisualConfiguration.h"
#include "rendering/WaveformShader.h"

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <vector>

namespace multiscoper
{

namespace
{

/// Shader id each available preset draws with.
std::vector<juce::String> presetShaderIds()
{
    std::vector<juce::String> ids;
    for (const auto& [presetId, name] : VisualConfiguration::getAvailablePresets())
        ids.push_back(shaderTypeToId(VisualConfiguration::getPreset(presetId).shaderType));
    return ids;
}

} // namespace

// Bug caught: shaders were built and registered but no preset selected them, so
// Neon Glow, Dual Outline and Gradient Fill could never be seen.
TEST(TraceStyles, EveryRegisteredShaderCanBeChosenThroughAPreset)
{
    ShaderRegistry const registry;
    auto const reachable = presetShaderIds();
    for (const auto& shader : registry.getAvailableShaders())
        EXPECT_TRUE(std::ranges::find(reachable, shader.id) != reachable.end())
            << shader.id << " is registered but no visual preset draws with it";
}

TEST(TraceStyles, EachStylePresetIsNamedForItsLook)
{
    auto const presets = VisualConfiguration::getAvailablePresets();
    auto const nameOf = [&](const juce::String& id) {
        auto const it = std::ranges::find_if(presets, [&](const auto& preset) { return preset.first == id; });
        return it != presets.end() ? it->second : juce::String();
    };
    EXPECT_EQ(nameOf("neon_glow"), "Neon Glow");
    EXPECT_EQ(nameOf("dual_outline"), "Dual Outline");
    EXPECT_EQ(nameOf("gradient_fill"), "Gradient Fill");
}

/// Draws a flat trace at a level with a shader's software renderer into a 200 x 100 view.
class TraceStyleSoftwareTest : public ::testing::Test
{
protected:
    static constexpr int kWidth = 200;
    static constexpr int kHeight = 100;
    // One lane: a level v is drawn at 50 - 50 v
    static constexpr int kCentreY = 50;

    juce::Image draw(const juce::String& shaderId, float level, float lineWidth)
    {
        juce::Image image(juce::Image::ARGB, kWidth, kHeight, true);
        juce::Graphics g(image);
        g.fillAll(juce::Colours::black);

        ShaderRenderParams params;
        params.colour = colour;
        params.lineWidth = lineWidth;
        params.bounds = {0.0f, 0.0f, static_cast<float>(kWidth), static_cast<float>(kHeight)};

        auto* shader = registry_.getShader(shaderId);
        EXPECT_NE(shader, nullptr) << shaderId;
        if (shader != nullptr)
            shader->renderSoftware(g, std::vector<float>(64, level), nullptr, params);
        return image;
    }

    static int greenAt(const juce::Image& image, int y) { return image.getPixelAt(kWidth / 2, y).getGreen(); }
    static int redAt(const juce::Image& image, int y) { return image.getPixelAt(kWidth / 2, y).getRed(); }

    juce::Colour colour{0xFF20E040};

private:
    ShaderRegistry registry_;
};

TEST_F(TraceStyleSoftwareTest, GradientFillFillsBetweenTheTraceAndTheCentreLine)
{
    auto const filled = draw("gradient_fill", 0.8f, 1.5f); // Trace at y = 10
    auto const plain = draw("basic", 0.8f, 1.5f);

    EXPECT_GT(greenAt(filled, 25), 60) << "half way from the trace to the centre is filled";
    EXPECT_LT(greenAt(plain, 25), 10) << "the default style leaves it empty";
    EXPECT_LT(greenAt(filled, 75), 10) << "nothing is filled beyond the centre line";
}

TEST_F(TraceStyleSoftwareTest, GradientFillIsFullColourAtAQuietTracesPeak)
{
    auto const quiet = draw("gradient_fill", 0.2f, 1.5f); // Trace at y = 40

    EXPECT_GT(greenAt(quiet, 42), 150) << "just under a quiet trace the fill is near full colour, as on the GPU";
    EXPECT_LT(greenAt(quiet, 49), 40) << "it still fades out by the centre line";
}

TEST_F(TraceStyleSoftwareTest, NeonGlowHasAHotCoreAndAWideHaze)
{
    auto const neon = draw("neon_glow", 0.0f, 2.0f); // Trace on the centre line
    auto const plain = draw("basic", 0.0f, 2.0f);

    EXPECT_GT(redAt(neon, kCentreY), 120) << "the core is pushed towards white, not the plain green";
    EXPECT_GT(greenAt(neon, kCentreY + 6), greenAt(plain, kCentreY + 6) + 10)
        << "three line widths out the neon haze still shows; the default glow has ended";
}

TEST_F(TraceStyleSoftwareTest, DualOutlineDrawsARingClearOfTheLine)
{
    auto const outline = draw("dual_outline", 0.0f, 4.0f); // Line out to 3 px, ring at 9 px

    EXPECT_GT(greenAt(outline, kCentreY), 180) << "the line";
    EXPECT_LT(greenAt(outline, kCentreY + 5), 20) << "the gap between line and ring";
    EXPECT_GT(greenAt(outline, kCentreY + 9), 60) << "the ring";
    EXPECT_GT(greenAt(outline, kCentreY - 9), 60) << "the ring on the other side";
}

namespace
{
/// Brightest green of a dense, translucent sine drawn by a shader at 2x, on a given renderer.
int brightestGreen(WaveformShader& shader, const juce::ImageType& renderer)
{
    constexpr int kSamples = 2000;
    std::vector<float> sine(kSamples);
    for (int i = 0; i < kSamples; ++i)
        sine[static_cast<size_t>(i)] =
            0.7f * std::sin(juce::MathConstants<float>::twoPi * 5.0f * static_cast<float>(i) / kSamples);

    juce::Image const image(juce::Image::ARGB, 1800, 800, true, renderer);
    {
        juce::Graphics g(image);
        g.fillAll(juce::Colours::black);
        g.addTransform(juce::AffineTransform::scale(2.0f));
        ShaderRenderParams params;
        params.colour = juce::Colour(0xFF20E040);
        params.opacity = 0.5f;
        params.lineWidth = 2.0f;
        params.bounds = {0.0f, 0.0f, 900.0f, 400.0f};
        shader.renderSoftware(g, sine, nullptr, params);
    }
    int brightest = 0;
    juce::Image::BitmapData const pixels(image, juce::Image::BitmapData::readOnly);
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
            brightest = std::max(brightest, static_cast<int>(pixels.getPixelColour(x, y).getGreen()));
    return brightest;
}
} // namespace

// Bug caught: on macOS the editor paints through CoreGraphics, which covered a translucent
// stroke twice at every joint, so each glow showed a string of bright dots along the trace.
TEST(TraceStyles, TranslucentTracesLookTheSameOnTheNativeRenderer)
{
    ShaderRegistry registry;
    for (const auto& info : registry.getAvailableShaders())
    {
        auto* shader = registry.getShader(info.id);
        ASSERT_NE(shader, nullptr) << info.id;
        int const reference = brightestGreen(*shader, juce::SoftwareImageType());
        EXPECT_LE(brightestGreen(*shader, juce::NativeImageType()), reference + 2)
            << info.id << ": parts of the trace are covered twice on the native renderer";
    }
}

} // namespace multiscoper
