/*
    MultiScoper - Trails Effect Implementation
*/

#include "rendering/effects/TrailsEffect.h"

#include <algorithm>
#include <cmath>

#if MULTISCOPER_ENABLE_OPENGL

namespace multiscoper
{

using namespace juce::gl;

// Layers are straight alpha: rgb is colour, alpha is coverage. The trail keeps its colour and
// loses coverage; the live trace goes over it.
static const char* trailsFragmentShader = R"(
    #version 330 core
    uniform sampler2D currentTexture;
    uniform sampler2D historyTexture;
    uniform float fade;
    uniform float trailOpacity;

    in vec2 vTexCoord;
    out vec4 fragColor;

    void main()
    {
        vec4 current = texture(currentTexture, vTexCoord);
        vec4 trail = texture(historyTexture, vTexCoord);

        float trailAlpha = trail.a * fade * trailOpacity * (1.0 - current.a);
        float alpha = current.a + trailAlpha;
        vec3 light = current.rgb * current.a + trail.rgb * trailAlpha;

        // Coverage this small shows nothing; dividing by it would only amplify rounding
        fragColor = alpha > 1.0 / 4096.0 ? vec4(light / alpha, alpha) : vec4(0.0);
    }
)";

TrailsEffect::TrailsEffect() {}

TrailsEffect::~TrailsEffect() = default;

bool TrailsEffect::compile(juce::OpenGLContext& context)
{
    if (compiled_)
        return true;

    // Short-circuit if a prior attempt failed so we don't retry every frame.
    if (hasCompileFailedPermanently())
        return false;

    shader_ = std::make_unique<juce::OpenGLShaderProgram>(context);

    if (!compileEffectShader(*shader_, trailsFragmentShader))
    {
        DBG("TrailsEffect: Failed to compile shader");
        shader_.reset();
        markCompileFailed();
        return false;
    }

    currentTextureLoc_ = shader_->getUniformIDFromName("currentTexture");
    historyTextureLoc_ = shader_->getUniformIDFromName("historyTexture");
    fadeLoc_ = shader_->getUniformIDFromName("fade");
    trailOpacityLoc_ = shader_->getUniformIDFromName("trailOpacity");

    if (currentTextureLoc_ < 0 || historyTextureLoc_ < 0 || fadeLoc_ < 0 || trailOpacityLoc_ < 0)
    {
        DBG("TrailsEffect: Missing uniforms");
        shader_.reset();
        markCompileFailed();
        return false;
    }

    compiled_ = true;
    DBG("TrailsEffect: Compiled successfully");
    return true;
}

void TrailsEffect::release(juce::OpenGLContext& context)
{
    juce::ignoreUnused(context);
    shader_.reset();
    compiled_ = false;
    resetCompileFailed();
}

bool TrailsEffect::isCompiled() const { return compiled_; }

float TrailsEffect::coverageLeftAfter(float decay, float deltaTime)
{
    float const leftPerFrame = std::clamp(1.0f - decay, 0.0f, 1.0f);
    return std::pow(leftPerFrame, std::max(deltaTime, 0.0f) * kDecayFrameRate);
}

float TrailsEffect::secondsToFadeOut(float decay)
{
    constexpr float kInvisible = 1.0f / 255.0f;
    float const leftPerFrame = std::clamp(1.0f - decay, 0.0f, 1.0f);
    // Gone in one step, or never fading (then nothing changes once frames stop)
    if (leftPerFrame <= kInvisible || leftPerFrame >= 1.0f)
        return 0.0f;
    // leftPerFrame^(t * rate) = kInvisible  =>  t = ln(kInvisible) / (rate * ln(leftPerFrame))
    return std::log(kInvisible) / (kDecayFrameRate * std::log(leftPerFrame));
}

void TrailsEffect::drawPass(Framebuffer& target, Framebuffer& source, Framebuffer& history, FramebufferPool& pool,
                            float fade, float trailOpacity)
{
    target.bind();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    shader_->use();
    source.bindTexture(0);
    juce::OpenGLExtensionFunctions::glUniform1i(currentTextureLoc_, 0);
    history.bindTexture(1);
    juce::OpenGLExtensionFunctions::glUniform1i(historyTextureLoc_, 1);
    juce::OpenGLExtensionFunctions::glUniform1f(fadeLoc_, fade);
    juce::OpenGLExtensionFunctions::glUniform1f(trailOpacityLoc_, trailOpacity);

    pool.renderFullscreenQuad();

    glActiveTexture(GL_TEXTURE0);
    target.unbind();
}

void TrailsEffect::apply(juce::OpenGLContext& context, Framebuffer* source, Framebuffer* destination,
                         FramebufferPool& pool, float deltaTime)
{
    // Without a history there is no trail: pass the frame through
    juce::ignoreUnused(context, deltaTime);
    if (!compiled_ || !source || !destination)
        return;
    drawPass(*destination, *source, *source, pool, 0.0f, 0.0f);
}

void TrailsEffect::applyWithHistory(juce::OpenGLContext& context, Framebuffer* source, Framebuffer* history,
                                    Framebuffer* nextHistory, Framebuffer* destination, FramebufferPool& pool,
                                    float deltaTime)
{
    juce::ignoreUnused(context);
    if (!compiled_ || !source || !history || !nextHistory || !destination)
        return;

    float const fade = coverageLeftAfter(settings_.decay, deltaTime);

    // The history keeps the whole trail; only the frame shown draws it at the trail's opacity,
    // so the opacity does not compound frame after frame
    drawPass(*nextHistory, *source, *history, pool, fade, 1.0f);
    drawPass(*destination, *source, *history, pool, fade, settings_.opacity);
}

} // namespace multiscoper

#endif // MULTISCOPER_ENABLE_OPENGL
