/*
    MultiScoper - Waveform Shader Base Class Implementation
*/

#include "rendering/WaveformShader.h"

#include "rendering/WaveformLanes.h"

#include <cmath>

namespace multiscoper
{

void WaveformShader::strokeTrace(juce::Graphics& g, const juce::Path& path, const juce::PathStrokeType& type)
{
    juce::Path outline;
    type.createStrokedPath(outline, path, {}, g.getInternalContext().getPhysicalPixelScaleFactor());
    g.fillPath(outline);
}

TraceBand WaveformShader::channelBand(juce::Graphics& g, const std::vector<float>& samples, float centerY,
                                      float amplitude, const ShaderRenderParams& params)
{
    return {samples,
            centerY,
            amplitude,
            params.bounds.getX(),
            params.bounds.getWidth(),
            g.getInternalContext().getPhysicalPixelScaleFactor()};
}

juce::Path WaveformShader::channelPath(const std::vector<float>& samples, float centerY, float amplitude, float boundsX,
                                       float boundsWidth)
{
    juce::Path path;
    if (samples.size() < 2)
        return path;

    float const xScale = boundsWidth / static_cast<float>(samples.size() - 1);
    path.preallocateSpace(static_cast<int>(samples.size() * 3));
    path.startNewSubPath(boundsX, centerY - (samples[0] * amplitude));
    for (size_t i = 1; i < samples.size(); ++i)
        path.lineTo(boundsX + (static_cast<float>(i) * xScale), centerY - (samples[i] * amplitude));
    return path;
}

void WaveformShader::calculateStereoLayout(const ShaderRenderParams& params, const std::vector<float>* channel2,
                                           float height, float& centerY1, float& centerY2, float& amp1, float& amp2)
{
    bool const stereo = params.isStereo && channel2 != nullptr && channel2->size() >= 2;
    auto const lanes = waveformLanes(params.bounds.getY(), height, stereo);
    centerY1 = lanes.at(0).centre();
    centerY2 = lanes.at(1).centre();
    amp1 = laneAmplitude(lanes.at(0), params.verticalScale);
    amp2 = laneAmplitude(lanes.at(1), params.verticalScale);
}

void WaveformShader::renderSoftware(juce::Graphics& g, const std::vector<float>& channel1,
                                    const std::vector<float>* channel2, const ShaderRenderParams& params)
{
    g.setColour(params.colour.withAlpha(params.opacity));
    forEachChannel(channel1, channel2, params, [&](const std::vector<float>& samples, float centerY, float amplitude) {
        g.fillPath(channelBand(g, samples, centerY, amplitude, params).stroke(params.lineWidth));
    });
}

void WaveformShader::renderPolylineSoftware(juce::Graphics& g, std::span<const juce::Point<float>> points,
                                            const ShaderRenderParams& params)
{
    if (points.size() < 2)
        return;

    juce::Path path;
    path.startNewSubPath(points.front());
    for (std::size_t i = 1; i < points.size(); ++i)
        path.lineTo(points[i]);

    constexpr float kHaloWidth = 3.0f;
    constexpr float kHaloAlpha = 0.25f;
    g.setColour(params.colour.withAlpha(params.opacity * kHaloAlpha));
    strokeTrace(g, path,
                juce::PathStrokeType(params.lineWidth * kHaloWidth, juce::PathStrokeType::curved,
                                     juce::PathStrokeType::rounded));
    g.setColour(params.colour.withAlpha(params.opacity));
    strokeTrace(g, path,
                juce::PathStrokeType(params.lineWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

#if MULTISCOPER_ENABLE_OPENGL
bool WaveformShader::compileShaderProgram(juce::OpenGLShaderProgram& program, const char* vertexSource,
                                          const char* fragmentSource)
{
    if (!program.addVertexShader(vertexSource))
    {
        DBG("Vertex shader compilation failed: " << program.getLastError());
        return false;
    }

    if (!program.addFragmentShader(fragmentSource))
    {
        DBG("Fragment shader compilation failed: " << program.getLastError());
        return false;
    }

    if (!program.link())
    {
        DBG("Shader program linking failed: " << program.getLastError());
        return false;
    }

    return true;
}

bool WaveformShader::compileFromBinaryData(WaveformGLResources& gl, juce::OpenGLContext& context, const char* vertData,
                                           int vertSize, const char* fragData, int fragSize,
                                           [[maybe_unused]] const juce::String& shaderName)
{
    if (gl.compiled)
        return true;

    gl.program = std::make_unique<juce::OpenGLShaderProgram>(context);

    juce::String const vertexCode = juce::String::createStringFromData(vertData, vertSize);
    juce::String const fragmentCode = juce::String::createStringFromData(fragData, fragSize);

    if (!compileShaderProgram(*gl.program, vertexCode.toRawUTF8(), fragmentCode.toRawUTF8()))
    {
        DBG(shaderName << ": Shader compilation failed: " << gl.program->getLastError());
        gl.program.reset();
        return false;
    }

    gl.projectionLoc = gl.program->getUniformIDFromName("projection");
    gl.baseColorLoc = gl.program->getUniformIDFromName("baseColor");
    gl.opacityLoc = gl.program->getUniformIDFromName("opacity");

    if (gl.projectionLoc < 0 || gl.baseColorLoc < 0 || gl.opacityLoc < 0)
    {
        DBG(shaderName << ": Missing required base uniforms");
        gl.program.reset();
        return false;
    }

    juce::OpenGLExtensionFunctions::glGenVertexArrays(1, &gl.vao);
    juce::OpenGLExtensionFunctions::glGenBuffers(1, &gl.vbo);

    gl.compiled = true;
    return true;
}

void WaveformShader::releaseGLResources(WaveformGLResources& gl)
{
    if (!gl.compiled)
        return;

    if (gl.vbo != 0)
    {
        juce::OpenGLExtensionFunctions::glDeleteBuffers(1, &gl.vbo);
        gl.vbo = 0;
    }
    if (gl.vao != 0)
    {
        juce::OpenGLExtensionFunctions::glDeleteVertexArrays(1, &gl.vao);
        gl.vao = 0;
    }
    gl.program.reset();
    gl.compiled = false;
}

bool WaveformShader::resolveStrokeLocations(const WaveformGLResources& gl, StrokeLocations& locations)
{
    auto const programId = gl.program->getProgramID();
    locations.pointA = juce::OpenGLExtensionFunctions::glGetAttribLocation(programId, "pointA");
    locations.pointB = juce::OpenGLExtensionFunctions::glGetAttribLocation(programId, "pointB");
    locations.halfWidth = gl.program->getUniformIDFromName("halfWidth");
    return locations.pointA >= 0 && locations.pointB >= 0 && locations.halfWidth >= 0;
}

void WaveformShader::buildStrokePoints(std::vector<float>& points, const std::vector<float>& samples, float centerY,
                                       float amplitude, float boundsX, float boundsWidth)
{
    if (samples.size() < 2)
        return;

    points.reserve(points.size() + (samples.size() * 2));
    float const xScale = boundsWidth / static_cast<float>(samples.size() - 1);
    for (size_t i = 0; i < samples.size(); ++i)
    {
        points.push_back(boundsX + (static_cast<float>(i) * xScale));
        points.push_back(centerY - (samples[i] * amplitude));
    }
}

void WaveformShader::buildStrokePoints(std::vector<float>& points, std::span<const juce::Point<float>> polyline)
{
    points.reserve(points.size() + (polyline.size() * 2));
    for (const auto& point : polyline)
    {
        points.push_back(point.x);
        points.push_back(point.y);
    }
}

void WaveformShader::beginStrokes()
{
    using namespace juce::gl;
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
}

void WaveformShader::endStrokes() { juce::gl::glDisable(juce::gl::GL_DEPTH_TEST); }

void WaveformShader::drawStroke(const StrokeLocations& locations, const std::vector<float>& points, float halfWidth)
{
    using namespace juce::gl;
    using Ext = juce::OpenGLExtensionFunctions;
    auto const pointCount = points.size() / 2;
    if (pointCount < 2)
        return;

    Ext::glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(points.size() * sizeof(float)), points.data(),
                      GL_DYNAMIC_DRAW);
    Ext::glUniform1f(locations.halfWidth, halfWidth);

    // Both ends of segment i come from the one point buffer: pointA reads point i, pointB point i + 1
    constexpr auto stride = static_cast<GLsizei>(2 * sizeof(float));
    auto const pointA = static_cast<GLuint>(locations.pointA);
    auto const pointB = static_cast<GLuint>(locations.pointB);
    Ext::glEnableVertexAttribArray(pointA);
    Ext::glVertexAttribPointer(pointA, 2, GL_FLOAT, GL_FALSE, stride, nullptr);
    glVertexAttribDivisor(pointA, 1);
    Ext::glEnableVertexAttribArray(pointB);
    Ext::glVertexAttribPointer(pointB, 2, GL_FLOAT, GL_FALSE, stride,
                               reinterpret_cast<void*>(2 * sizeof(float))); // NOLINT(performance-no-int-to-ptr)
    glVertexAttribDivisor(pointB, 1);

    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(pointCount - 1));

    glVertexAttribDivisor(pointA, 0);
    glVertexAttribDivisor(pointB, 0);
    Ext::glDisableVertexAttribArray(pointA);
    Ext::glDisableVertexAttribArray(pointB);
}

void WaveformShader::buildFillGeometry(std::vector<float>& vertices, const std::vector<float>& samples, float centerY,
                                       float zeroY, float amplitude, float boundsX, float boundsWidth)
{
    if (samples.size() < 2)
        return;

    vertices.reserve(samples.size() * 2 * 4);

    float const xScale = boundsWidth / static_cast<float>(samples.size() - 1);

    for (size_t i = 0; i < samples.size(); ++i)
    {
        float const t = static_cast<float>(i) / static_cast<float>(samples.size() - 1);
        float const x = boundsX + (static_cast<float>(i) * xScale);
        float const yWave = centerY - (samples[i] * amplitude);

        // Top vertex (at waveform)
        vertices.push_back(x);
        vertices.push_back(yWave);
        vertices.push_back(1.0f); // v = 1 (top)
        vertices.push_back(t);    // u = t

        // Bottom vertex (at zero/baseline)
        vertices.push_back(x);
        vertices.push_back(zeroY);
        vertices.push_back(0.0f); // v = 0 (bottom)
        vertices.push_back(t);    // u = t
    }
}

bool WaveformShader::setup2DProjection(juce::OpenGLContext& context, juce::OpenGLExtensionFunctions& ext,
                                       GLint projectionLoc)
{
    juce::ignoreUnused(ext);
    auto const* target = context.getTargetComponent();
    if (!target)
        return false;

    auto const w = static_cast<float>(target->getWidth());
    auto const h = static_cast<float>(target->getHeight());
    if (w <= 0.0f || h <= 0.0f)
        return false;

    float projection[16] = {
        2.0f / w, 0.0f, 0.0f, 0.0f, 0.0f, -2.0f / h, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f, 0.0f, -1.0f, 1.0f, 0.0f, 1.0f,
    };
    juce::OpenGLExtensionFunctions::glUniformMatrix4fv(projectionLoc, 1, juce::gl::GL_FALSE, projection);
    return true;
}

bool WaveformShader::checkGLError([[maybe_unused]] const char* location)
{
    using namespace juce::gl;

    GLenum const error = glGetError();
    if (error == GL_NO_ERROR)
        return true;

    [[maybe_unused]] const char* errorStr = "Unknown error";
    switch (error)
    {
        case GL_INVALID_ENUM:
            errorStr = "GL_INVALID_ENUM";
            break;
        case GL_INVALID_VALUE:
            errorStr = "GL_INVALID_VALUE";
            break;
        case GL_INVALID_OPERATION:
            errorStr = "GL_INVALID_OPERATION";
            break;
        case GL_INVALID_FRAMEBUFFER_OPERATION:
            errorStr = "GL_INVALID_FRAMEBUFFER_OPERATION";
            break;
        case GL_OUT_OF_MEMORY:
            errorStr = "GL_OUT_OF_MEMORY";
            break;
        default:
            break;
    }

    DBG("OpenGL error at " << location << ": " << errorStr << " (0x"
                           << juce::String::toHexString(static_cast<int>(error)) << ")");

    // Clear any remaining errors
    while (glGetError() != GL_NO_ERROR)
    {
    }

    return false;
}

bool WaveformShader::renderPolyline(juce::OpenGLContext& context, std::span<const juce::Point<float>> points,
                                    const ShaderRenderParams& params)
{
    juce::ignoreUnused(context, points, params);
    return false;
}
#endif

} // namespace multiscoper
