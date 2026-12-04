/*
    MultiScoper - Frame pacer tests
    Software frames of every editor in the process together never take the message thread
    for more than about half its time; frames cheaper than the refresh interval are never
    held back, and no editor is starved while another keeps drawing.
*/

#include "ui/controllers/FramePacer.h"
#include "ui/panels/WaveformComponent.h"

#include "MultiScoperTestFixtures.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <utility>
#include <vector>

namespace multiscoper
{

namespace
{

constexpr double kTickMs = 1000.0 / 60.0; // The editors' frame timers

struct Simulation
{
    double paintingShare = 0.0;
    std::vector<int> framesPerView;
};

/// Simulate 100 s of views that each take paintMs to paint a frame. Every view's timer ticks
/// in the same message-loop pass and the frames they start paint after it, one after another;
/// a tick due during painting runs when painting ends.
Simulation simulate(int views, double paintMs)
{
    FramePacer pacer;
    Simulation result;
    result.framesPerView.assign(static_cast<size_t>(views), 0);
    double now = 0.0;
    double painting = 0.0;
    while (now < 100000.0)
    {
        double const tick = now;
        int started = 0;
        for (auto& frames : result.framesPerView)
        {
            if (pacer.tryStartFrame(now))
            {
                ++frames;
                ++started;
            }
        }
        for (int i = 0; i < started; ++i)
        {
            pacer.painted(paintMs);
            painting += paintMs;
            now += paintMs;
        }
        now = std::max(now, tick + kTickMs);
    }
    result.paintingShare = painting / now;
    return result;
}

} // namespace

TEST(FramePacer, FramesCheaperThanTheRefreshIntervalAreNeverHeldBack)
{
    FramePacer pacer;
    double now = 0.0;
    for (int frame = 0; frame < 120; ++frame)
    {
        ASSERT_TRUE(pacer.tryStartFrame(now)) << "frame " << frame;
        pacer.painted(5.0);
        now += kTickMs;
    }
    EXPECT_NEAR(simulate(1, 5.0).paintingShare, 5.0 / kTickMs, 0.01) << "cheap frames keep the timer's rate";
}

// Bug caught: with many traces in software mode each frame took longer to paint than the
// timer interval and the next began at once, so host and plugin messages waited seconds.
TEST(FramePacer, AfterASlowFrameTheThreadStaysFreeAsLongAgain)
{
    FramePacer pacer;
    ASSERT_TRUE(pacer.tryStartFrame(0.0));
    pacer.painted(400.0);

    EXPECT_FALSE(pacer.tryStartFrame(410.0));
    EXPECT_FALSE(pacer.tryStartFrame(799.0));
    EXPECT_TRUE(pacer.tryStartFrame(800.0)) << "painting 400 ms, then free 400 ms";
}

TEST(FramePacer, EveryPaintCountsWhileFramesAreHeld)
{
    FramePacer pacer;
    ASSERT_TRUE(pacer.tryStartFrame(0.0));
    pacer.painted(300.0);
    EXPECT_FALSE(pacer.tryStartFrame(320.0));
    pacer.painted(20.0); // A hover repaint while waiting

    EXPECT_FALSE(pacer.tryStartFrame(639.0));
    EXPECT_TRUE(pacer.tryStartFrame(640.0));
}

TEST(FramePacer, ViewsTickingBeforeTheFramesPaintAllStartTogether)
{
    FramePacer pacer;
    EXPECT_TRUE(pacer.tryStartFrame(0.0));
    EXPECT_TRUE(pacer.tryStartFrame(0.1)) << "a second editor's timer in the same pass";
    EXPECT_TRUE(pacer.tryStartFrame(0.2));
    pacer.painted(100.0);
    pacer.painted(100.0);
    pacer.painted(100.0);

    EXPECT_FALSE(pacer.tryStartFrame(316.0)) << "the three paints held every editor";
    EXPECT_TRUE(pacer.tryStartFrame(600.0));
}

// Bug caught: each editor paced only its own paints, so 16 software editors each kept to
// half the message thread and together took all of it (harness resets timed out at 10 s).
TEST(FramePacer, ManyEditorsTogetherTakeAboutHalfTheThreadAndShareItEvenly)
{
    for (auto const& [views, paintMs] : {std::pair{16, 10.0}, std::pair{16, 40.0}, std::pair{4, 300.0}})
    {
        auto const run = simulate(views, paintMs);
        EXPECT_LE(run.paintingShare, 0.55) << views << " views × " << paintMs << " ms";
        EXPECT_GE(run.paintingShare, 0.40) << views << " views × " << paintMs << " ms still draw as often as allowed";
        auto const [fewest, most] = std::ranges::minmax(run.framesPerView);
        EXPECT_LE(most - fewest, 1) << "no editor is starved";
    }
}

class FramePacerPaintTest : public test::MultiScoperPluginTestFixture
{
};

TEST_F(FramePacerPaintTest, AWaveformsPaintCountsTowardsTheProcessPacer)
{
    FramePacer pacer;
    WaveformComponent waveform(getThemeManager(), getShaderRegistry(), pacer);
    waveform.setBounds(0, 0, 400, 200);
    ASSERT_TRUE(pacer.tryStartFrame(0.0));

    juce::Image const image(juce::Image::ARGB, 400, 200, true);
    juce::Graphics g(image);
    waveform.paintEntireComponent(g, false);

    EXPECT_FALSE(pacer.tryStartFrame(0.0)) << "the paint is on the books: the next frame waits for it";
}

} // namespace multiscoper
