/*
    MultiScoper - Render Bootstrapper Implementation
*/

#include "rendering/subsystems/RenderBootstrapper.h"

#include <juce_core/juce_core.h>

namespace multiscoper
{

using namespace juce::gl;

// Blit shader for final output to screen
static const char* blitVertexShader = R"(
    #version 330 core
    in vec2 position;
    in vec2 texCoord;
    out vec2 vTexCoord;
    void main() {
        gl_Position = vec4(position, 0.0, 1.0);
        vTexCoord = texCoord;
    }
)";

static const char* blitFragmentShader = R"(
    #version 330 core
    uniform sampler2D sourceTexture;
    in vec2 vTexCoord;
    out vec4 fragColor;

    // Display-referred tone map: every colour with all channels <= 1 passes through
    // unchanged, so theme and oscillator colours (white backgrounds included) leave
    // the GPU exactly as the software renderer paints them. HDR glow/bloom keeps its
    // hue and blooms towards white instead of clipping per channel (which would
    // shift the hue), continuously from peak = 1.
    vec3 toneMap(vec3 x) {
        x = max(x, 0.0);
        float peak = max(max(x.r, x.g), x.b);
        if (peak <= 1.0)
            return x;
        float bleed = 1.0 - 1.0 / peak;
        return mix(x / peak, vec3(1.0), bleed * bleed);
    }

    // Simple hash for dithering
    float random(vec2 p) {
        return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);
    }

    void main() {
        vec4 color = texture(sourceTexture, vTexCoord);
        vec3 hdrColor = color.rgb;

        // 1. Tone mapping (HDR -> LDR), highlights only
        vec3 mapped = toneMap(hdrColor);

        // 2. Encode with the gamma every input was decoded with (rendering/ColorSpace.h)
        mapped = pow(mapped, vec3(1.0 / 2.2));

        // 3. Dithering
        // Prevents banding in dark gradients on 8-bit displays
        mapped += (random(gl_FragCoord.xy) - 0.5) * (1.0 / 255.0);

        fragColor = vec4(mapped, color.a);
    }
)";

// Simple pass-through shader for compositing into the scene FBO while staying in linear HDR space
static const char* compositeFragmentShader = R"(
    #version 330 core
    uniform sampler2D sourceTexture;
    in vec2 vTexCoord;
    out vec4 fragColor;

    void main() {
        fragColor = texture(sourceTexture, vTexCoord);
    }
)";

RenderBootstrapper::RenderBootstrapper() {}

RenderBootstrapper::~RenderBootstrapper() {}

bool RenderBootstrapper::compileAndLink(juce::OpenGLShaderProgram& shader, const char* vertexSource,
                                        const char* fragmentSource, [[maybe_unused]] const char* label)
{
    if (!shader.addVertexShader(vertexSource) || !shader.addFragmentShader(fragmentSource))
    {
        DBG("RenderBootstrapper: Failed to compile " << label << " shader: " << shader.getLastError());
        return false;
    }

    GLuint const programID = shader.getProgramID();
    juce::gl::glBindAttribLocation(programID, 0, "position");
    juce::gl::glBindAttribLocation(programID, 1, "texCoord");

    if (!shader.link())
    {
        DBG("RenderBootstrapper: Failed to link " << label << " shader: " << shader.getLastError());
        return false;
    }

    return true;
}

bool RenderBootstrapper::initialize(juce::OpenGLContext& context)
{
    blitShader_ = std::make_unique<juce::OpenGLShaderProgram>(context);
    if (!compileAndLink(*blitShader_, blitVertexShader, blitFragmentShader, "blit"))
        return false;

    blitTextureLoc_ = blitShader_->getUniformIDFromName("sourceTexture");
    DBG("RenderBootstrapper: Blit shader compiled, sourceTexture uniform=" << blitTextureLoc_);

    compositeShader_ = std::make_unique<juce::OpenGLShaderProgram>(context);
    if (!compileAndLink(*compositeShader_, blitVertexShader, compositeFragmentShader, "composite"))
    {
        blitShader_.reset();
        return false;
    }

    compositeTextureLoc_ = compositeShader_->getUniformIDFromName("sourceTexture");
    DBG("RenderBootstrapper: Composite shader compiled, sourceTexture uniform=" << compositeTextureLoc_);

    return true;
}

void RenderBootstrapper::shutdown(juce::OpenGLContext& /*context*/)
{
    blitShader_.reset();
    compositeShader_.reset();
    blitTextureLoc_ = -1;
    compositeTextureLoc_ = -1;
}

} // namespace multiscoper
