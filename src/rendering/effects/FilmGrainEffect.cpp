/*
    MultiScoper - Film Grain Effect Implementation
*/

#include "rendering/effects/FilmGrainEffect.h"

#if MULTISCOPER_ENABLE_OPENGL

namespace multiscoper
{

// Film grain fragment shader using procedural noise
static const char* filmGrainFragmentShader = R"(
    #version 330 core
    uniform sampler2D sourceTexture;
    uniform float intensity;
    uniform float time;
    uniform vec2 resolution;

    in vec2 vTexCoord;
    out vec4 fragColor;

    // High-quality hash (Gold Noise logic or similar)
    float hash(vec2 p)
    {
        vec3 p3 = fract(vec3(p.xyx) * .1031);
        p3 += dot(p3, p3.yzx + 33.33);
        return fract((p3.x + p3.y) * p3.z);
    }

    void main()
    {
        vec4 color = texture(sourceTexture, vTexCoord);
        
        // Calculate luminance
        float luma = dot(color.rgb, vec3(0.2126, 0.7152, 0.0722));

        // Generate noise
        // Use large coordinates to avoid pattern repetition
        float noise = hash(vTexCoord * resolution + time * 100.0);

        // Film Grain logic:
        // 1. Gaussian-ish distribution (approx by summing uniform noise? or just use uniform)
        // Uniform is fine for this scale.
        
        // 2. Luminance response:
        // Grain is most visible in mid-tones, less in black (no signal) and white (saturation).
        // Parabolic curve 4x(1 - x) on the clamped luma: HDR glow above 1 is white and has no
        // grain (unclamped, the curve turns large and negative there and the grain explodes).
        float level = clamp(luma, 0.0, 1.0);
        float response = level * (1.0 - level) * 4.0;
        
        // 3. Soft Light / Overlay Blending
        // Standard additive grain lifts blacks. We want to preserve blacks.
        // Simple "Soft Additive": color + grain * color
        // Or "Overlay":
        
        float noiseVal = (noise - 0.5) * 2.0; // -1 to 1
        vec3 grain = vec3(noiseVal) * intensity * response;
        
        // Apply using a "Soft Light" approximation that respects brightness
        // mix(color, color + grain, ...)
        // We use the luminance itself to mask the grain in dark areas further
        
        vec3 result = color.rgb + color.rgb * grain * 2.0;
        
        fragColor = vec4(result, color.a);
    }
)";

FilmGrainEffect::FilmGrainEffect() = default;

FilmGrainEffect::~FilmGrainEffect() = default;

const char* FilmGrainEffect::getFragmentSource() const { return filmGrainFragmentShader; }

bool FilmGrainEffect::resolveUniforms()
{
    intensityLoc_ = shader_->getUniformIDFromName("intensity");
    timeLoc_ = shader_->getUniformIDFromName("time");
    resolutionLoc_ = shader_->getUniformIDFromName("resolution");

    return intensityLoc_ >= 0 && timeLoc_ >= 0 && resolutionLoc_ >= 0;
}

void FilmGrainEffect::setUniforms(const Framebuffer& source, float deltaTime)
{
    // Advance the time accumulator used by the shader's noise offset. Bounding
    // at 10000.0 keeps the float inputs the shader multiplies by 100.0 well
    // within single-precision resolution (~1e6 max), which is what matters for
    // the hash output — the wrap itself is imperceptible because the grain
    // has no frame-to-frame temporal coherence to disrupt.
    accumulatedTime_ += deltaTime * std::max(settings_.speed, 0.0f);
    if (accumulatedTime_ > 10000.0f)
        accumulatedTime_ = std::fmod(accumulatedTime_, 10000.0f);

    // Clamp intensity to the documented [0, 0.5] range so a malformed preset
    // or a stray value in state cannot drive the shader into a near-solid
    // noise overlay.
    float const clampedIntensity = juce::jlimit(0.0f, 0.5f, settings_.intensity);
    juce::OpenGLExtensionFunctions::glUniform1f(intensityLoc_, clampedIntensity);
    juce::OpenGLExtensionFunctions::glUniform1f(timeLoc_, accumulatedTime_);
    juce::OpenGLExtensionFunctions::glUniform2f(resolutionLoc_, static_cast<float>(source.width),
                                                static_cast<float>(source.height));
}

} // namespace multiscoper

#endif // MULTISCOPER_ENABLE_OPENGL
