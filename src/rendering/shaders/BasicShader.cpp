/*
    MultiScoper - Basic Shader Implementation
*/

#include "rendering/shaders/BasicShader.h"

#include "BinaryData.h"

#include <algorithm>
#include <cmath>

namespace multiscoper
{

// Debug-only logging macro — no output in release builds
// NOLINTNEXTLINE(bugprone-macro-parentheses)
#define BASIC_LOG(msg) DBG("[BASIC] " << msg)

#if MULTISCOPER_ENABLE_OPENGL
using namespace juce::gl;

struct BasicShader::GLResources : WaveformShader::WaveformGLResources
{
    // Extra uniform locations (beyond base projection, baseColor, opacity)
    GLint glowIntensityLoc = -1;
    GLint lineEdgeLoc = -1;
    StrokeLocations stroke;
};
#endif

BasicShader::BasicShader()
#if MULTISCOPER_ENABLE_OPENGL
    : gl_(std::make_unique<GLResources>())
#endif
{
}

BasicShader::~BasicShader()
{
#if MULTISCOPER_ENABLE_OPENGL
    // Resources should be released before destruction
    // but we can't call OpenGL functions here without context
    if (gl_ && gl_->compiled)
    {
        // GPU resource leak: VBO/VAO/Program not released before destruction.
        // jassertfalse fires in debug builds only to catch this during development.
        jassertfalse;
        DBG("[BasicShader] LEAK DETECTED: Destructor called without release()");
    }
#endif
}

#if MULTISCOPER_ENABLE_OPENGL

bool BasicShader::resolveUniforms()
{
    // Base uniforms (projection, baseColor, opacity) already resolved by compileFromBinaryData
    gl_->glowIntensityLoc = gl_->program->getUniformIDFromName("glowIntensity");
    gl_->lineEdgeLoc = gl_->program->getUniformIDFromName("lineEdge");
    bool const strokeFound = resolveStrokeLocations(*gl_, gl_->stroke);

    BASIC_LOG("Locations - glowIntensity=" << gl_->glowIntensityLoc << ", lineEdge=" << gl_->lineEdgeLoc
                                           << ", pointA=" << gl_->stroke.pointA << ", pointB=" << gl_->stroke.pointB
                                           << ", halfWidth=" << gl_->stroke.halfWidth);
    return strokeFound && gl_->glowIntensityLoc >= 0 && gl_->lineEdgeLoc >= 0;
}

bool BasicShader::compile(juce::OpenGLContext& context)
{
    BASIC_LOG("compile() called, already compiled=" << static_cast<int>(gl_->compiled));

    if (!compileFromBinaryData(*gl_, context, BinaryData::stroke_vert, BinaryData::stroke_vertSize,
                               BinaryData::basic_frag, BinaryData::basic_fragSize, "BasicShader"))
    {
        BASIC_LOG("Base shader compilation failed");
        return false;
    }

    if (!resolveUniforms())
    {
        BASIC_LOG("Shader compilation failed - missing extra uniforms");
        releaseGLResources(*gl_);
        return false;
    }

    BASIC_LOG("Created VAO=" << static_cast<int>(gl_->vao) << ", VBO=" << static_cast<int>(gl_->vbo));
    BASIC_LOG("Shader fully initialized, compiled=true");
    return true;
}

void BasicShader::release(juce::OpenGLContext& context)
{
    juce::ignoreUnused(context);
    releaseGLResources(*gl_);
}

bool BasicShader::isCompiled() const { return gl_->compiled; }

void BasicShader::renderChannel(const std::vector<float>& samples, float centerY, float amplitude, float glowWidth,
                                float boundsX, float boundsWidth)
{
    strokePoints_.clear();
    buildStrokePoints(strokePoints_, samples, centerY, amplitude, boundsX, boundsWidth);
    drawStroke(gl_->stroke, strokePoints_, glowWidth * 0.5f);
}

bool BasicShader::beginDraw(juce::OpenGLContext& context, const ShaderRenderParams& params)
{
    auto& ext = context.extensions;
    gl_->program->use();

    if (!setup2DProjection(context, ext, gl_->projectionLoc))
        return false;

    beginStrokes();
    juce::OpenGLExtensionFunctions::glUniform4f(gl_->baseColorLoc, params.colour.getFloatRed(),
                                                params.colour.getFloatGreen(), params.colour.getFloatBlue(),
                                                params.colour.getFloatAlpha());
    juce::OpenGLExtensionFunctions::glUniform1f(gl_->opacityLoc, params.opacity);
    juce::OpenGLExtensionFunctions::glUniform1f(gl_->glowIntensityLoc, GLOW_INTENSITY);
    // The line's half width in the stroke quad's half widths (the quad also holds the halo)
    juce::OpenGLExtensionFunctions::glUniform1f(gl_->lineEdgeLoc, 1.0f / GLOW_WIDTH_FACTOR);

    juce::OpenGLExtensionFunctions::glBindVertexArray(gl_->vao);
    juce::OpenGLExtensionFunctions::glBindBuffer(GL_ARRAY_BUFFER, gl_->vbo);
    return true;
}

void BasicShader::endDraw()
{
    juce::OpenGLExtensionFunctions::glBindBuffer(GL_ARRAY_BUFFER, 0);
    juce::OpenGLExtensionFunctions::glBindVertexArray(0);
    endStrokes();
}

void BasicShader::render(juce::OpenGLContext& context, const std::vector<float>& channel1,
                         const std::vector<float>* channel2, const ShaderRenderParams& params)
{
    if (!gl_->compiled || channel1.size() < 2)
        return;

    if (!beginDraw(context, params))
        return;

    float const height = params.bounds.getHeight();
    float centerY1 = 0.0f;
    float centerY2 = 0.0f;
    float amp1 = 0.0f;
    float amp2 = 0.0f;
    calculateStereoLayout(params, channel2, height, centerY1, centerY2, amp1, amp2);

    float const glowWidth = params.lineWidth * GLOW_WIDTH_FACTOR;
    renderChannel(channel1, centerY1, amp1, glowWidth, params.bounds.getX(), params.bounds.getWidth());

    if (params.isStereo && channel2 != nullptr && channel2->size() >= 2)
        renderChannel(*channel2, centerY2, amp2, glowWidth, params.bounds.getX(), params.bounds.getWidth());

    endDraw();
}

bool BasicShader::renderPolyline(juce::OpenGLContext& context, std::span<const juce::Point<float>> points,
                                 const ShaderRenderParams& params)
{
    if (!gl_->compiled)
        return false;
    if (points.size() < 2 || !beginDraw(context, params))
        return true;

    strokePoints_.clear();
    buildStrokePoints(strokePoints_, points);
    drawStroke(gl_->stroke, strokePoints_, params.lineWidth * GLOW_WIDTH_FACTOR * 0.5f);

    endDraw();
    return true;
}
#endif

void BasicShader::renderSoftware(juce::Graphics& g, const std::vector<float>& channel1,
                                 const std::vector<float>* channel2, const ShaderRenderParams& params)
{
    forEachChannel(channel1, channel2, params, [&](const std::vector<float>& samples, float centerY, float amplitude) {
        auto const band = channelBand(g, samples, centerY, amplitude, params);
        auto const line = band.stroke(params.lineWidth); // Also the innermost glow pass
        // A soft halo out to GLOW_WIDTH_FACTOR line widths, as on the GPU: nested strokes whose
        // coverage adds up to about GLOW_INTENSITY next to the line and fades towards the edge
        for (int pass = GLOW_PASSES; pass >= 1; --pass)
        {
            float const reach = static_cast<float>(pass) / static_cast<float>(GLOW_PASSES);
            float const glowWidth = params.lineWidth * (1.0f + ((GLOW_WIDTH_FACTOR - 1.0f) * reach));
            g.setColour(params.colour.withAlpha(params.opacity * kHaloPassAlpha));
            g.fillPath(band.stroke(glowWidth));
        }

        g.setColour(params.colour.withAlpha(params.opacity));
        g.fillPath(line);

        // A faintly brighter centre keeps the line vivid without burning it to white
        g.setColour(params.colour.brighter(0.2f).withAlpha(params.opacity));
        g.fillPath(band.stroke(params.lineWidth * 0.5f));
    });
}

} // namespace multiscoper
