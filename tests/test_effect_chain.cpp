#include "rendering/EffectChain.h"
#include "rendering/FramebufferPool.h"
#include "rendering/IEffectProvider.h"
#include "rendering/VisualConfiguration.h"
#include "rendering/effects/PostProcessEffect.h"

#include <gtest/gtest.h>
#include <map>

using namespace multiscoper;

// Mock Effect
class MockEffect : public PostProcessEffect
{
public:
    MockEffect() = default;
    bool applyCalled = false;
    Framebuffer* lastSrc = nullptr;
    Framebuffer* lastDest = nullptr;

    // Pure virtuals implementation
    juce::String getId() const override { return "mock"; }
    juce::String getDisplayName() const override { return "Mock Effect"; }
    void release(juce::OpenGLContext& /*context*/) override {}
    bool isCompiled() const override { return true; }
    bool compile(juce::OpenGLContext& /*context*/) override { return true; }

    void apply(juce::OpenGLContext& /*context*/, Framebuffer* src, Framebuffer* dest, FramebufferPool& /*pool*/,
               float /*deltaTime*/) override
    {
        applyCalled = true;
        lastSrc = src;
        lastDest = dest;
    }

    // Using base setEnabled/isEnabled
};

// Mock Effect Provider
class MockEffectProvider : public IEffectProvider
{
public:
    std::map<juce::String, MockEffect*> effects;

    void addEffect(const juce::String& id, MockEffect* effect) { effects[id] = effect; }

    PostProcessEffect* getEffect(const juce::String& id) override
    {
        auto const it = effects.find(id);
        if (it != effects.end())
            return it->second;
        return nullptr;
    }
};

// Stands in for a live framebuffer: carries a GL id but owns no GL object, so it
// releases the id itself instead of needing destroy(context).
struct FakeFramebuffer final : Framebuffer
{
    explicit FakeFramebuffer(GLuint id) { fbo = id; }
    ~FakeFramebuffer() override { fbo = 0; }
};

// Mock Framebuffer Pool
class MockFramebufferPool : public FramebufferPool
{
public:
    FakeFramebuffer ping{1}, pong{2};
    Framebuffer* getPingFBO() override { return &ping; }
    Framebuffer* getPongFBO() override { return &pong; }
};

// Testable Effect Chain (intercepts GL calls)
class TestableEffectChain : public EffectChain
{
public:
    std::vector<Framebuffer*> boundFBOs;

    void bindFramebuffer(Framebuffer* fb) override { boundFBOs.push_back(fb); }
    void unbindFramebuffer(Framebuffer* /*fb*/) override
    {
        // No-op
    }
};

class EffectChainTest : public ::testing::Test
{
protected:
    juce::OpenGLContext context; // Dummy context
    MockEffectProvider provider;
    MockFramebufferPool pool;
    TestableEffectChain chain;
    VisualConfiguration config;
    FakeFramebuffer sourceFBO{10};

    MockEffect effect1;
    MockEffect effect2;
    MockEffect effect3;

    void SetUp() override
    {
        provider.addEffect("effect1", &effect1);
        provider.addEffect("effect2", &effect2);
        provider.addEffect("effect3", &effect3);

        // Configure chain steps
        chain.addStep(
            {.effectId = "effect1",
             .isEnabled = [](const VisualConfiguration& c) { return c.bloom.enabled; }, // Use bloom flag for effect1
             .configure = nullptr});
        chain.addStep(
            {.effectId = "effect2",
             .isEnabled = [](const VisualConfiguration& c) { return c.trails.enabled; }, // Use trails flag for effect2
             .configure = nullptr});
        chain.addStep(
            {.effectId = "effect3",
             .isEnabled =
                 [](const VisualConfiguration& c) { return c.vignette.enabled; }, // Use vignette flag for effect3
             .configure = nullptr});
    }
};

TEST_F(EffectChainTest, SingleEffectEnabled)
{
    config.bloom.enabled = true; // Enable effect1
    config.trails.enabled = false;
    config.vignette.enabled = false;

    chain.process(context, &sourceFBO, pool, 0.01f, config, provider);

    EXPECT_TRUE(effect1.applyCalled);
    EXPECT_FALSE(effect2.applyCalled);
    EXPECT_FALSE(effect3.applyCalled);

    // Verify buffers
    // Source -> Ping
    EXPECT_EQ(effect1.lastSrc, &sourceFBO);
    EXPECT_EQ(effect1.lastDest, pool.getPingFBO());
}

TEST_F(EffectChainTest, MultipleEffectsPingPong)
{
    config.bloom.enabled = true;  // Enable effect1
    config.trails.enabled = true; // Enable effect2
    config.vignette.enabled = false;

    chain.process(context, &sourceFBO, pool, 0.01f, config, provider);

    EXPECT_TRUE(effect1.applyCalled);
    EXPECT_TRUE(effect2.applyCalled);

    // 1. Source -> Ping
    EXPECT_EQ(effect1.lastSrc, &sourceFBO);
    EXPECT_EQ(effect1.lastDest, pool.getPingFBO());

    // 2. Ping -> Pong
    EXPECT_EQ(effect2.lastSrc, pool.getPingFBO());
    EXPECT_EQ(effect2.lastDest, pool.getPongFBO());
}

TEST_F(EffectChainTest, AllEffectsEnabled)
{
    config.bloom.enabled = true;
    config.trails.enabled = true;
    config.vignette.enabled = true;

    chain.process(context, &sourceFBO, pool, 0.01f, config, provider);

    // 1. Source -> Ping
    EXPECT_EQ(effect1.lastSrc, &sourceFBO);
    EXPECT_EQ(effect1.lastDest, pool.getPingFBO());

    // 2. Ping -> Pong
    EXPECT_EQ(effect2.lastSrc, pool.getPingFBO());
    EXPECT_EQ(effect2.lastDest, pool.getPongFBO());

    // 3. Pong -> Ping
    EXPECT_EQ(effect3.lastSrc, pool.getPongFBO());
    EXPECT_EQ(effect3.lastDest, pool.getPingFBO());
}

TEST_F(EffectChainTest, MissingEffectSkipped)
{
    // Add step for non-existent effect
    chain.addStep({.effectId = "ghost_effect",
                   .isEnabled = [](const VisualConfiguration&) { return true; },
                   .configure = nullptr});

    chain.process(context, &sourceFBO, pool, 0.01f, config, provider);

    // Config should still be in its original state after processing
    EXPECT_FALSE(config.bloom.enabled);
    EXPECT_FALSE(config.vignette.enabled);
}

TEST_F(EffectChainTest, EffectReceivesCorrectDestination)
{
    config.bloom.enabled = true;

    chain.process(context, &sourceFBO, pool, 0.01f, config, provider);

    // Effects own FBO bind/unbind — verify they receive the correct destination
    EXPECT_TRUE(effect1.applyCalled);
    EXPECT_EQ(effect1.lastDest, pool.getPingFBO());
}
