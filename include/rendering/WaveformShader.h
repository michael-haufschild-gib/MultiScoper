/*
    MultiScoper - Waveform Shader Base Class
    Abstract base for GPU-accelerated waveform rendering shaders
*/

#pragma once

#include "rendering/TraceBand.h"

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>
#if MULTISCOPER_ENABLE_OPENGL
    #include <juce_opengl/juce_opengl.h>
#endif
#include <span>
#include <vector>

namespace multiscoper
{

/**
 * Information about a shader for UI display
 */
struct ShaderInfo
{
    juce::String id;          // Unique identifier (e.g., "basic")
    juce::String displayName; // Human-readable name (e.g., "Basic")
    juce::String description; // Brief description for tooltips
};

/**
 * Parameters passed to shader for rendering
 */
struct ShaderRenderParams
{
    juce::Colour colour;
    float opacity = 1.0f;
    float lineWidth = 1.5f;
    juce::Rectangle<float> bounds;
    bool isStereo = false;
    float verticalScale = 1.0f;   // Vertical scale factor (includes auto-scale)
    float time = 0.0f;            // Time in seconds for animation
    float shaderIntensity = 1.0f; // Intensity multiplier for shader effects (e.g. glow)
};

/**
 * Abstract base class for waveform rendering shaders.
 * Derive from this class to create custom GPU-accelerated waveform visualizations.
 */
class WaveformShader
{
public:
    virtual ~WaveformShader() = default;

    // Shader identification
    [[nodiscard]] virtual juce::String getId() const = 0;
    [[nodiscard]] virtual juce::String getDisplayName() const = 0;
    [[nodiscard]] virtual juce::String getDescription() const = 0;

    /**
     * Get shader info for UI display
     */
    [[nodiscard]] ShaderInfo getInfo() const
    {
        return {.id = getId(), .displayName = getDisplayName(), .description = getDescription()};
    }

#if MULTISCOPER_ENABLE_OPENGL
    /**
     * Compile the shader program
     * @param context The OpenGL context to compile for
     * @return true if compilation succeeded
     */
    virtual bool compile(juce::OpenGLContext& context) = 0;

    /**
     * Release OpenGL resources
     * @param context The OpenGL context (must be active when called)
     */
    virtual void release(juce::OpenGLContext& context) = 0;

    /**
     * Check if shader is compiled and ready to use
     */
    [[nodiscard]] virtual bool isCompiled() const = 0;

    /**
     * Render waveform samples using this shader
     * @param context The OpenGL context
     * @param channel1 First channel samples (or mono)
     * @param channel2 Second channel samples (nullptr for mono)
     * @param params Rendering parameters (colour, bounds, etc.)
     */
    virtual void render(juce::OpenGLContext& context, const std::vector<float>& channel1,
                        const std::vector<float>* channel2, const ShaderRenderParams& params) = 0;

    /**
     * Draw a screen-space polyline (the goniometer's XY trace) in this shader's style.
     * @return false when this shader has no polyline mode; the caller then falls back
     *         to the basic shader.
     */
    virtual bool renderPolyline(juce::OpenGLContext& context, std::span<const juce::Point<float>> points,
                                const ShaderRenderParams& params);
#endif

    /**
     * Fallback software rendering when OpenGL is not available
     * Default implementation draws a simple line path
     */
    virtual void renderSoftware(juce::Graphics& g, const std::vector<float>& channel1,
                                const std::vector<float>* channel2, const ShaderRenderParams& params);

    /**
     * Software counterpart of renderPolyline: strokes the trace in the oscillator colour
     * with a soft halo, so the goniometer reads the same in both render modes.
     */
    virtual void renderPolylineSoftware(juce::Graphics& g, std::span<const juce::Point<float>> points,
                                        const ShaderRenderParams& params);

protected:
    WaveformShader() = default;

    /// One channel's trace, ready for software strokes of any width (see TraceBand).
    [[nodiscard]] static TraceBand channelBand(juce::Graphics& g, const std::vector<float>& samples, float centerY,
                                               float amplitude, const ShaderRenderParams& params);

    /// One channel's trace as a path: samples spread across the bounds' width around centerY.
    [[nodiscard]] static juce::Path channelPath(const std::vector<float>& samples, float centerY, float amplitude,
                                                float boundsX, float boundsWidth);

    /**
     * Stroke a software path that is not a function of x (the goniometer's XY trace): fills
     * JUCE's stroke outline of path once. CoreGraphics (macOS) double-covers a translucent
     * strokePath at each joint, so glows would show bright dots along the trace; a filled outline
     * does not. Time-domain traces use channelBand, which is far cheaper for dense traces.
     */
    static void strokeTrace(juce::Graphics& g, const juce::Path& path, const juce::PathStrokeType& type);

    /// Call draw(samples, centerY, amplitude) for each channel in its lane: one lane, or two when stereo.
    template <typename Draw>
    static void forEachChannel(const std::vector<float>& channel1, const std::vector<float>* channel2,
                               const ShaderRenderParams& params, Draw&& draw)
    {
        if (channel1.size() < 2)
            return;
        float centerY1 = 0.0f;
        float centerY2 = 0.0f;
        float amp1 = 0.0f;
        float amp2 = 0.0f;
        calculateStereoLayout(params, channel2, params.bounds.getHeight(), centerY1, centerY2, amp1, amp2);
        draw(channel1, centerY1, amp1);
        if (params.isStereo && channel2 != nullptr && channel2->size() >= 2)
            draw(*channel2, centerY2, amp2);
    }

#if MULTISCOPER_ENABLE_OPENGL
    /**
     * Common OpenGL resources shared by all waveform shaders.
     * Shader-specific subclasses extend this with extra uniform locations.
     */
    struct WaveformGLResources
    {
        std::unique_ptr<juce::OpenGLShaderProgram> program;
        GLuint vao = 0;
        GLuint vbo = 0;
        bool compiled = false;

        WaveformGLResources() = default;
        ~WaveformGLResources() = default;
        WaveformGLResources(const WaveformGLResources&) = delete;
        WaveformGLResources& operator=(const WaveformGLResources&) = delete;
        WaveformGLResources(WaveformGLResources&&) = delete;
        WaveformGLResources& operator=(WaveformGLResources&&) = delete;

        GLint projectionLoc = -1;
        GLint baseColorLoc = -1;
        GLint opacityLoc = -1;
    };

    /**
     * Compile a waveform shader from BinaryData resources.
     * Loads vertex/fragment source from BinaryData, compiles, links,
     * resolves common uniforms (projection, baseColor, opacity), and generates VAO/VBO.
     * @return true if successful; on failure, gl is left in uncompiled state.
     */
    static bool compileFromBinaryData(WaveformGLResources& gl, juce::OpenGLContext& context, const char* vertData,
                                      int vertSize, const char* fragData, int fragSize, const juce::String& shaderName);

    /**
     * Release common GL resources (VAO, VBO, program).
     * Safe to call even if not compiled.
     */
    static void releaseGLResources(WaveformGLResources& gl);

    /**
     * Helper to compile vertex and fragment shaders
     * @return true if successful
     */
    static bool compileShaderProgram(juce::OpenGLShaderProgram& program, const char* vertexSource,
                                     const char* fragmentSource);

    /// Attribute and uniform locations of a program built on stroke.vert.
    struct StrokeLocations
    {
        GLint pointA = -1;
        GLint pointB = -1;
        GLint halfWidth = -1;
    };

    /// Look up the stroke.vert locations in a linked program; false when any is missing.
    [[nodiscard]] static bool resolveStrokeLocations(const WaveformGLResources& gl, StrokeLocations& locations);

    /// Append the screen position (x, y) of each sample, spread evenly across the bounds' width.
    static void buildStrokePoints(std::vector<float>& points, const std::vector<float>& samples, float centerY,
                                  float amplitude, float boundsX, float boundsWidth);

    /// Append the points (x, y) of a screen-space polyline.
    static void buildStrokePoints(std::vector<float>& points, std::span<const juce::Point<float>> polyline);

    /**
     * GL state for strokes. Every fragment writes its distance from its segment as depth and the
     * depth test keeps the smallest, so each pixel is shaded by the segment nearest to it: sharp
     * turns and ends come out round instead of folding over. Blending is off; the stroke shaders
     * output what their glow would have added up to. The target must have a depth buffer cleared
     * to 1 (RenderEngine's waveform framebuffer is cleared for each trace).
     */
    static void beginStrokes();
    static void endStrokes();

    /**
     * Draw the polyline in points (x, y pairs) with a stroke.vert program in use and its VAO and
     * VBO bound: one instanced quad per segment, reaching halfWidth to each side and past each end.
     */
    static void drawStroke(const StrokeLocations& locations, const std::vector<float>& points, float halfWidth);

    /**
     * Helper to build a triangle strip for filling the area under the waveform.
     * Creates geometry extending from the waveform line down to y=0 (relative to center).
     */
    static void buildFillGeometry(std::vector<float>& vertices, const std::vector<float>& samples, float centerY,
                                  float zeroY, // The Y coordinate to fill down/up to
                                  float amplitude, float boundsX, float boundsWidth);

    /**
     * Helper to check and log OpenGL errors
     * @param location Description of where the check is being made
     * @return true if no errors were found
     */
    static bool checkGLError(const char* location);

    /**
     * Helper to compute and set orthographic 2D projection matrix.
     * @return false if the component has zero dimensions (skip rendering)
     */
    static bool setup2DProjection(juce::OpenGLContext& context, juce::OpenGLExtensionFunctions& ext,
                                  GLint projectionLoc);

#endif

    /**
     * Lane centre and pixels per unit sample value for each channel, from the shared
     * WaveformLanes mapping, so every shader draws a level where the software path,
     * trigger line, axis labels and crosshair readout say it is. channel2 values equal
     * channel1's for a single-lane view.
     */
    static void calculateStereoLayout(const ShaderRenderParams& params, const std::vector<float>* channel2,
                                      float height, float& centerY1, float& centerY2, float& amp1, float& amp2);
};

} // namespace multiscoper
