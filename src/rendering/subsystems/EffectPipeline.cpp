/*
    MultiScoper - Effect Pipeline Implementation
*/

#include "rendering/subsystems/EffectPipeline.h"

#include "rendering/effects/BloomEffect.h"
#include "rendering/effects/ChromaticAberrationEffect.h"
#include "rendering/effects/ColorGradeEffect.h"
#include "rendering/effects/FilmGrainEffect.h"
#include "rendering/effects/RadialBlurEffect.h"
#include "rendering/effects/TiltShiftEffect.h"
#include "rendering/effects/TrailsEffect.h"
#include "rendering/effects/VignetteEffect.h"
#include "rendering/subsystems/RenderStats.h" // For logging macros

namespace multiscoper
{

EffectPipeline::EffectPipeline()
    : fbPool_(std::make_unique<FramebufferPool>())
    , sceneFBO_(std::make_unique<Framebuffer>())
{
}

EffectPipeline::~EffectPipeline()
{
    // Debug assertion to catch missing shutdown() calls
    jassert(context_ == nullptr && "EffectPipeline::shutdown() must be called before destruction");
}

bool EffectPipeline::initialize(juce::OpenGLContext& context, int width, int height)
{
    context_ = &context;

    // Initialize framebuffer pool
    if (!fbPool_->initialize(context, width, height))
    {
        RE_LOG("EffectPipeline: Failed to initialize framebuffer pool");
        return false;
    }

    // Create scene FBO
    if (!sceneFBO_->create(context, width, height, 0, juce::gl::GL_RGBA16F, false))
    {
        RE_LOG("EffectPipeline: Failed to create scene FBO");
        fbPool_->shutdown(context);
        return false;
    }

    initializeEffects();

    return true;
}

void EffectPipeline::shutdown(juce::OpenGLContext& context)
{
    releaseEffects();
    sceneFBO_->destroy(context);
    fbPool_->shutdown(context);
    context_ = nullptr;
}

void EffectPipeline::resize(juce::OpenGLContext& context, int width, int height)
{
    fbPool_->resize(context, width, height);
    sceneFBO_->resize(context, width, height);
}

void EffectPipeline::createEffectInstances()
{
    auto const add = [this](std::unique_ptr<PostProcessEffect> effect) {
        auto const id = effect->getId();
        effects_[id] = std::move(effect);
    };

    add(std::make_unique<VignetteEffect>());
    add(std::make_unique<FilmGrainEffect>());
    add(std::make_unique<BloomEffect>());
    add(std::make_unique<TrailsEffect>());
    add(std::make_unique<TiltShiftEffect>());
    add(std::make_unique<ColorGradeEffect>());
    add(std::make_unique<ChromaticAberrationEffect>());
    add(std::make_unique<RadialBlurEffect>());
}

void EffectPipeline::buildEffectChain()
{
    effectChain_.clear();

    auto const configureVirtual = [](PostProcessEffect* e, const VisualConfiguration& c) { e->configure(c); };

    struct ChainEntry
    {
        const char* id;
        bool (*isEnabled)(const VisualConfiguration&);
    };
    static constexpr auto entries = std::to_array<ChainEntry>({
        {.id = "bloom", .isEnabled = [](const VisualConfiguration& c) { return c.bloom.enabled; }},
        {.id = "radial_blur", .isEnabled = [](const VisualConfiguration& c) { return c.radialBlur.enabled; }},
        {.id = "tilt_shift", .isEnabled = [](const VisualConfiguration& c) { return c.tiltShift.enabled; }},
        {.id = "color_grade", .isEnabled = [](const VisualConfiguration& c) { return c.colorGrade.enabled; }},
        {
            .id = "chromatic_aberration",
            .isEnabled = [](const VisualConfiguration& c) { return c.chromaticAberration.enabled; },
        },
        {.id = "vignette", .isEnabled = [](const VisualConfiguration& c) { return c.vignette.enabled; }},
        {.id = "film_grain", .isEnabled = [](const VisualConfiguration& c) { return c.filmGrain.enabled; }},
    });

    for (const auto& entry : entries)
        effectChain_.addStep({.effectId = entry.id, .isEnabled = entry.isEnabled, .configure = configureVirtual});
}

void EffectPipeline::initializeEffects()
{
    createEffectInstances();
    buildEffectChain();
}

void EffectPipeline::releaseEffects()
{
    if (context_ == nullptr)
    {
        effects_.clear();
        return;
    }

    for (auto& pair : effects_)
    {
        pair.second->release(*context_);
    }
    effects_.clear();
}

PostProcessEffect* EffectPipeline::getEffect(const juce::String& effectId)
{
    auto const it = effects_.find(effectId);
    if (it != effects_.end())
    {
        auto* effect = it->second.get();
        // LAZY EFFECT COMPILATION
        // Skip retry if a previous attempt already failed permanently — otherwise
        // we burn a shader compile + a log line every frame for a broken effect.
        if (effect && !effect->isCompiled() && !effect->hasCompileFailedPermanently() && context_)
        {
            if (effect->compile(*context_))
            {
                RE_LOG("Lazy-compiled effect: " << effectId.toStdString());
            }
            else
            {
                RE_LOG("Failed to lazy-compile effect: " << effectId.toStdString()
                                                         << " (will not retry until release)");
            }
        }
        return effect;
    }
    return nullptr;
}

Framebuffer* EffectPipeline::applyPostProcessing(Framebuffer* source, WaveformRenderState& state,
                                                 juce::OpenGLContext& context, float deltaTime)
{
    const auto& config = state.visualConfig;
    Framebuffer* current = source;

    // Step 1: trails, before the generic chain: they need the per-waveform history buffers
    if (config.trails.enabled && state.trailsEnabled)
    {
        auto* trailsEffect = dynamic_cast<TrailsEffect*>(getEffect("trails"));
        Framebuffer* trailsDest = fbPool_->getPingFBO();
        bool const ready = trailsEffect != nullptr && trailsEffect->isCompiled() && trailsDest != nullptr &&
                           trailsDest->isValid() && state.historyFBO && state.historyFBO->isValid() &&
                           state.nextHistoryFBO && state.nextHistoryFBO->isValid();
        if (ready)
        {
            trailsEffect->setSettings(config.trails);
            trailsEffect->applyWithHistory(context, current, state.historyFBO.get(), state.nextHistoryFBO.get(),
                                           trailsDest, *fbPool_, deltaTime);
            state.swapHistory();
            current = trailsDest;
        }
    }

    // Step 2: the generic chain of stateless effects
    return effectChain_.process(context, current, *fbPool_, deltaTime, config, *this);
}

} // namespace multiscoper
