/*
    MultiScoper - Colour space contract of the OpenGL pipeline

    The GL scene is composited in linear light (16-bit float framebuffers). Every
    theme or oscillator colour (sRGB) is decoded with kDisplayGamma on the way in —
    in GLSL by the waveform and grid shaders, on the CPU via toLinear() for clears
    and effect uniforms — and the final blit encodes with the same gamma, so an
    untouched theme colour leaves the GPU exactly as the software renderer paints it.
*/

#pragma once

#include <juce_graphics/juce_graphics.h>

#include <cmath>

namespace multiscoper
{

/// Transfer exponent shared by the shaders (decode) and the blit (encode).
inline constexpr float kDisplayGamma = 2.2f;

/// A colour in the pipeline's linear working space (straight alpha).
struct LinearColour
{
    float red = 0.0f;
    float green = 0.0f;
    float blue = 0.0f;
    float alpha = 1.0f;
};

/// Decode an sRGB juce::Colour into the linear working space.
[[nodiscard]] inline LinearColour toLinear(juce::Colour colour) noexcept
{
    const auto decode = [](float v) { return std::pow(v, kDisplayGamma); };
    return {
        .red = decode(colour.getFloatRed()),
        .green = decode(colour.getFloatGreen()),
        .blue = decode(colour.getFloatBlue()),
        .alpha = colour.getFloatAlpha(),
    };
}

} // namespace multiscoper
