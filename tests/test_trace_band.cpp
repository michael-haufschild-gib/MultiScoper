/*
    MultiScoper - Trace band tests
    A software trace stroke covers what a round pen covers along the trace, as one outline
    whose size follows the pixels drawn rather than the samples, so a dense trace stays
    cheap to fill and a translucent one covers each pixel once.
*/

#include "rendering/TraceBand.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <gtest/gtest.h>
#include <initializer_list>
#include <vector>

namespace multiscoper
{

namespace
{

constexpr int kWidth = 400;
constexpr int kHeight = 200;
constexpr float kCentre = 100.0f;
constexpr float kAmplitude = 80.0f;

/// A tone with a harmonic: rounded peaks, sharp peaks and steep slopes.
std::vector<float> wave(size_t count, float cycles)
{
    std::vector<float> samples(count);
    for (size_t i = 0; i < count; ++i)
    {
        float const t =
            juce::MathConstants<float>::twoPi * cycles * static_cast<float>(i) / static_cast<float>(count - 1);
        samples[i] = (0.7f * std::sin(t)) + (0.25f * std::sin(7.0f * t));
    }
    return samples;
}

/// The samples joined by straight lines, as drawn across the view.
juce::Path polyline(const std::vector<float>& samples)
{
    juce::Path path;
    float const step = static_cast<float>(kWidth) / static_cast<float>(samples.size() - 1);
    path.startNewSubPath(0.0f, kCentre - (samples[0] * kAmplitude));
    for (size_t i = 1; i < samples.size(); ++i)
        path.lineTo(static_cast<float>(i) * step, kCentre - (samples[i] * kAmplitude));
    return path;
}

/// What JUCE's round pen draws along a path.
juce::Path roundPen(const juce::Path& trace, float width)
{
    juce::Path outline;
    juce::PathStrokeType(width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)
        .createStrokedPath(outline, trace);
    return outline;
}

/// The view after filling path in colour on a clear background.
juce::Image draw(const juce::Path& path, juce::Colour colour, const juce::ImageType& type = juce::SoftwareImageType())
{
    juce::Image image(juce::Image::ARGB, kWidth, kHeight, true, type);
    juce::Graphics g(image);
    g.setColour(colour);
    g.fillPath(path);
    return image;
}

int alphaAt(const juce::Image& image, int x, int y) { return image.getPixelAt(x, y).getAlpha(); }

/// Share of the pixels either image covers that the two cover differently by over 40%: an edge
/// more than about half a pixel from where the other image has it (anti-aliasing differs by less).
double mismatch(const juce::Image& a, const juce::Image& b)
{
    int covered = 0;
    int different = 0;
    for (int y = 0; y < kHeight; ++y)
        for (int x = 0; x < kWidth; ++x)
        {
            int const alphaA = alphaAt(a, x, y);
            int const alphaB = alphaAt(b, x, y);
            if (alphaA == 0 && alphaB == 0)
                continue;
            ++covered;
            if (std::abs(alphaA - alphaB) > 102)
                ++different;
        }
    return covered == 0 ? 0.0 : static_cast<double>(different) / covered;
}

int vertexCount(const juce::Path& path)
{
    juce::Path::Iterator it(path);
    int count = 0;
    while (it.next())
        ++count;
    return count;
}

} // namespace

TEST(TraceBand, CoversWhatARoundPenDrawsAlongTheTrace)
{
    // Two samples per pixel (how traces are decimated), and a view zoomed in to a dozen samples
    for (size_t const count : {static_cast<size_t>(kWidth) * 2, static_cast<size_t>(12)})
    {
        auto const samples = wave(count, count > 100 ? 3.0f : 1.0f);
        TraceBand const band(samples, kCentre, kAmplitude, 0.0f, static_cast<float>(kWidth), 1.0f);
        for (float const pen : {1.5f, 6.0f, 18.0f})
        {
            double const off = mismatch(draw(band.stroke(pen), juce::Colours::white),
                                        draw(roundPen(polyline(samples), pen), juce::Colours::white));
            EXPECT_LT(off, 0.005) << count << " samples, pen " << pen << " px: " << off * 100.0 << "% off";
        }
    }
}

// Bug caught: software strokes outlined the sample polyline, whose outline grew with the
// samples into thousands of overlapping pieces that took CoreGraphics seconds a frame to fill.
TEST(TraceBand, OutlineSizeFollowsThePixelsNotTheSamples)
{
    auto const dense = wave(200000, 50.0f);
    TraceBand const band(dense, kCentre, kAmplitude, 0.0f, static_cast<float>(kWidth), 2.0f);

    EXPECT_EQ(band.getNumColumns(), kWidth * 2) << "one column per device pixel on a 2x display";
    EXPECT_LE(vertexCount(band.stroke(18.0f)), (2 * band.getNumColumns()) + 8);
}

// A glow is a stack of translucent strokes: each must add its colour once, not again where
// the trace turns, on JUCE's renderer and on the platform's.
TEST(TraceBand, ATranslucentStrokeCoversEachPixelOnce)
{
    auto const samples = wave(static_cast<size_t>(kWidth) * 2, 5.0f);
    TraceBand const band(samples, kCentre, kAmplitude, 0.0f, static_cast<float>(kWidth), 1.0f);
    auto const mostOpaque = [&](const juce::ImageType& type) {
        auto const image = draw(band.stroke(12.0f), juce::Colours::white.withAlpha(0.5f), type);
        int alpha = 0;
        for (int y = 0; y < kHeight; ++y)
            for (int x = 0; x < kWidth; ++x)
                alpha = std::max(alpha, alphaAt(image, x, y));
        return alpha;
    };
    for (int const alpha : {mostOpaque(juce::SoftwareImageType()), mostOpaque(juce::NativeImageType())})
    {
        EXPECT_GT(alpha, 120) << "the stroke is drawn";
        EXPECT_LE(alpha, 130) << "a half-transparent stroke never gets more opaque than half";
    }
}

TEST(TraceBand, RingCoversWhatTheOuterPenDoesAndTheInnerPenDoesNot)
{
    std::vector<float> const flat(64, 0.0f); // A trace along y = 100
    TraceBand const band(flat, kCentre, kAmplitude, 0.0f, static_cast<float>(kWidth), 1.0f);
    auto const image = draw(band.ring(6.0f, 10.0f), juce::Colours::white);

    EXPECT_EQ(alphaAt(image, 200, 100), 0) << "clear on the trace (inside the inner pen)";
    EXPECT_GT(alphaAt(image, 200, 96), 200) << "3.5 px above: between the pens";
    EXPECT_GT(alphaAt(image, 200, 103), 200) << "3.5 px below";
    EXPECT_EQ(alphaAt(image, 200, 93), 0) << "6.5 px above: beyond the outer pen";
}

TEST(TraceBand, NothingToDrawGivesAnEmptyOutline)
{
    EXPECT_TRUE(TraceBand({0.5f}, kCentre, kAmplitude, 0.0f, 100.0f, 1.0f).stroke(3.0f).isEmpty())
        << "one sample is not a trace";
    EXPECT_TRUE(TraceBand({0.0f, 1.0f}, kCentre, kAmplitude, 0.0f, 0.0f, 1.0f).stroke(3.0f).isEmpty())
        << "a view with no width";
    TraceBand const trace({0.0f, 1.0f}, kCentre, kAmplitude, 0.0f, 100.0f, 1.0f);
    EXPECT_TRUE(trace.stroke(0.0f).isEmpty()) << "a pen with no width";
    EXPECT_TRUE(trace.ring(4.0f, 2.0f).isEmpty()) << "an inner pen wider than the outer";
}

} // namespace multiscoper
