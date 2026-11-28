/*
    MultiScoper - Bloom Effect
    Multi-pass bloom/glow effect for bright areas
*/

#pragma once

#include "PostProcessEffect.h"
#include "rendering/VisualConfiguration.h"

#include <memory>

#if MULTISCOPER_ENABLE_OPENGL

namespace multiscoper
{

/**
 * Bloom post-processing effect.
 * Creates a glow effect around bright areas using multi-pass Gaussian blur.
 */
class BloomEffect : public PostProcessEffect
{
public:
    /// Create a bloom effect with default settings.
    BloomEffect();
    ~BloomEffect() override;

    [[nodiscard]] juce::String getId() const override { return "bloom"; }
    [[nodiscard]] juce::String getDisplayName() const override { return "Bloom"; }

    /// Compile the bloom shader programs (prefilter, downsample, upsample, combine).
    bool compile(juce::OpenGLContext& context) override;
    /// Release all bloom shader programs and mip chain framebuffers.
    void release(juce::OpenGLContext& context) override;
    [[nodiscard]] bool isCompiled() const override;

    void apply(juce::OpenGLContext& context, Framebuffer* source, Framebuffer* destination, FramebufferPool& pool,
               float deltaTime) override;

    /**
     * Configure the bloom effect from VisualConfiguration.
     */
    void configure(const VisualConfiguration& config) override { settings_ = config.bloom; }

    /**
     * Configure the bloom effect directly.
     */
    void setSettings(const BloomSettings& settings) { settings_ = settings; }
    [[nodiscard]] const BloomSettings& getSettings() const { return settings_; }

private:
    /// Compile a single bloom pipeline stage. Returns true on success; on failure
    /// the caller is expected to invoke release() to clean up partial state.
    bool compilePrefilterStage(juce::OpenGLContext& context);
    bool compileDownsampleStage(juce::OpenGLContext& context);
    bool compileUpsampleStage(juce::OpenGLContext& context);
    bool compileCombineStage(juce::OpenGLContext& context);

    BloomSettings settings_;

    // Shaders
    std::unique_ptr<juce::OpenGLShaderProgram> prefilterShader_;
    GLint prefilterThreshLoc_ = -1;
    GLint prefilterSoftKneeLoc_ = -1;
    GLint prefilterResLoc_ = -1;

    std::unique_ptr<juce::OpenGLShaderProgram> downsampleShader_;
    GLint downsampleResLoc_ = -1;

    std::unique_ptr<juce::OpenGLShaderProgram> upsampleShader_;
    GLint upsampleFilterRadiusLoc_ = -1;
    GLint upsampleTexelSizeLoc_ = -1;

    std::unique_ptr<juce::OpenGLShaderProgram> combineShader_;
    GLint combineOriginalLoc_ = -1;
    GLint combineBloomLoc_ = -1;
    GLint combineIntensityLoc_ = -1;

    // Internal framebuffers for mip chain (pyramid)
    // mipChain_[0] is half res, [1] is quarter res, etc.
    std::vector<std::unique_ptr<Framebuffer>> mipChain_;
    static constexpr int kMaxMipLevels = BloomSettings::kMaxBlurLevels;

    bool compiled_ = false;
    int lastWidth_ = 0;
    int lastHeight_ = 0;

    void resizeMipChain(juce::OpenGLContext& context, int w, int h);
    /// Blur levels the glow sums (BloomSettings::downsampleSteps): each one doubles the halo's reach.
    [[nodiscard]] int blurLevels() const;
    void passPrefilter(Framebuffer* source, FramebufferPool& pool);
    void passDownsample(FramebufferPool& pool);
    void passUpsample(FramebufferPool& pool);
    void passCombine(Framebuffer* source, Framebuffer* destination, FramebufferPool& pool);
};

} // namespace multiscoper

#endif // MULTISCOPER_ENABLE_OPENGL
