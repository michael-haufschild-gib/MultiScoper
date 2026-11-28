/*
    MultiScoper - Trails fade tests

    The trail's fade is set per unit of time. Bug caught: the fade was applied once per
    rendered frame, so a trail lasted twice as long at 30 fps as at 60 fps and half as long
    on a 120 Hz display. The GL passes need a live context and are covered end to end
    (tests/e2e/test_visual_preset_switching.py).
*/

#include "ui/controllers/GpuRenderCoordinator.h"

#include "rendering/VisualConfiguration.h"
#include "rendering/effects/TrailsEffect.h"

#include <cmath>
#include <gtest/gtest.h>

#if MULTISCOPER_ENABLE_OPENGL

using namespace multiscoper;

namespace
{
/// Coverage a trail has left after `seconds` drawn at `fps`.
float coverageAfter(float decay, float seconds, int fps)
{
    float coverage = 1.0f;
    auto const frames = static_cast<int>(std::lround(seconds * static_cast<float>(fps)));
    for (int i = 0; i < frames; ++i)
        coverage *= TrailsEffect::coverageLeftAfter(decay, 1.0f / static_cast<float>(fps));
    return coverage;
}
} // namespace

TEST(TrailsFade, ATrailFadesAsFastAtEveryFrameRate)
{
    float const decay = 0.2f;
    // A sixth of a second is a whole number of frames at each rate
    float const atSixty = coverageAfter(decay, 1.0f / 6.0f, 60);
    for (int const fps : {24, 30, 120, 144})
        EXPECT_NEAR(coverageAfter(decay, 1.0f / 6.0f, fps), atSixty, 1e-5f) << fps << " fps";
}

TEST(TrailsFade, DecayIsTheShareLostPerSixtiethOfASecond)
{
    EXPECT_NEAR(TrailsEffect::coverageLeftAfter(0.2f, 1.0f / 60.0f), 0.8f, 1e-5f);
    EXPECT_NEAR(TrailsEffect::coverageLeftAfter(0.2f, 2.0f / 60.0f), 0.64f, 1e-5f) << "a dropped frame fades twice";
}

TEST(TrailsFade, NoBuiltInPresetSmearsARollingDisplay)
{
    // Persistence on a free-running display (the default) fills the trace's band with the
    // positions it rolled through: Vector Scope's trails turned busy traces into a solid block
    for (auto const& [id, name] : VisualConfiguration::getAvailablePresets())
        EXPECT_FALSE(VisualConfiguration::getPreset(id).trails.enabled) << name;
}

TEST(TrailsFade, NoTimeNoFadeAndFullDecayClearsAtOnce)
{
    EXPECT_FLOAT_EQ(TrailsEffect::coverageLeftAfter(0.2f, 0.0f), 1.0f);
    EXPECT_FLOAT_EQ(TrailsEffect::coverageLeftAfter(0.2f, -0.1f), 1.0f) << "a clock step back must not brighten";
    EXPECT_FLOAT_EQ(TrailsEffect::coverageLeftAfter(1.0f, 1.0f / 60.0f), 0.0f);
}

TEST(TrailsFade, ATrailIsGoneExactlyWhenItsFadeOutTimeIsUp)
{
    constexpr float kInvisible = 1.0f / 255.0f;
    for (float const decay : {0.01f, 0.1f, 0.5f})
    {
        float const fadeOut = TrailsEffect::secondsToFadeOut(decay);
        EXPECT_LE(TrailsEffect::coverageLeftAfter(decay, fadeOut), kInvisible * 1.001f) << "decay " << decay;
        EXPECT_GT(TrailsEffect::coverageLeftAfter(decay, fadeOut * 0.9f), kInvisible) << "decay " << decay;
    }
    EXPECT_FLOAT_EQ(TrailsEffect::secondsToFadeOut(1.0f), 0.0f) << "cleared in one step";
    EXPECT_FLOAT_EQ(TrailsEffect::secondsToFadeOut(0.0f), 0.0f) << "never fades, so never changes";
}

// Bug caught: GL frames stopped 30 ticks (~0.5 s) after the signal did, so a slow trail
// (decay 0.01 per 1/60 s) froze on screen with about a quarter of its coverage left.
TEST(TrailsFade, TheGlSceneKeepsDrawingUntilTheSlowestTrailHasFaded)
{
    VisualConfiguration const plain{};
    EXPECT_DOUBLE_EQ(GpuRenderCoordinator::settleSecondsFor(plain), GpuRenderCoordinator::kMinSettleSeconds)
        << "without trails only the short tail for film grain";

    VisualConfiguration slow;
    slow.trails.enabled = true;
    slow.trails.decay = 0.01f;
    double const settle = GpuRenderCoordinator::settleSecondsFor(slow);
    EXPECT_GT(settle, 9.0);
    EXPECT_LE(TrailsEffect::coverageLeftAfter(slow.trails.decay, static_cast<float>(settle)), 1.0f / 255.0f * 1.001f);

    VisualConfiguration fast;
    fast.trails.enabled = true;
    fast.trails.decay = 0.5f;
    EXPECT_DOUBLE_EQ(GpuRenderCoordinator::settleSecondsFor(fast), GpuRenderCoordinator::kMinSettleSeconds)
        << "a fast trail is gone within the minimum tail";
}

#endif // MULTISCOPER_ENABLE_OPENGL
