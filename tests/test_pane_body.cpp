/*
    MultiScoper - Pane Body Tests
*/

#include "ui/layout/pane/PaneBody.h"

#include "MultiScoperTestFixtures.h"
#include "helpers/MockCaptureBuffer.h"

#include <cmath>
#include <gtest/gtest.h>
#include <vector>

using namespace multiscoper;
using namespace multiscoper::test;

class PaneBodyTest : public MultiScoperPluginTestFixture
{
protected:
    void SetUp() override
    {
        MultiScoperPluginTestFixture::SetUp();

        paneBody_ = std::make_unique<PaneBody>(*processor, getRegistry(), getThemeManager(), getShaderRegistry(),
                                               processor->getFramePacer());
        paneBody_->setBounds(0, 0, 640, 320);
        paneBody_->resized();
    }

    void TearDown() override
    {
        paneBody_.reset();
        MultiScoperPluginTestFixture::TearDown();
    }

    std::unique_ptr<PaneBody> paneBody_;
};

TEST_F(PaneBodyTest, WaveformLayerPassesMouseHitTestingToPaneBody)
{
    Oscillator const oscillator;
    paneBody_->addOscillator(oscillator);
    paneBody_->resized();

    auto* waveformStack = paneBody_->getWaveformStack();
    ASSERT_NE(waveformStack, nullptr);
    ASSERT_NE(waveformStack->getWaveformAt(0), nullptr);

    bool interceptsThis = true;
    bool interceptsChildren = true;
    waveformStack->getInterceptsMouseClicks(interceptsThis, interceptsChildren);

    EXPECT_FALSE(interceptsThis);
    EXPECT_FALSE(interceptsChildren);

    auto* hitComponent = waveformStack->getComponentAt(juce::Point<int>{20, 20});
    EXPECT_EQ(hitComponent, nullptr);
}

namespace
{
juce::MouseEvent mouseAt(juce::Component& component, juce::Point<int> position)
{
    const auto pos = position.toFloat();
    return {juce::Desktop::getInstance().getMainMouseSource(),
            pos,
            juce::ModifierKeys(),
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            &component,
            &component,
            juce::Time::getCurrentTime(),
            pos,
            juce::Time::getCurrentTime(),
            0,
            false};
}
} // namespace

class PaneBodyCrosshairTest : public PaneBodyTest
{
protected:
    void addTrace(ProcessingMode mode, const juce::String& name = "Trace")
    {
        Oscillator oscillator;
        oscillator.setProcessingMode(mode);
        oscillator.setName(name);
        paneBody_->addOscillator(oscillator);
        paneBody_->setAutoScale(false);
        paneBody_->setDisplaySamples(1024);
        paneBody_->setSampleRate(48000);
        paneBody_->resized();
        area_ = paneBody_->getCrosshairOverlay()->getBounds();
    }

    /// Hovers the trace area at fractions of its width and height.
    const std::optional<CrosshairReadout>& hoverAt(float acrossFraction, float downFraction)
    {
        const juce::Point<int> point{
            area_.getX() + juce::roundToInt(acrossFraction * static_cast<float>(area_.getWidth())),
            area_.getY() + juce::roundToInt(downFraction * static_cast<float>(area_.getHeight()))};
        paneBody_->mouseEnter(mouseAt(*paneBody_, point));
        return paneBody_->getCrosshairOverlay()->getReadout();
    }

    /// Feeds a constant level per channel to the trace at index, as the next frame.
    void feed(size_t index, float left, float right)
    {
        auto buffer = std::make_shared<MockCaptureBuffer>();
        buffer->leftData.assign(1024, left);
        buffer->rightData.assign(1024, right);
        auto* waveform = paneBody_->getWaveformStack()->getWaveformAt(index);
        waveform->setCaptureBuffer(buffer);
        waveform->forceUpdateWaveformData();
        buffers_.push_back(std::move(buffer));
    }

    juce::Rectangle<int> area_;
    std::vector<std::shared_ptr<MockCaptureBuffer>> buffers_;
};

TEST_F(PaneBodyCrosshairTest, ReadsTheValueAndTimeTheTraceDrawsAtThePointer)
{
    addTrace(ProcessingMode::Mono);

    const auto& readout = hoverAt(0.5f, 0.25f);
    ASSERT_TRUE(readout.has_value());
    EXPECT_TRUE(readout->cursorLane.isEmpty()) << "one lane";
    EXPECT_NEAR(readout->cursorValue, 0.5f, 0.01f) << "a quarter down a single lane is half scale";
    EXPECT_EQ(readout->mode, "Mono");
    EXPECT_TRUE(readout->channels.empty()) << "no audio yet: the tooltip says No data";
    EXPECT_NEAR(readout->timeMs, (1024.0f / 48.0f) * 0.5f, 0.05f) << "half way across the 21.3 ms window";
    EXPECT_TRUE(paneBody_->getCrosshairOverlay()->isCrosshairVisible());

    EXPECT_NEAR(hoverAt(0.5f, 0.75f)->cursorValue, -0.5f, 0.01f);
    EXPECT_NEAR(hoverAt(0.5f, 0.5f)->cursorValue, 0.0f, 0.01f);
}

TEST_F(PaneBodyCrosshairTest, DisplayGainZoomsTheViewButTheReadoutStaysInSignalUnits)
{
    addTrace(ProcessingMode::Mono);
    paneBody_->setGainDb(20.0f * std::log10(2.0f));

    EXPECT_NEAR(hoverAt(0.5f, 0.25f)->cursorValue, 0.25f, 0.01f) << "at 2x zoom that height is a 0.25 signal";
}

TEST_F(PaneBodyCrosshairTest, StereoReadsTheLaneUnderThePointer)
{
    addTrace(ProcessingMode::FullStereo);

    const auto top = hoverAt(0.1f, 0.125f);
    ASSERT_TRUE(top.has_value());
    EXPECT_EQ(top->cursorLane, "L");
    EXPECT_NEAR(top->cursorValue, 0.5f, 0.01f);
    EXPECT_EQ(top->mode, "Stereo") << "the UI name, not the serialized FullStereo";

    const auto bottom = hoverAt(0.1f, 0.75f);
    ASSERT_TRUE(bottom.has_value());
    EXPECT_EQ(bottom->cursorLane, "R");
    EXPECT_NEAR(bottom->cursorValue, 0.0f, 0.01f) << "the middle of the lower lane is its zero line";
}

TEST_F(PaneBodyCrosshairTest, NamesTheSourceAndReadsEachChannelTheTraceDrawsAtThatTime)
{
    addTrace(ProcessingMode::FullStereo, "Drum Bus");
    feed(0, -0.78f, 0.25f);

    const auto readout = hoverAt(0.4f, 0.8f);
    ASSERT_TRUE(readout.has_value());
    EXPECT_EQ(readout->source, "Drum Bus");
    EXPECT_EQ(readout->colour, paneBody_->getWaveformStack()->getWaveformAt(0)->getColour());
    ASSERT_EQ(readout->channels.size(), 2u);
    EXPECT_EQ(readout->channels[0].name, "L");
    EXPECT_NEAR(readout->channels[0].value, -0.78f, 1e-4f);
    EXPECT_EQ(readout->channels[1].name, "R");
    EXPECT_NEAR(readout->channels[1].value, 0.25f, 1e-4f);
    EXPECT_EQ(readout->cursorLane, "R") << "the pointer is in the lower lane";
}

TEST_F(PaneBodyCrosshairTest, ChannelValuesAreSignalLevelsWhateverTheDisplayGain)
{
    addTrace(ProcessingMode::Mono, "Bass");
    paneBody_->setGainDb(20.0f * std::log10(2.0f));
    feed(0, 0.4f, 0.4f);

    const auto readout = hoverAt(0.5f, 0.5f);
    ASSERT_TRUE(readout.has_value());
    ASSERT_EQ(readout->channels.size(), 1u);
    EXPECT_EQ(readout->channels[0].name, "Amp");
    EXPECT_NEAR(readout->channels[0].value, 0.4f, 1e-4f) << "2x zoom draws 0.4 at 0.8 but the signal is 0.4";
}

TEST_F(PaneBodyCrosshairTest, StackedTracesEachReadTheirOwnSource)
{
    addTrace(ProcessingMode::Mono, "Kick");
    addTrace(ProcessingMode::Mono, "Bass");
    feed(0, 0.5f, 0.5f);
    feed(1, -0.25f, -0.25f);

    const auto upper = hoverAt(0.5f, 0.2f);
    ASSERT_TRUE(upper.has_value());
    EXPECT_EQ(upper->source, "Kick");
    EXPECT_NEAR(upper->channels.at(0).value, 0.5f, 1e-4f);

    const auto lower = hoverAt(0.5f, 0.8f);
    ASSERT_TRUE(lower.has_value());
    EXPECT_EQ(lower->source, "Bass") << "the lower strip is the second oscillator";
    EXPECT_NEAR(lower->channels.at(0).value, -0.25f, 1e-4f);
}

TEST_F(PaneBodyCrosshairTest, MusicalTimingAddsTheBarAndBeatCountedFromTheWindowStart)
{
    addTrace(ProcessingMode::Mono);
    // One 4/4 bar at 120 bpm is 2 s
    paneBody_->setDisplaySamples(96000);
    paneBody_->setSampleRate(48000);
    GridConfiguration grid;
    grid.timingMode = TimingMode::MELODIC;
    grid.bpm = 120.0f;
    paneBody_->setGridConfig(grid);

    EXPECT_EQ(hoverAt(0.5f, 0.5f)->position, "1.3.00") << "half way through the bar is its third beat";
    EXPECT_NEAR(hoverAt(0.5f, 0.5f)->timeMs, 1000.0f, 5.0f) << "the time stays alongside";

    grid.timingMode = TimingMode::TIME;
    paneBody_->setGridConfig(grid);
    EXPECT_FALSE(hoverAt(0.5f, 0.5f)->position.has_value()) << "time mode shows only the time";
}

TEST_F(PaneBodyCrosshairTest, GoniometerShowsLinesWithoutALevelReadout)
{
    addTrace(ProcessingMode::Goniometer);

    EXPECT_FALSE(hoverAt(0.3f, 0.3f).has_value()) << "an XY plot has no time or level axis";
    EXPECT_TRUE(paneBody_->getCrosshairOverlay()->isCrosshairVisible());
}

TEST_F(PaneBodyCrosshairTest, LeavingThePaneHidesTheCrosshair)
{
    addTrace(ProcessingMode::Mono);
    hoverAt(0.5f, 0.5f);
    paneBody_->mouseExit(mouseAt(*paneBody_, {0, 0}));

    EXPECT_FALSE(paneBody_->getCrosshairOverlay()->isCrosshairVisible());
    EXPECT_FALSE(paneBody_->getCrosshairOverlay()->isVisible());
}

class PaneBodyTriggerDragTest : public PaneBodyCrosshairTest
{
protected:
    /// One trace with audio, triggered at level; drags are recorded.
    void showTriggeredTrace(ProcessingMode mode, float level, bool enabled = true)
    {
        addTrace(mode);
        feed(0, 0.2f, 0.2f);
        paneBody_->setTrigger({.enabled = enabled, .edge = TriggerEdge::Rising, .level = level, .hysteresis = 0.01f});
        paneBody_->onTriggerLevelDragged = [this](float dragged) { dragged_.push_back(dragged); };
    }

    /// A point in the trace area at fractions of its width and height.
    [[nodiscard]] juce::Point<int> pointAt(float acrossFraction, float downFraction) const
    {
        return {area_.getX() + juce::roundToInt(acrossFraction * static_cast<float>(area_.getWidth())),
                area_.getY() + juce::roundToInt(downFraction * static_cast<float>(area_.getHeight()))};
    }

    void drag(juce::Point<int> from, juce::Point<int> to)
    {
        paneBody_->mouseDown(mouseAt(*paneBody_, from));
        paneBody_->mouseDrag(mouseAt(*paneBody_, to));
        paneBody_->mouseUp(mouseAt(*paneBody_, to));
    }

    std::vector<float> dragged_;
};

TEST_F(PaneBodyTriggerDragTest, DraggingTheLevelLineAsksForTheLevelUnderThePointer)
{
    showTriggeredTrace(ProcessingMode::Mono, 0.0f); // The line is half way down the one lane

    drag(pointAt(0.3f, 0.5f), pointAt(0.3f, 0.25f));

    ASSERT_EQ(dragged_.size(), 1u);
    EXPECT_NEAR(dragged_.back(), 0.5f, 0.01f) << "a quarter down a single lane is half scale, as the crosshair reads";
}

TEST_F(PaneBodyTriggerDragTest, APointerAFewPixelsOffTheLineStillGrabsIt)
{
    showTriggeredTrace(ProcessingMode::Mono, 0.5f); // Line a quarter of the way down

    drag(pointAt(0.6f, 0.25f) + juce::Point<int>{0, 4}, pointAt(0.6f, 0.75f));

    ASSERT_EQ(dragged_.size(), 1u);
    EXPECT_NEAR(dragged_.back(), -0.5f, 0.01f);
}

TEST_F(PaneBodyTriggerDragTest, DraggingElsewhereLeavesTheLevelAlone)
{
    showTriggeredTrace(ProcessingMode::Mono, 0.0f);

    drag(pointAt(0.3f, 0.8f), pointAt(0.3f, 0.2f));

    EXPECT_TRUE(dragged_.empty()) << "only the line is a handle; the rest of the trace is not";
}

TEST_F(PaneBodyTriggerDragTest, WithoutATriggerThereIsNoLineToDrag)
{
    showTriggeredTrace(ProcessingMode::Mono, 0.0f, /*enabled=*/false);

    drag(pointAt(0.3f, 0.5f), pointAt(0.3f, 0.25f));

    EXPECT_TRUE(dragged_.empty());
}

TEST_F(PaneBodyTriggerDragTest, AStereoDragStaysInTheLaneItStartedIn)
{
    showTriggeredTrace(ProcessingMode::FullStereo, 0.0f); // Lines at the middle of each lane: 1/4 and 3/4 down

    drag(pointAt(0.5f, 0.25f), pointAt(0.5f, 0.125f));
    ASSERT_EQ(dragged_.size(), 1u);
    EXPECT_NEAR(dragged_.back(), 0.5f, 0.01f) << "half way up the top lane, as the crosshair reads there";

    drag(pointAt(0.5f, 0.25f), pointAt(0.5f, 0.9f));
    ASSERT_EQ(dragged_.size(), 2u);
    EXPECT_FLOAT_EQ(dragged_.back(), -1.0f) << "below the top lane is its floor, not the lower lane's level";
}

TEST_F(PaneBodyTriggerDragTest, TheLevelStopsAtFullScale)
{
    showTriggeredTrace(ProcessingMode::Mono, 0.0f);

    drag(pointAt(0.3f, 0.5f), {pointAt(0.3f, 0.0f).x, area_.getY() - 200});

    ASSERT_EQ(dragged_.size(), 1u);
    EXPECT_FLOAT_EQ(dragged_.back(), 1.0f);
}

TEST_F(PaneBodyTriggerDragTest, ThePointerShowsTheLineCanBeDragged)
{
    showTriggeredTrace(ProcessingMode::Mono, 0.0f);

    paneBody_->mouseMove(mouseAt(*paneBody_, pointAt(0.3f, 0.5f)));
    EXPECT_EQ(paneBody_->getMouseCursor(), juce::MouseCursor(juce::MouseCursor::UpDownResizeCursor));

    paneBody_->mouseMove(mouseAt(*paneBody_, pointAt(0.3f, 0.8f)));
    EXPECT_EQ(paneBody_->getMouseCursor(), juce::MouseCursor(juce::MouseCursor::NormalCursor));
}

TEST_F(PaneBodyTest, NoSourceOscillatorDoesNotAttachCaptureBuffer)
{
    Oscillator oscillator;
    oscillator.setSourceId(SourceId::noSource());

    paneBody_->addOscillator(oscillator);
    paneBody_->resized();

    auto* waveformStack = paneBody_->getWaveformStack();
    ASSERT_NE(waveformStack, nullptr);

    auto* waveform = waveformStack->getWaveformAt(0);
    ASSERT_NE(waveform, nullptr);
    EXPECT_EQ(waveform->getCaptureBuffer(), nullptr);
}

TEST_F(PaneBodyTest, TriggerAppliesToExistingAndLaterAddedWaveforms)
{
    Oscillator const first;
    paneBody_->addOscillator(first);

    const DisplayTriggerSettings trigger{
        .enabled = true, .edge = TriggerEdge::Falling, .level = -0.4f, .hysteresis = 0.02f};
    paneBody_->setTrigger(trigger);

    Oscillator const second;
    paneBody_->addOscillator(second);

    auto* waveformStack = paneBody_->getWaveformStack();
    ASSERT_NE(waveformStack, nullptr);
    ASSERT_EQ(waveformStack->getOscillatorCount(), 2u);
    EXPECT_EQ(waveformStack->getWaveformAt(0)->getTrigger(), trigger);
    EXPECT_EQ(waveformStack->getWaveformAt(1)->getTrigger(), trigger);

    paneBody_->setTrigger({});
    EXPECT_FALSE(waveformStack->getWaveformAt(0)->getTrigger().enabled);
    EXPECT_FALSE(waveformStack->getWaveformAt(1)->getTrigger().enabled);
}
