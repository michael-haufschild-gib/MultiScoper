/*
    MultiScoper - Neon Glow Shader Implementation
*/

#include "rendering/shaders/NeonGlowShader.h"

#include "BinaryData.h"

#include <array>
#include <cmath>

namespace multiscoper
{

#if MULTISCOPER_ENABLE_OPENGL
using namespace juce::gl;

struct NeonGlowShader::GLResources : WaveformShader::WaveformGLResources
{
    // Extra uniform locations (beyond base projection, baseColor, opacity)
    GLint glowIntensityLoc = -1;
    GLint geometryScaleLoc = -1;
    StrokeLocations stroke;
};
#endif

NeonGlowShader::NeonGlowShader()
#if MULTISCOPER_ENABLE_OPENGL
    : gl_(std::make_unique<GLResources>())
#endif
{
}

NeonGlowShader::~NeonGlowShader()
{
#if MULTISCOPER_ENABLE_OPENGL
    if (gl_ && gl_->compiled)
    {
        jassertfalse;
        DBG("[NeonGlowShader] LEAK DETECTED: Destructor called without release()");
    }
#endif
}

#if MULTISCOPER_ENABLE_OPENGL
bool NeonGlowShader::compile(juce::OpenGLContext& context)
{
    if (!compileFromBinaryData(*gl_, context, BinaryData::stroke_vert, BinaryData::stroke_vertSize,
                               BinaryData::neon_glow_frag, BinaryData::neon_glow_fragSize, "NeonGlowShader"))
    {
        return false;
    }

    gl_->glowIntensityLoc = gl_->program->getUniformIDFromName("glowIntensity");
    gl_->geometryScaleLoc = gl_->program->getUniformIDFromName("geometryScale");
    bool const strokeFound = resolveStrokeLocations(*gl_, gl_->stroke);

    if (gl_->glowIntensityLoc < 0 || gl_->geometryScaleLoc < 0 || !strokeFound)
    {
        DBG("NeonGlowShader: Missing required uniforms or attributes");
        releaseGLResources(*gl_);
        return false;
    }

    return true;
}

void NeonGlowShader::release(juce::OpenGLContext& context)
{
    juce::ignoreUnused(context);
    releaseGLResources(*gl_);
}

bool NeonGlowShader::isCompiled() const { return gl_->compiled; }

void NeonGlowShader::render(juce::OpenGLContext& context, const std::vector<float>& channel1,
                            const std::vector<float>* channel2, const ShaderRenderParams& params)
{
    if (!gl_->compiled || channel1.size() < 2)
        return;

    auto& ext = context.extensions;
    gl_->program->use();

    if (!setup2DProjection(context, ext, gl_->projectionLoc))
        return;

    beginStrokes();
    const float kGeometryScale = 12.0f;
    juce::OpenGLExtensionFunctions::glUniform4f(gl_->baseColorLoc, params.colour.getFloatRed(),
                                                params.colour.getFloatGreen(), params.colour.getFloatBlue(),
                                                params.colour.getFloatAlpha());
    juce::OpenGLExtensionFunctions::glUniform1f(gl_->opacityLoc, params.opacity);
    juce::OpenGLExtensionFunctions::glUniform1f(gl_->glowIntensityLoc, params.shaderIntensity);
    juce::OpenGLExtensionFunctions::glUniform1f(gl_->geometryScaleLoc, kGeometryScale);

    juce::OpenGLExtensionFunctions::glBindVertexArray(gl_->vao);
    juce::OpenGLExtensionFunctions::glBindBuffer(GL_ARRAY_BUFFER, gl_->vbo);

    float const height = params.bounds.getHeight();
    float centerY1 = 0.0f;
    float centerY2 = 0.0f;
    float amp1 = 0.0f;
    float amp2 = 0.0f;
    calculateStereoLayout(params, channel2, height, centerY1, centerY2, amp1, amp2);

    float const halfWidth = params.lineWidth * kGeometryScale * 0.5f;
    auto const renderChannel = [&](const std::vector<float>& data, float cy, float amp) {
        strokePoints_.clear();
        buildStrokePoints(strokePoints_, data, cy, amp, params.bounds.getX(), params.bounds.getWidth());
        drawStroke(gl_->stroke, strokePoints_, halfWidth);
    };

    renderChannel(channel1, centerY1, amp1);
    if (params.isStereo && channel2 && channel2->size() >= 2)
        renderChannel(*channel2, centerY2, amp2);

    juce::OpenGLExtensionFunctions::glBindVertexArray(0);
    juce::OpenGLExtensionFunctions::glBindBuffer(GL_ARRAY_BUFFER, 0);
    endStrokes();
}
#endif

void NeonGlowShader::renderSoftware(juce::Graphics& g, const std::vector<float>& channel1,
                                    const std::vector<float>* channel2, const ShaderRenderParams& params)
{
    // A long coloured haze narrowing to a hot, near-white core, as the GL shader's hyperbolic glow
    struct HazeLayer
    {
        float widthInLines;
        float alpha;
    };
    constexpr std::array<HazeLayer, 4> haze{{{.widthInLines = 12.0f, .alpha = 0.05f},
                                             {.widthInLines = 7.0f, .alpha = 0.08f},
                                             {.widthInLines = 4.0f, .alpha = 0.14f},
                                             {.widthInLines = 2.2f, .alpha = 0.28f}}};
    auto const core = params.colour.interpolatedWith(juce::Colours::white, 0.7f).withAlpha(params.opacity);

    forEachChannel(channel1, channel2, params, [&](const std::vector<float>& samples, float centerY, float amplitude) {
        auto const band = channelBand(g, samples, centerY, amplitude, params);
        for (auto const layer : haze)
        {
            g.setColour(params.colour.withAlpha(params.opacity * layer.alpha));
            g.fillPath(band.stroke(params.lineWidth * layer.widthInLines));
        }
        g.setColour(core);
        g.fillPath(band.stroke(params.lineWidth * 0.8f));
    });
}

} // namespace multiscoper
