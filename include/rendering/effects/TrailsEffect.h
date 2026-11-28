/*
    MultiScoper - Trails Effect
    Creates persistence/motion blur effect using history buffer
*/

#pragma once

#include "PostProcessEffect.h"
#include "rendering/VisualConfiguration.h"

#include <memory>

#if MULTISCOPER_ENABLE_OPENGL

namespace multiscoper
{

/**
 * Trails post-processing effect: phosphor-style persistence.
 *
 * Layers are straight alpha (rgb is colour, alpha is coverage). The history holds where the trace
 * has been; each frame it loses coverage at a rate set per unit of time, so a trail lasts as long
 * at 30 fps as at 120 fps, and the live trace is drawn over it. The trail's opacity applies only
 * to the frame shown, never to the history, so it does not compound from frame to frame.
 * Requires two history FBOs from WaveformRenderState.
 */
class TrailsEffect : public PostProcessEffect
{
public:
    /// Create a trails effect with default settings.
    TrailsEffect();
    ~TrailsEffect() override;

    [[nodiscard]] juce::String getId() const override { return "trails"; }
    [[nodiscard]] juce::String getDisplayName() const override { return "Trails"; }

    /// Compile the trails blending shader program.
    bool compile(juce::OpenGLContext& context) override;
    /// Release the shader program.
    void release(juce::OpenGLContext& context) override;
    [[nodiscard]] bool isCompiled() const override;

    void apply(juce::OpenGLContext& context, Framebuffer* source, Framebuffer* destination, FramebufferPool& pool,
               float deltaTime) override;

    /**
     * Draw one frame of trails over the history the RenderEngine keeps per waveform.
     * Writes the next frame's history into `nextHistory` and the frame shown into
     * `destination`; the caller then swaps `history` and `nextHistory`.
     */
    void applyWithHistory(juce::OpenGLContext& context, Framebuffer* source, Framebuffer* history,
                          Framebuffer* nextHistory, Framebuffer* destination, FramebufferPool& pool, float deltaTime);

    /// Frame rate TrailSettings::decay is given at: it is the fraction of coverage lost per 1/60 s.
    static constexpr float kDecayFrameRate = 60.0f;

    /// Fraction of a trail's coverage left after `deltaTime` seconds at `decay` per 1/60 s.
    [[nodiscard]] static float coverageLeftAfter(float decay, float deltaTime);

    /// Seconds a trail at `decay` per 1/60 s keeps changing on screen: until its coverage is
    /// below one 8-bit step (1/255). Zero when it clears in one step or never fades (decay 0).
    [[nodiscard]] static float secondsToFadeOut(float decay);

    /**
     * Configure the trails effect.
     */
    void setSettings(const TrailSettings& settings) { settings_ = settings; }
    [[nodiscard]] const TrailSettings& getSettings() const { return settings_; }

private:
    void drawPass(Framebuffer& target, Framebuffer& source, Framebuffer& history, FramebufferPool& pool, float fade,
                  float trailOpacity);

    TrailSettings settings_;
    std::unique_ptr<juce::OpenGLShaderProgram> shader_;

    GLint currentTextureLoc_ = -1;
    GLint historyTextureLoc_ = -1;
    GLint fadeLoc_ = -1;
    GLint trailOpacityLoc_ = -1;

    bool compiled_ = false;
};

} // namespace multiscoper

#endif // MULTISCOPER_ENABLE_OPENGL
