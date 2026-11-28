/*
    MultiScoper - Status bar CPU and frame-rate readouts

    Bug caught: the CPU readout followed the per-tick load estimate, so its text
    changed (and the status bar repainted) about ten times a second on an idle
    editor. Inside a GPU editor every one of those repaints is a full GL frame, and
    the number flickered too fast to read.
*/

#include "core/SourceId.h"
#include "core/interfaces/IAudioDataProvider.h"
#include "ui/managers/PerformanceMetricsController.h"

#include "MultiScoperTestFixtures.h"

#include <gtest/gtest.h>

using namespace multiscoper;
using namespace multiscoper::test;

namespace
{
/// The plugin's own provider, with a CPU load the test sets.
class ScriptedCpuProvider : public IAudioDataProvider
{
public:
    explicit ScriptedCpuProvider(IAudioDataProvider& real) : real_(real) {}

    std::shared_ptr<IAudioBuffer> getBuffer(const SourceId& sourceId) override { return real_.getBuffer(sourceId); }
    MultiScoperState& getState() override { return real_.getState(); }
    float getCpuUsage() const override { return cpu; }
    double getSampleRate() const override { return real_.getSampleRate(); }
    int getCaptureRate() const override { return real_.getCaptureRate(); }
    TimingEngine& getTimingEngine() override { return real_.getTimingEngine(); }
    SourceId getSourceId() const override { return real_.getSourceId(); }

    float cpu = 0.0f;

private:
    IAudioDataProvider& real_;
};

juce::Label* findCpuLabel(StatusBarComponent const& statusBar)
{
    for (auto* child : statusBar.getChildren())
    {
        if (auto* label = dynamic_cast<juce::Label*>(child); label != nullptr && label->getText().startsWith("CPU:"))
            return label;
    }
    return nullptr;
}

constexpr double kTickMs = 16.0;

juce::Label* findFpsLabel(StatusBarComponent const& statusBar)
{
    for (auto* child : statusBar.getChildren())
    {
        if (auto* label = dynamic_cast<juce::Label*>(child); label != nullptr)
            return label; // The frame rate is the first readout
    }
    return nullptr;
}
} // namespace

class CpuReadoutTest : public MultiScoperPluginTestFixture
{
protected:
    void SetUp() override
    {
        MultiScoperPluginTestFixture::SetUp();
        provider = std::make_unique<ScriptedCpuProvider>(*processor);
        statusBar = std::make_unique<StatusBarComponent>(processor->getThemeService());
        metrics = std::make_unique<PerformanceMetricsController>(*provider, processor->getInstanceRegistry(),
                                                                 *statusBar, [this] { return framesDrawn; });
        cpuLabel = findCpuLabel(*statusBar);
        ASSERT_NE(cpuLabel, nullptr);
    }

    void TearDown() override
    {
        metrics = nullptr;
        statusBar.reset();
        provider.reset();
        MultiScoperPluginTestFixture::TearDown();
    }

    std::unique_ptr<ScriptedCpuProvider> provider;
    std::unique_ptr<StatusBarComponent> statusBar;
    std::unique_ptr<PerformanceMetricsController> metrics;
    juce::Label* cpuLabel = nullptr;
    std::uint64_t framesDrawn = 0;
};

TEST_F(CpuReadoutTest, TheFirstReadingShowsAtOnce)
{
    provider->cpu = 12.3f;
    metrics->update(1000.0);

    EXPECT_EQ(cpuLabel->getText(), "CPU: 12.3%");
}

TEST_F(CpuReadoutTest, AJitteringLoadShowsAsItsMeanTwiceASecond)
{
    provider->cpu = 12.3f;
    metrics->update(1000.0);

    // 4 % and 8 % alternating every tick for half a second
    double now = 1000.0;
    for (int tick = 1; tick < 32; ++tick)
    {
        now = 1000.0 + (tick * kTickMs);
        provider->cpu = (tick % 2 == 0) ? 4.0f : 8.0f;
        metrics->update(now);
        ASSERT_EQ(cpuLabel->getText(), "CPU: 12.3%") << "the readout must hold within the window, tick " << tick;
    }

    provider->cpu = 4.0f;
    metrics->update(now + kTickMs);

    EXPECT_EQ(cpuLabel->getText(), "CPU: 6.0%");
}

TEST_F(CpuReadoutTest, AResetShowsTheNextReadingAtOnce)
{
    provider->cpu = 12.3f;
    metrics->update(1000.0);

    metrics->restartReadings();
    provider->cpu = 3.5f;
    metrics->update(1010.0);

    EXPECT_EQ(cpuLabel->getText(), "CPU: 3.5%");
}

// Bug caught: the frame-rate readout counted the editor's ticks (about 60 a second whatever
// was drawn) and read "0.0 FPS" in the error colour until its first second had passed. Frames
// are drawn only when the picture changes, so the readout counts frames and calls none "Idle".
TEST_F(CpuReadoutTest, TheFrameRateCountsFramesDrawnNotEditorTicks)
{
    auto* fps = findFpsLabel(*statusBar);
    ASSERT_NE(fps, nullptr);
    EXPECT_EQ(fps->getText(), juce::String::fromUTF8("\u2013 FPS")) << "nothing measured yet";

    metrics->update(1000.0);
    for (int tick = 1; tick <= 63; ++tick) // ~1 s of ticks, a frame drawn on every third
    {
        if (tick % 3 == 0)
            ++framesDrawn;
        metrics->update(1000.0 + (tick * kTickMs));
    }

    EXPECT_EQ(fps->getText(), "21 FPS");
    EXPECT_EQ(fps->findColour(juce::Label::textColourId), processor->getThemeService().getCurrentTheme().statusWarning)
        << "a trace drawn at 21 fps stutters";
}

TEST_F(CpuReadoutTest, ADisplayWithNothingToDrawReadsIdleNotAnError)
{
    auto* fps = findFpsLabel(*statusBar);
    ASSERT_NE(fps, nullptr);
    auto const& theme = processor->getThemeService().getCurrentTheme();

    double now = 1000.0;
    metrics->update(now);
    for (int tick = 1; tick <= 63; ++tick)
    {
        ++framesDrawn;
        now = 1000.0 + (tick * kTickMs);
        metrics->update(now);
    }
    ASSERT_TRUE(fps->getText().endsWith(" FPS")) << fps->getText();
    EXPECT_EQ(fps->findColour(juce::Label::textColourId), theme.statusActive);

    for (int tick = 64; tick <= 126; ++tick) // Silence: nothing changes, nothing is drawn
        metrics->update(1000.0 + (tick * kTickMs));

    EXPECT_EQ(fps->getText(), "Idle");
    EXPECT_NE(fps->findColour(juce::Label::textColourId), theme.statusError);
    EXPECT_NE(fps->findColour(juce::Label::textColourId), theme.statusWarning);
}
