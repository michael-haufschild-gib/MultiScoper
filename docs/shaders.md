# Shader Development Guide

**Purpose**: Adding GPU-accelerated waveform shaders to MultiScoper.
**Tech Stack**: C++20, JUCE 9.0.6 OpenGL, GLSL 3.30 Core (no legacy translation)

## Quick Reference

```
Files to create:
  include/rendering/shaders/MyShader.h
  src/rendering/shaders/MyShader.cpp

Files to modify:
  src/rendering/ShaderRegistry.cpp  (register the shader)
  CMakeLists.txt                    (add source file)
```

## Architecture Overview

```
ShaderRegistry (singleton)
    ├── registerBuiltInShaders()     ← Register your shader here
    ├── compileAll(context)          ← Called when OpenGL ready
    └── releaseAll(context)          ← Called when context closing

WaveformShader (abstract base)
    ├── getId()                      ← Unique identifier
    ├── getDisplayName()             ← UI display name
    ├── getDescription()             ← Tooltip text
    ├── compile(context)             ← Initialize OpenGL resources
    ├── release(context)             ← Clean up resources
    ├── isCompiled()                 ← Check if ready
    ├── render(context, ...)         ← GPU rendering
    └── renderSoftware(g, ...)       ← CPU fallback (REQUIRED)

WaveformGLRenderer
    └── renderWaveform(data)         ← Calls your shader's render()
```

## JUCE 9 OpenGL Specifics

### GLSL Syntax Requirements

**CRITICAL**: Use modern **GLSL 3.30 Core** syntax. OpenGLLifecycleManager::configureContext requests OpenGL 3.3 with the core profile (`setPreferredVersion({3, 3})` + `setPreferredProfile(core)`; macOS serves 4.1 core). JUCE 9's default desktop profile is compatibility, which macOS maps to a legacy 2.1 context where every `#version 330` shader fails, so the core profile request is required. Do **NOT** use legacy keywords like `attribute`, `varying`, or `gl_FragColor`. Do not rely on JUCE's translation helpers for new shaders.

```cpp
// CORRECT: Modern GLSL 3.30 Core syntax
static const char* vertexShader = R"(
    #version 330 core
    in vec2 position;              // 'in' for attributes
    in float myAttribute;
    
    uniform mat4 projection;
    
    out float vMyVarying;          // 'out' for varyings to fragment shader

    void main() {
        gl_Position = projection * vec4(position, 0.0, 1.0);
        vMyVarying = myAttribute;
    }
)";

static const char* fragmentShader = R"(
    #version 330 core
    in float vMyVarying;           // 'in' for varyings from vertex shader
    
    uniform vec4 baseColor;
    
    out vec4 fragColor;            // Custom output variable required

    void main() {
        fragColor = baseColor;     // Assign to output variable
    }
)";
```

### OpenGL 3.2 Core Profile (macOS)

macOS requires OpenGL 3.2 Core Profile, which mandates VAOs. Always:

1. Create VAO with `glGenVertexArrays()`
2. Bind VAO before any vertex operations
3. Delete VAO on release

```cpp
// In compile():
context.extensions.glGenVertexArrays(1, &gl_->vao);
context.extensions.glGenBuffers(1, &gl_->vbo);

// In render():
ext.glBindVertexArray(gl_->vao);
ext.glBindBuffer(GL_ARRAY_BUFFER, gl_->vbo);
// ... vertex attribute setup and draw calls ...
ext.glBindVertexArray(0);

// In release():
ext.glDeleteBuffers(1, &gl_->vbo);
ext.glDeleteVertexArrays(1, &gl_->vao);
```

### Using JUCE's OpenGL Extensions

Access OpenGL functions through `context.extensions`:

```cpp
auto& ext = context.extensions;
ext.glGenVertexArrays(1, &vao);
ext.glBindBuffer(GL_ARRAY_BUFFER, vbo);
ext.glUniformMatrix4fv(loc, 1, GL_FALSE, matrix);
// etc.
```

For basic functions, use `juce::gl` namespace directly:

```cpp
using namespace juce::gl;
glEnable(GL_BLEND);
glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, instanceCount);
```

## How to Add a New Shader

### Step 1: Create Header

Create `include/rendering/shaders/MyShader.h`:

```cpp
/*
    MultiScoper - My Shader
    Brief description of the visual effect
*/

#pragma once

#include "rendering/WaveformShader.h"
#include <memory>

namespace multiscoper
{

class MyShader : public WaveformShader
{
public:
    MyShader();
    ~MyShader() override;

    // Identification (shown in UI shader selector)
    [[nodiscard]] juce::String getId() const override { return "my_shader"; }
    [[nodiscard]] juce::String getDisplayName() const override { return "My Shader"; }
    [[nodiscard]] juce::String getDescription() const override
    {
        return "Brief description for tooltip";
    }

#if MULTISCOPER_ENABLE_OPENGL
    bool compile(juce::OpenGLContext& context) override;
    void release(juce::OpenGLContext& context) override;
    [[nodiscard]] bool isCompiled() const override;

    void render(
        juce::OpenGLContext& context,
        const std::vector<float>& channel1,
        const std::vector<float>* channel2,
        const ShaderRenderParams& params
    ) override;
#endif

    void renderSoftware(
        juce::Graphics& g,
        const std::vector<float>& channel1,
        const std::vector<float>* channel2,
        const ShaderRenderParams& params
    ) override;

private:
#if MULTISCOPER_ENABLE_OPENGL
    struct GLResources;
    std::unique_ptr<GLResources> gl_;
#endif

    // Shader-specific parameters
    static constexpr float MY_PARAM = 1.0f;
};

} // namespace multiscoper
```

### Step 2: Write the Fragment Shader

Line shaders share `resources/shaders/stroke.vert`: it draws each segment of the trace as one
instanced quad and hands the fragment shader its position in the segment's frame. Create
`resources/shaders/my_shader.frag` and start it with the stroke distance:

```glsl
#version 330 core
in vec2 vLocal;
flat in float vLength;

// Distance from the segment in half-widths: 0 on it, 1 at the stroke's edge.
// Past either end it is the distance to that end, so caps and joins are round.
float strokeDistance()
{
    float beyondEnds = vLocal.x - clamp(vLocal.x, 0.0, vLength);
    return length(vec2(beyondEnds, vLocal.y));
}

uniform vec4 baseColor;
uniform float opacity;

out vec4 fragColor;

void main()
{
    float dist = strokeDistance();
    if (dist >= 1.0)
        discard;
    gl_FragDepth = dist; // Required: the segment nearest each pixel shades it

    // Your effect, as a function of dist. Blending is off for strokes, so output the
    // final (pre-multiplied) colour the pixel should have in the waveform framebuffer.
    float alpha = (1.0 - smoothstep(0.3, 1.0, dist)) * opacity * baseColor.a;
    fragColor = vec4(pow(baseColor.rgb, vec3(2.2)) * alpha, alpha);
}
```

Why depth: adjacent segment quads overlap at every join. Writing the distance as depth (with
`beginStrokes()`'s `GL_LESS` test) keeps, for each pixel, the fragment of the nearest segment,
so the result is exactly "shade by distance to the polyline": round joins and ends, no seams,
no fold-over at sharp turns, whatever the shading function.

Add the file to `juce_add_binary_data` in `CMakeLists.txt` (next to `stroke.vert`).

### Step 3: Create the Implementation

Create `src/rendering/shaders/MyShader.cpp`:

```cpp
#include "rendering/shaders/MyShader.h"

#include "BinaryData.h"

namespace multiscoper
{

#if MULTISCOPER_ENABLE_OPENGL
using namespace juce::gl;

struct MyShader::GLResources : WaveformShader::WaveformGLResources
{
    StrokeLocations stroke;
};
#endif

MyShader::MyShader()
#if MULTISCOPER_ENABLE_OPENGL
    : gl_(std::make_unique<GLResources>())
#endif
{
}

MyShader::~MyShader() = default;

#if MULTISCOPER_ENABLE_OPENGL
bool MyShader::compile(juce::OpenGLContext& context)
{
    // Compiles, links, resolves projection/baseColor/opacity and creates the VAO and VBO
    if (!compileFromBinaryData(*gl_, context, BinaryData::stroke_vert, BinaryData::stroke_vertSize,
                               BinaryData::my_shader_frag, BinaryData::my_shader_fragSize, "MyShader"))
        return false;

    if (!resolveStrokeLocations(*gl_, gl_->stroke))
    {
        releaseGLResources(*gl_);
        return false;
    }
    return true;
}

void MyShader::release(juce::OpenGLContext&) { releaseGLResources(*gl_); }

bool MyShader::isCompiled() const { return gl_->compiled; }

void MyShader::render(juce::OpenGLContext& context, const std::vector<float>& channel1,
                      const std::vector<float>* channel2, const ShaderRenderParams& params)
{
    if (!gl_->compiled || channel1.size() < 2)
        return;

    gl_->program->use();
    if (!setup2DProjection(context, context.extensions, gl_->projectionLoc))
        return;

    beginStrokes();
    juce::OpenGLExtensionFunctions::glUniform4f(gl_->baseColorLoc, params.colour.getFloatRed(),
                                                params.colour.getFloatGreen(), params.colour.getFloatBlue(),
                                                params.colour.getFloatAlpha());
    juce::OpenGLExtensionFunctions::glUniform1f(gl_->opacityLoc, params.opacity);
    juce::OpenGLExtensionFunctions::glBindVertexArray(gl_->vao);
    juce::OpenGLExtensionFunctions::glBindBuffer(GL_ARRAY_BUFFER, gl_->vbo);

    // The same lanes the software path, grid and readouts use
    float centerY1 = 0.0f, centerY2 = 0.0f, amp1 = 0.0f, amp2 = 0.0f;
    calculateStereoLayout(params, channel2, params.bounds.getHeight(), centerY1, centerY2, amp1, amp2);

    float const halfWidth = params.lineWidth * 4.0f; // Half the width of the glow geometry
    strokePoints_.clear();
    buildStrokePoints(strokePoints_, channel1, centerY1, amp1, params.bounds.getX(), params.bounds.getWidth());
    drawStroke(gl_->stroke, strokePoints_, halfWidth);

    if (params.isStereo && channel2 != nullptr && channel2->size() >= 2)
    {
        strokePoints_.clear();
        buildStrokePoints(strokePoints_, *channel2, centerY2, amp2, params.bounds.getX(), params.bounds.getWidth());
        drawStroke(gl_->stroke, strokePoints_, halfWidth);
    }

    juce::OpenGLExtensionFunctions::glBindBuffer(GL_ARRAY_BUFFER, 0);
    juce::OpenGLExtensionFunctions::glBindVertexArray(0);
    endStrokes();
}
#endif

void MyShader::renderSoftware(juce::Graphics& g, const std::vector<float>& channel1,
                              const std::vector<float>* channel2, const ShaderRenderParams& params)
{
    // REQUIRED: fallback when OpenGL is disabled
    WaveformShader::renderSoftware(g, channel1, channel2, params);
}

} // namespace multiscoper
```

Declare `struct GLResources; std::unique_ptr<GLResources> gl_; std::vector<float> strokePoints_;`
in the header's private section.

### Step 4: Register the Shader and Give It a Preset

Edit `src/rendering/ShaderRegistry.cpp`:

```cpp
#include "rendering/shaders/MyShader.h"  // Add include

void ShaderRegistry::registerBuiltInShaders()
{
    registerShaderType<BasicShader>();
    // ...
    registerShaderType<MyShader>();  // Add registration
}
```

Users reach a shader only through a visual preset; an oscillator stores its preset id, never a shader id.
In `include/rendering/VisualConfiguration.h` add a `ShaderType` value, map it to `"my_shader"` in
`shaderTypeToId`/`idToShaderType` (`src/rendering/VisualConfiguration.cpp`), and add a `my_shader`
style preset to `getPreset()` and `getAvailablePresets()`. `TraceStyles.EveryRegisteredShaderCanBeChosenThroughAPreset`
fails until you do.

### Step 5: Add the Source

Add `${CMAKE_SOURCE_DIR}/src/rendering/shaders/MyShader.cpp` to `cmake/Sources.cmake` next to
`BasicShader.cpp` (the plugin, tests and harness all build from that list).

### Step 6: Build and Test

```bash
cmake --preset dev
cmake --build --preset dev --target MultiScoper
```

## ShaderRenderParams Reference

Parameters passed to `render()` and `renderSoftware()`:

| Field | Type | Description |
|-------|------|-------------|
| `colour` | `juce::Colour` | Waveform color from oscillator settings |
| `opacity` | `float` | 0.0-1.0 transparency |
| `lineWidth` | `float` | Line thickness in pixels |
| `bounds` | `juce::Rectangle<float>` | Rendering area (screen coordinates) |
| `isStereo` | `bool` | True if stereo display mode |
| `verticalScale` | `float` | Vertical scale factor (includes auto-scale) |

## Helper Functions in WaveformShader Base Class

### Strokes: buildStrokePoints(), beginStrokes(), drawStroke(), endStrokes()

```cpp
// Screen position (x, y) of each sample, spread across the bounds' width
static void buildStrokePoints(std::vector<float>& points, const std::vector<float>& samples,
                              float centerY, float amplitude, float boundsX, float boundsWidth);
// A screen-space polyline (the goniometer trace)
static void buildStrokePoints(std::vector<float>& points, std::span<const juce::Point<float>> polyline);

static void beginStrokes(); // depth test LESS on, blending off
static void drawStroke(const StrokeLocations& locations, const std::vector<float>& points, float halfWidth);
static void endStrokes();
```

`drawStroke` uploads 2 floats per point and draws one instanced quad per segment: `pointA`
and `pointB` read the same buffer at offsets 0 and 1, and `stroke.vert` builds the quad from
`gl_VertexID`. The target must have a depth buffer cleared to 1; RenderEngine's waveform
framebuffer is cleared before each trace.

### compileShaderProgram()

Helper for basic shader compilation (without JUCE translation):

```cpp
static bool compileShaderProgram(
    juce::OpenGLShaderProgram& program,
    const char* vertexSource,
    const char* fragmentSource
);
```

### checkGLError()

Debug helper for OpenGL errors:

```cpp
static bool checkGLError(const char* location);
```

## Blending Modes for Effects

| Effect | Blend Function |
|--------|----------------|
| Normal transparency | `glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA)` |
| Additive (glow) | `glBlendFunc(GL_SRC_ALPHA, GL_ONE)` |
| Multiply | `glBlendFunc(GL_DST_COLOR, GL_ZERO)` |

## Decision Tree: Shader Effect Type

```
What visual effect do you want?
├── Solid color line
│   └── Use base renderSoftware() with custom color
├── Glowing/neon effect
│   └── Use additive blending + multiple passes
│       └── See BasicShader for reference
├── Gradient fill
│   └── Pass UV coordinates as varying
├── Textured effect
│   └── Add texture sampler uniform
└── Animated effect
    └── Pass time uniform, update each frame
```

## Common Mistakes

**GLSL Syntax**
- Use `in` not `attribute` for vertex inputs
- Use `out`/`in` not `varying` for shader communication
- Use custom output variable (e.g. `fragColor`) not `gl_FragColor`
- Use `texture()` not `texture2D` or `textureCube`

**OpenGL 3.2 Core (macOS)**
- Always create and bind VAO before vertex operations
- Use `context.extensions` for modern OpenGL functions
- Delete VAO and VBO in `release()`

**JUCE Integration**
- Do NOT use `translateVertexShaderToV3()` - write GLSL 3.30 directly
- Get component dimensions from `context.getTargetComponent()`
- Check `isCompiled()` before rendering

**Software Fallback**
- ALWAYS implement `renderSoftware()` to match the GL look - OpenGL may be disabled
- Inside `forEachChannel()`, build each channel once with `channelBand()` and fill
  `band.stroke(width)` for every pen (`band.ring(inner, outer)` for lines alongside the trace).
  `TraceBand` keeps the trace's extent per device-pixel column and makes each stroke one simple
  polygon of two vertices per column, so a glow of several pens stays cheap whatever the sample
  count and a translucent pen covers each pixel once.
- Never stroke the sample polyline (`Graphics::strokePath()` or `strokeTrace(channelPath(...))`):
  at two samples per pixel its outline has thousands of overlapping pieces that took CoreGraphics
  seconds a frame to fill, and CoreGraphics' own `strokePath` covers a translucent stroke twice at
  every joint. `strokeTrace()` is for paths that are not a function of x (the goniometer).
  `TraceBand.*` and `TraceStyles.TranslucentTracesLookTheSameOnTheNativeRenderer` catch both
- Software frames are paced by their paint time (ADR-019 rule 5), so a slow style lowers the frame
  rate rather than blocking the host's message thread

**Composite Alpha**
- The waveform FBO is composited with straight alpha (`SRC_ALPHA, ONE_MINUS_SRC_ALPHA`), so a fragment's
  alpha is how much of what is behind it shows through. A glow must fade its alpha to 0 by the stroke's edge;
  alpha 1 across the quad paints an opaque band (see `neon_glow.frag`)
- Alpha is coverage and must stay within [0, 1]. Brightness beyond full coverage goes into the colour
  (HDR, above 1), never into alpha: the FBO is RGBA16F, so alpha 5 is stored, subtracts what is behind
  the core and makes trails and bloom (which weigh light by coverage) burn the trace to white. `basic.frag`
  caps it; `neon_glow.frag` turns brightness into coverage

**Coordinate System**
- Projection maps (0,0) to top-left, (width,height) to bottom-right
- Use `params.bounds` for waveform area, not viewport dimensions
- `buildStrokePoints()` already adds the `boundsX` offset

## Debugging Tips

Add logging macro for release builds:
```cpp
#define MY_LOG(msg) std::cerr << "[MyShader] " << msg << std::endl
```

Check GL errors:
```cpp
GLenum err = glGetError();
if (err != GL_NO_ERROR)
    MY_LOG("GL error: " << err);
```

Log uniform locations after compilation:
```cpp
MY_LOG("projection=" << gl_->projectionLoc
       << ", baseColor=" << gl_->baseColorLoc);
```

---

## Example Shaders

### Reference: BasicShader

Location: `src/rendering/shaders/BasicShader.cpp`

Key features:
- Shared `stroke.vert`; shading is a function of the distance to the trace (`strokeDistance()`)
- A line anti-aliased over one pixel (`fwidth`) at `lineEdge` = 1 / `GLOW_WIDTH_FACTOR` of the quad
- A soft halo from the line's edge to the quad's edge, at `GLOW_INTENSITY` coverage next to the line,
  fading exponentially to 0 by the quad's edge; a faintly brighter centre (×1.25, not white)
- `renderSoftware` draws the same look: `GLOW_PASSES` nested strokes of `kHaloPassAlpha` out to
  `GLOW_WIDTH_FACTOR` line widths under the line

### Ideas for New Shaders

| Name | Effect | Key Technique |
|------|--------|---------------|
| ClassicShader | Simple solid line | Basic fragment, no effects |
| GradientShader | Vertical color gradient | UV-based color interpolation |
| RainbowShader | Hue varies along X | Pass X coordinate to fragment |
| PulseShader | Brightness animation | Time uniform |
| VUMeterShader | Amplitude-based color | Sample value as color input |
