/*
    MultiScoper - Dual Outline Shader Implementation
*/

#include "rendering/shaders/DualOutlineShader.h"

#include "BinaryData.h"

#include <cmath>

namespace multiscoper
{

#if MULTISCOPER_ENABLE_OPENGL
using namespace juce::gl;

struct DualOutlineShader::GLResources : WaveformShader::WaveformGLResources
{
    StrokeLocations stroke;
};
#endif

DualOutlineShader::DualOutlineShader()
#if MULTISCOPER_ENABLE_OPENGL
    : gl_(std::make_unique<GLResources>())
#endif
{
}

DualOutlineShader::~DualOutlineShader()
{
#if MULTISCOPER_ENABLE_OPENGL
    if (gl_ && gl_->compiled)
    {
        jassertfalse;
        DBG("[DualOutlineShader] LEAK DETECTED: Destructor called without release()");
    }
#endif
}

#if MULTISCOPER_ENABLE_OPENGL
bool DualOutlineShader::compile(juce::OpenGLContext& context)
{
    if (!compileFromBinaryData(*gl_, context, BinaryData::stroke_vert, BinaryData::stroke_vertSize,
                               BinaryData::dual_outline_frag, BinaryData::dual_outline_fragSize, "DualOutlineShader"))
        return false;

    if (!resolveStrokeLocations(*gl_, gl_->stroke))
    {
        DBG("[DualOutlineShader] Missing required attributes");
        releaseGLResources(*gl_);
        return false;
    }

    return true;
}

void DualOutlineShader::release(juce::OpenGLContext& context)
{
    juce::ignoreUnused(context);
    releaseGLResources(*gl_);
}

bool DualOutlineShader::isCompiled() const { return gl_->compiled; }

void DualOutlineShader::drawChannel(const std::vector<float>& samples, const DrawArgs& args)
{
    strokePoints_.clear();
    buildStrokePoints(strokePoints_, samples, args.centerY, args.amplitude, args.boundsX, args.boundsWidth);
    drawStroke(gl_->stroke, strokePoints_, args.lineWidth * 3.0f); // Outline geometry is 6 line widths across
}

void DualOutlineShader::render(juce::OpenGLContext& context, const std::vector<float>& channel1,
                               const std::vector<float>* channel2, const ShaderRenderParams& params)
{
    if (!gl_->compiled || channel1.size() < 2)
        return;

    auto& ext = context.extensions;
    gl_->program->use();
    if (!setup2DProjection(context, ext, gl_->projectionLoc))
        return;

    beginStrokes();

    juce::OpenGLExtensionFunctions::glUniform4f(gl_->baseColorLoc, params.colour.getFloatRed(),
                                                params.colour.getFloatGreen(), params.colour.getFloatBlue(),
                                                params.colour.getFloatAlpha());
    juce::OpenGLExtensionFunctions::glUniform1f(gl_->opacityLoc, params.opacity);

    juce::OpenGLExtensionFunctions::glBindVertexArray(gl_->vao);
    juce::OpenGLExtensionFunctions::glBindBuffer(GL_ARRAY_BUFFER, gl_->vbo);

    float const height = params.bounds.getHeight();
    float centerY1 = 0.0f;
    float centerY2 = 0.0f;
    float amp1 = 0.0f;
    float amp2 = 0.0f;
    calculateStereoLayout(params, channel2, height, centerY1, centerY2, amp1, amp2);

    DrawArgs args{
        .centerY = centerY1,
        .amplitude = amp1,
        .boundsX = params.bounds.getX(),
        .boundsWidth = params.bounds.getWidth(),
        .lineWidth = params.lineWidth,
    };
    drawChannel(channel1, args);

    if (params.isStereo && channel2 != nullptr && channel2->size() >= 2)
    {
        args.centerY = centerY2;
        args.amplitude = amp2;
        drawChannel(*channel2, args);
    }

    juce::OpenGLExtensionFunctions::glBindVertexArray(0);
    juce::OpenGLExtensionFunctions::glBindBuffer(GL_ARRAY_BUFFER, 0);
    endStrokes();
}
#endif

void DualOutlineShader::renderSoftware(juce::Graphics& g, const std::vector<float>& channel1,
                                       const std::vector<float>* channel2, const ShaderRenderParams& params)
{
    // As dual_outline.frag over its 3-line-width half width: a line out to 0.75 line widths, then a
    // half-strength ring 2.25 line widths out (0.6 wide), clear in between
    constexpr float kRingRadiusInLines = 2.25f;
    constexpr float kRingWidthInLines = 0.6f;
    constexpr float kLineWidthInLines = 1.5f;

    forEachChannel(channel1, channel2, params, [&](const std::vector<float>& samples, float centerY, float amplitude) {
        auto const band = channelBand(g, samples, centerY, amplitude, params);
        // The ring's centre line runs kRingRadiusInLines out on either side of the trace
        float const ringInner = params.lineWidth * ((kRingRadiusInLines * 2.0f) - kRingWidthInLines);
        float const ringOuter = params.lineWidth * ((kRingRadiusInLines * 2.0f) + kRingWidthInLines);
        g.setColour(params.colour.withAlpha(params.opacity * 0.5f));
        g.fillPath(band.ring(ringInner, ringOuter));

        g.setColour(params.colour.withAlpha(params.opacity));
        g.fillPath(band.stroke(params.lineWidth * kLineWidthInLines));
    });
}

} // namespace multiscoper
