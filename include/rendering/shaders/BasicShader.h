/*
    MultiScoper - Basic Shader
    Default shader
*/

#pragma once

#include "rendering/WaveformShader.h"

#include <memory>

namespace multiscoper
{

/**
 * Basic shader - renders waveforms with a basic color glow effect.
 * The glow color matches the waveform color and fades outward.
 */
class BasicShader : public WaveformShader
{
public:
    /// Create a basic shader instance.
    BasicShader();
    ~BasicShader() override;

    // WaveformShader interface
    [[nodiscard]] juce::String getId() const override { return "basic"; }
    [[nodiscard]] juce::String getDisplayName() const override { return "Basic"; }
    [[nodiscard]] juce::String getDescription() const override { return "Waveform with simple glowing effect"; }

#if MULTISCOPER_ENABLE_OPENGL
    /// Compile the basic glow shader program.
    bool compile(juce::OpenGLContext& context) override;
    /// Release the shader program and GPU resources.
    void release(juce::OpenGLContext& context) override;
    [[nodiscard]] bool isCompiled() const override;

    void render(juce::OpenGLContext& context, const std::vector<float>& channel1, const std::vector<float>* channel2,
                const ShaderRenderParams& params) override;
    bool renderPolyline(juce::OpenGLContext& context, std::span<const juce::Point<float>> points,
                        const ShaderRenderParams& params) override;
#endif

    void renderSoftware(juce::Graphics& g, const std::vector<float>& channel1, const std::vector<float>* channel2,
                        const ShaderRenderParams& params) override;

    static constexpr float GLOW_INTENSITY = 0.25f;   // Halo coverage next to the line
    static constexpr int GLOW_PASSES = 3;            // Software halo: nested strokes
    static constexpr float GLOW_WIDTH_FACTOR = 4.0f; // Halo's full width relative to the line width
    /// Coverage of each software halo stroke: GLOW_PASSES of them stack to about GLOW_INTENSITY
    static constexpr float kHaloPassAlpha = 0.09f;

private:
#if MULTISCOPER_ENABLE_OPENGL
    struct GLResources;
    std::unique_ptr<GLResources> gl_;

    /// Stroke state, program, uniforms and buffers shared by render() and renderPolyline().
    bool beginDraw(juce::OpenGLContext& context, const ShaderRenderParams& params);
    void endDraw();
    /// Look up this program's uniforms and stroke attributes; false when any is missing.
    bool resolveUniforms();
    void renderChannel(const std::vector<float>& samples, float centerY, float amplitude, float glowWidth,
                       float boundsX, float boundsWidth);
    std::vector<float> strokePoints_;
#endif
};

} // namespace multiscoper
