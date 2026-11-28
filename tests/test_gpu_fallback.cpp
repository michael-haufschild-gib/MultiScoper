/*
    MultiScoper - Software fallback when the GPU cannot draw

    Bug caught: when the GL context came up but the render engine did not (a
    driver rejecting the GLSL 3.30 shaders, a missing core profile), GPU mode
    cleared every pane to the background colour and drew no waveforms at all,
    with the toggle still claiming "GPU on" and nothing telling the user why.
*/

#include "ui/controllers/GpuRenderCoordinator.h"
#include "ui/layout/sections/OptionsSection.h"
#include "ui/panels/StatusBarComponent.h"

#include "MultiScoperTestFixtures.h"
#include "plugin/PluginEditor.h"

#include <gtest/gtest.h>

using namespace multiscoper;
using namespace multiscoper::test;

namespace
{

class BareEditor : public juce::AudioProcessorEditor
{
public:
    explicit BareEditor(juce::AudioProcessor& p) : AudioProcessorEditor(p) {}
};

template <typename T>
T* findChildOfType(juce::Component& root)
{
    if (auto* match = dynamic_cast<T*>(&root))
        return match;
    for (auto* child : root.getChildren())
    {
        if (auto* match = child != nullptr ? findChildOfType<T>(*child) : nullptr)
            return match;
    }
    return nullptr;
}

constexpr GpuStatus kEngineFailed{.contextReady = true, .engineReady = false, .glMajor = 4, .glMinor = 1};
constexpr GpuStatus kEngineRunning{.contextReady = true, .engineReady = true, .glMajor = 4, .glMinor = 1};
constexpr GpuStatus kContextComingUp{};

class GpuHealthTest : public MultiScoperPluginTestFixture
{
protected:
    void SetUp() override
    {
        MultiScoperPluginTestFixture::SetUp();
        bareEditor = std::make_unique<BareEditor>(*processor);
        statusBar = std::make_unique<StatusBarComponent>(getThemeManager());
        coordinator = std::make_unique<GpuRenderCoordinator>(*bareEditor, *statusBar, processor->getFramePacer());
        coordinator->setOnGpuUnavailable([this] { ++reports; });
    }

    void TearDown() override
    {
        coordinator.reset();
        statusBar.reset();
        bareEditor.reset();
        MultiScoperPluginTestFixture::TearDown();
    }

    std::unique_ptr<StatusBarComponent> statusBar;
    std::unique_ptr<BareEditor> bareEditor;
    std::unique_ptr<GpuRenderCoordinator> coordinator;
    int reports = 0;
};

} // namespace

TEST_F(GpuHealthTest, ReportsAnEngineThatFailedOnceItsContextIsUp)
{
    coordinator->setGpuRenderingEnabled(true);

    coordinator->checkGpuHealth(kEngineFailed);
    coordinator->checkGpuHealth(kEngineFailed);

    EXPECT_EQ(reports, 1) << "one fallback per enable, not one per frame";
}

TEST_F(GpuHealthTest, StaysQuietWhileTheGpuWorksOrIsStillStarting)
{
    coordinator->setGpuRenderingEnabled(true);

    coordinator->checkGpuHealth(kContextComingUp);
    coordinator->checkGpuHealth(kEngineRunning);

    EXPECT_EQ(reports, 0);
}

TEST_F(GpuHealthTest, IgnoresGpuStatusInSoftwareMode)
{
    coordinator->checkGpuHealth(kEngineFailed);

    EXPECT_EQ(reports, 0);
}

TEST_F(GpuHealthTest, ReEnablingRetriesAndCanReportAgain)
{
    coordinator->setGpuRenderingEnabled(true);
    coordinator->checkGpuHealth(kEngineFailed);
    coordinator->setGpuRenderingEnabled(false);
    coordinator->setGpuRenderingEnabled(true);

    coordinator->checkGpuHealth(kEngineFailed);

    EXPECT_EQ(reports, 2);
}

TEST_F(MultiScoperPluginTestFixture, UnavailableGpuFallsBackToSoftwareAndSaysWhy)
{
    createEditor();
    editor->setGpuRenderingEnabled(true);
    pumpMessageQueue(20);

    editor->handleGpuUnavailable();
    pumpMessageQueue(20);

    EXPECT_FALSE(processor->getState().isGpuRenderingEnabled()) << "saved state must match what is drawn";
    auto* options = findChildOfType<OptionsSection>(*editor);
    ASSERT_NE(options, nullptr);
    EXPECT_FALSE(options->isGpuRenderingEnabled()) << "the toggle must not claim GPU rendering";
    for (const auto& pane : editor->getPaneComponents())
    {
        for (size_t i = 0; i < pane->getOscillatorCount(); ++i)
            EXPECT_FALSE(pane->getWaveformAt(i)->isGpuRenderingEnabled()) << "panes must paint in software";
    }
    auto* statusBar = findChildOfType<StatusBarComponent>(*editor);
    ASSERT_NE(statusBar, nullptr);
    EXPECT_EQ(statusBar->getHintText(), juce::String(MultiScoperPluginEditor::GPU_UNAVAILABLE_HINT));

    editor->setGpuRenderingEnabled(true);

    EXPECT_TRUE(statusBar->getHintText().isEmpty()) << "retrying GPU clears the fallback notice";
    editor->setGpuRenderingEnabled(false);
}
