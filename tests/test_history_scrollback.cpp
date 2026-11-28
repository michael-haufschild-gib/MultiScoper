/*
    MultiScoper - Hold and scroll back through captured history (PRD 003)

    Bug caught: the capture buffer kept up to 30 s of history ("extended/maximum
    history" buffer sizes), but the display could only ever show the newest window;
    hold froze one frame and nothing could reach the audio before it, so a transient
    noticed a moment too late was gone.
*/

#include "core/FrozenCaptureBuffer.h"
#include "core/SharedCaptureBuffer.h"
#include "ui/components/MultiScoperButton.h"
#include "ui/layout/pane/PaneBody.h"

#include "MultiScoperTestFixtures.h"

#include <gtest/gtest.h>
#include <vector>

using namespace multiscoper;
using namespace multiscoper::test;

namespace
{
constexpr double kRate = 1000.0; // one sample per millisecond keeps the time arithmetic readable
constexpr float kLoud = 0.9f;
constexpr float kQuiet = 0.1f;

/// Appends samples at a constant level on both channels, as an audio block.
void writeLevel(SharedCaptureBuffer& buffer, float level, int samples, int64_t& timestamp)
{
    juce::AudioBuffer<float> block(2, samples);
    for (int ch = 0; ch < 2; ++ch)
        juce::FloatVectorOperations::fill(block.getWritePointer(ch), level, samples);
    CaptureFrameMetadata metadata;
    metadata.sampleRate = kRate;
    metadata.numChannels = 2;
    metadata.numSamples = samples;
    metadata.timestamp = timestamp;
    buffer.write(block, metadata);
    timestamp += samples;
}

/// The level every one of the newest samples of a read shares, or -1 when they differ.
float levelOf(const IAudioBuffer& buffer, int samples)
{
    std::vector<float> out(static_cast<size_t>(samples), -1.0f);
    int const read = buffer.readBlocking(out.data(), samples, 0);
    if (read <= 0)
        return -1.0f;
    for (int i = 1; i < read; ++i)
    {
        if (!juce::exactlyEqual(out[static_cast<size_t>(i)], out[0]))
            return -1.0f;
    }
    return out[0];
}

juce::MouseEvent mouseEventAt(juce::Component& component, juce::Point<float> position,
                              juce::ModifierKeys mods = juce::ModifierKeys())
{
    return {juce::Desktop::getInstance().getMainMouseSource(),
            position,
            mods,
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            &component,
            &component,
            juce::Time::getCurrentTime(),
            position,
            juce::Time::getCurrentTime(),
            1,
            false};
}

juce::MouseWheelDetails wheel(float deltaX, float deltaY)
{
    juce::MouseWheelDetails details{};
    details.deltaX = deltaX;
    details.deltaY = deltaY;
    details.isReversed = false;
    details.isSmooth = true;
    details.isInertial = false;
    return details;
}
} // namespace

// ---------------------------------------------------------------------------
// FrozenCaptureBuffer: a still copy read as if it were the live buffer earlier
// ---------------------------------------------------------------------------

class FrozenCaptureBufferTest : public ::testing::Test
{
protected:
    SharedCaptureBuffer live{8192};
    int64_t timestamp = 50000;

    void SetUp() override
    {
        writeLevel(live, kLoud, 2000, timestamp);  // 4 s .. 2 s before freezing
        writeLevel(live, kQuiet, 2000, timestamp); // the last 2 s
    }
};

TEST_F(FrozenCaptureBufferTest, ACopyReadsWhatTheLiveBufferHeldWhenItWasFrozen)
{
    FrozenCaptureBuffer const frozen(live);
    writeLevel(live, 0.5f, 3000, timestamp); // live audio moves on

    EXPECT_EQ(frozen.getFrozenSamples(), 4000);
    EXPECT_DOUBLE_EQ(frozen.getSampleRate(), kRate);
    EXPECT_FLOAT_EQ(levelOf(frozen, 100), kQuiet) << "the copy still ends at the moment of freezing";
    EXPECT_FLOAT_EQ(levelOf(live, 100), 0.5f);
}

TEST_F(FrozenCaptureBufferTest, AViewOffsetMovesEveryReadBackInTime)
{
    auto const frozenAt = live.getLatestMetadata().timestamp;
    FrozenCaptureBuffer frozen(live);
    frozen.setViewOffset(2500);

    EXPECT_FLOAT_EQ(levelOf(frozen, 100), kLoud) << "2.5 s back is inside the loud part";
    EXPECT_NEAR(frozen.getRMSLevel(0, 100), kLoud, 1e-6f);
    EXPECT_NEAR(frozen.getPeakLevel(1, 100), kLoud, 1e-6f);
    EXPECT_EQ(frozen.getAvailableSamples(), 1500u) << "only audio before the view end is readable";
    EXPECT_EQ(frozen.getLatestMetadata().timestamp, frozenAt - 2500) << "timeline positions move with the view";

    juce::AudioBuffer<float> stereo(2, 200);
    ASSERT_EQ(frozen.readBlocking(stereo, 200), 200);
    EXPECT_FLOAT_EQ(stereo.getSample(1, 199), kLoud) << "both channels move together";
}

TEST_F(FrozenCaptureBufferTest, TheViewStaysInsideTheCopy)
{
    FrozenCaptureBuffer frozen(live);

    frozen.setViewOffset(3950);
    std::vector<float> out(100);
    EXPECT_EQ(frozen.readBlocking(out.data(), 100, 0), 50) << "near the oldest audio a read returns what exists";

    frozen.setViewOffset(1'000'000);
    EXPECT_EQ(frozen.getViewOffset(), 4000);
    EXPECT_EQ(frozen.readBlocking(out.data(), 100, 0), 0);

    frozen.setViewOffset(-10);
    EXPECT_EQ(frozen.getViewOffset(), 0);
}

TEST(FrozenCaptureBufferEmptyTest, FreezingABufferWithNoAudioHoldsNothing)
{
    SharedCaptureBuffer const live{1024};
    FrozenCaptureBuffer const frozen(live);

    EXPECT_EQ(frozen.getFrozenSamples(), 0);
    std::vector<float> out(16);
    EXPECT_EQ(frozen.readBlocking(out.data(), 16, 0), 0);
}

// ---------------------------------------------------------------------------
// The pane flow: hold, scroll back, scrub, go live
// ---------------------------------------------------------------------------

class HistoryScrollbackTest : public MultiScoperPluginTestFixture
{
protected:
    std::unique_ptr<PaneBody> body;
    std::shared_ptr<SharedCaptureBuffer> live = std::make_shared<SharedCaptureBuffer>(8192);
    int64_t timestamp = 0;
    std::vector<bool> holdRequests;

    void SetUp() override
    {
        MultiScoperPluginTestFixture::SetUp();
        body = std::make_unique<PaneBody>(*processor, getRegistry(), getThemeManager(), getShaderRegistry(),
                                          processor->getFramePacer());
        body->setBounds(0, 0, 640, 320);

        Oscillator oscillator;
        oscillator.setProcessingMode(ProcessingMode::Mono);
        body->addOscillator(oscillator);
        body->setAutoScale(false);
        body->setDisplaySamples(100); // a 0.1 s window
        body->setSampleRate(static_cast<int>(kRate));
        waveform()->setCaptureBuffer(live);
        body->resized();

        // What PaneComponent does: it owns the hold state and applies requests.
        body->onHoldChangeRequested = [this](bool held) {
            holdRequests.push_back(held);
            body->setHoldDisplay(held);
        };

        writeLevel(*live, kLoud, 2000, timestamp);
        writeLevel(*live, kQuiet, 2000, timestamp);
    }

    void TearDown() override
    {
        body.reset();
        MultiScoperPluginTestFixture::TearDown();
    }

    WaveformComponent* waveform() { return body->getWaveformStack()->getWaveformAt(0); }
    HistoryTimeline& timeline() { return *body->getHistoryTimeline(); }

    /// The level the trace shows after the next display tick.
    float shownLevel()
    {
        waveform()->advanceFrame();
        return waveform()->getDisplayedPeaks().primary;
    }

    void scroll(float deltaX, float deltaY = 0.0f, juce::ModifierKeys mods = juce::ModifierKeys())
    {
        body->mouseWheelMove(mouseEventAt(*body, {320.0f, 100.0f}, mods), wheel(deltaX, deltaY));
    }

    void clickTrack(float fractionFromLeft)
    {
        auto const track = timeline().getTrackBounds();
        juce::Point<float> const at{track.getX() + fractionFromLeft * track.getWidth(), track.getCentreY()};
        timeline().mouseDown(mouseEventAt(timeline(), at));
    }
};

TEST_F(HistoryScrollbackTest, HoldingShowsTheMomentOfFreezingWithItsTimeline)
{
    EXPECT_NEAR(shownLevel(), kQuiet, 1e-4f);
    EXPECT_FALSE(timeline().isVisible()) << "no scrubber while live";

    body->setHoldDisplay(true);
    writeLevel(*live, 0.5f, 500, timestamp);

    EXPECT_NEAR(shownLevel(), kQuiet, 1e-4f) << "held: the input moved on, the display did not";
    ASSERT_TRUE(timeline().isVisible());
    EXPECT_DOUBLE_EQ(timeline().getState().lengthSeconds, 4.0);
    EXPECT_DOUBLE_EQ(timeline().getState().windowSeconds, 0.1);
    EXPECT_DOUBLE_EQ(timeline().getState().offsetSeconds, 0.0);
    EXPECT_LE(body->getWaveformStack()->getBottom(), timeline().getY()) << "the scrubber sits under the traces";

    auto const view = waveform()->getHistoryView();
    ASSERT_TRUE(view.has_value());
    EXPECT_DOUBLE_EQ(view->lengthSeconds, 4.0);
}

TEST_F(HistoryScrollbackTest, ScrollingSidewaysMovesTheViewBackToAudioThatHasPassed)
{
    body->setHoldDisplay(true);

    for (int i = 0; i < 11; ++i)
        scroll(1.0f); // each unit moves two windows (0.2 s) into the past

    EXPECT_NEAR(body->getWaveformStack()->getHistoryOffsetSeconds(), 2.2, 1e-9);
    EXPECT_NEAR(shownLevel(), kLoud, 1e-4f) << "2.2 s back the loud part is on screen again";
    EXPECT_EQ(historyOffsetText(timeline().getState().offsetSeconds),
              juce::String(juce::CharPointer_UTF8("\xe2\x88\x92")) + "2.20 s");

    scroll(-11.0f);
    EXPECT_DOUBLE_EQ(body->getWaveformStack()->getHistoryOffsetSeconds(), 0.0) << "forward stops at now";
    EXPECT_NEAR(shownLevel(), kQuiet, 1e-4f);
    EXPECT_EQ(historyOffsetText(0.0), "now");
}

TEST_F(HistoryScrollbackTest, ScrollingBackWhileLiveHoldsThePaneFirst)
{
    scroll(-1.0f);
    EXPECT_TRUE(holdRequests.empty()) << "live audio has no future to scroll into";

    scroll(0.0f, 1.0f);
    EXPECT_TRUE(holdRequests.empty()) << "plain vertical scrolling is left to the editor";

    scroll(1.0f);
    ASSERT_EQ(holdRequests, std::vector<bool>{true}) << "scrolling back freezes the display (PRD 003)";
    EXPECT_TRUE(body->getWaveformStack()->isHeld());
    EXPECT_NEAR(body->getWaveformStack()->getHistoryOffsetSeconds(), 0.2, 1e-9);
}

TEST_F(HistoryScrollbackTest, ShiftWheelScrollsTimeForAMouseWithoutASidewaysWheel)
{
    body->setHoldDisplay(true);
    scroll(0.0f, 0.0f);
    scroll(0.0f, 1.0f);
    EXPECT_DOUBLE_EQ(body->getWaveformStack()->getHistoryOffsetSeconds(), 0.0) << "vertical alone does not move time";

    scroll(0.0f, 1.0f, juce::ModifierKeys(juce::ModifierKeys::shiftModifier));
    EXPECT_NEAR(body->getWaveformStack()->getHistoryOffsetSeconds(), 0.2, 1e-9);
}

TEST_F(HistoryScrollbackTest, TheTimelineScrubsThroughHistoryAndLiveReleasesTheHold)
{
    body->setHoldDisplay(true);

    clickTrack(0.0f); // the oldest audio, at the left end
    EXPECT_NEAR(body->getWaveformStack()->getHistoryOffsetSeconds(), 3.9, 1e-9) << "a full window stays inside history";
    EXPECT_NEAR(shownLevel(), kLoud, 1e-4f);

    clickTrack(1.0f); // now, at the right end
    EXPECT_DOUBLE_EQ(body->getWaveformStack()->getHistoryOffsetSeconds(), 0.0);

    timeline().keyPressed(juce::KeyPress(juce::KeyPress::leftKey));
    EXPECT_NEAR(body->getWaveformStack()->getHistoryOffsetSeconds(), 0.025, 1e-9) << "arrows step a quarter window";
    timeline().keyPressed(juce::KeyPress(juce::KeyPress::homeKey));
    EXPECT_NEAR(body->getWaveformStack()->getHistoryOffsetSeconds(), 3.9, 1e-9);
    timeline().keyPressed(juce::KeyPress(juce::KeyPress::endKey));
    EXPECT_DOUBLE_EQ(body->getWaveformStack()->getHistoryOffsetSeconds(), 0.0);

    MultiScoperButton* liveButton = nullptr;
    for (auto* child : timeline().getChildren())
    {
        if (auto* button = dynamic_cast<MultiScoperButton*>(child))
            liveButton = button;
    }
    ASSERT_NE(liveButton, nullptr);
    ASSERT_EQ(liveButton->getText(), "Live");
    liveButton->triggerClick(); // a click (the button's own hit test needs an on-screen peer)

    ASSERT_EQ(holdRequests, std::vector<bool>{false});
    EXPECT_FALSE(body->getWaveformStack()->isHeld());
    EXPECT_FALSE(timeline().isVisible());
    EXPECT_FALSE(waveform()->getHistoryView().has_value());
    writeLevel(*live, 0.5f, 500, timestamp);
    EXPECT_NEAR(shownLevel(), 0.5f, 1e-4f) << "released: the display follows the input again";
}

TEST_F(HistoryScrollbackTest, DraggingTheViewKeepsItWhereItWasGrabbed)
{
    body->setHoldDisplay(true);
    body->setHistoryOffsetSeconds(2.0);
    auto const track = timeline().getTrackBounds();
    auto const xAt = [&](double secondsBeforeNow) {
        return track.getRight() - static_cast<float>(secondsBeforeNow / 4.0) * track.getWidth();
    };

    // Grab the view 0.04 s from its end and drag it 1 s further back.
    timeline().mouseDown(mouseEventAt(timeline(), {xAt(2.04), track.getCentreY()}));
    EXPECT_NEAR(body->getWaveformStack()->getHistoryOffsetSeconds(), 2.0, 0.01) << "grabbing does not jump the view";
    timeline().mouseDrag(mouseEventAt(timeline(), {xAt(3.04), track.getCentreY()}));
    EXPECT_NEAR(body->getWaveformStack()->getHistoryOffsetSeconds(), 3.0, 0.01);
}

TEST_F(HistoryScrollbackTest, ALongerWindowKeepsAHeldViewInsideHistory)
{
    body->setHoldDisplay(true);
    body->setHistoryOffsetSeconds(10.0);
    EXPECT_NEAR(body->getWaveformStack()->getHistoryOffsetSeconds(), 3.9, 1e-9);

    body->setDisplaySamples(1000); // a 1 s window
    EXPECT_NEAR(body->getWaveformStack()->getHistoryOffsetSeconds(), 3.0, 1e-9);
    EXPECT_NEAR(timeline().getState().offsetSeconds, 3.0, 1e-9) << "the scrubber follows the clamp";
    EXPECT_DOUBLE_EQ(timeline().getState().windowSeconds, 1.0);
}

TEST_F(HistoryScrollbackTest, HoldingAgainKeepsTheMomentAlreadyFrozen)
{
    body->setHoldDisplay(true);
    body->setHistoryOffsetSeconds(1.0);
    writeLevel(*live, 0.5f, 3000, timestamp);

    body->setHoldDisplay(true);
    EXPECT_NEAR(body->getWaveformStack()->getHistoryOffsetSeconds(), 1.0, 1e-9);
    body->setHistoryOffsetSeconds(0.0);
    EXPECT_NEAR(shownLevel(), kQuiet, 1e-4f) << "still the audio of the first freeze";
}

// ---------------------------------------------------------------------------
// A held view outlives what it is shown in: rebuilt panes, added and rebound traces
// ---------------------------------------------------------------------------

TEST_F(HistoryScrollbackTest, ARebuiltPaneKeepsTheFrozenMomentAndWhereTheViewWas)
{
    body->setHoldDisplay(true);
    body->setHistoryOffsetSeconds(2.5);       // inside the loud part
    writeLevel(*live, 0.5f, 3000, timestamp); // live audio moves on during the rebuild
    auto held = body->getHeldHistory();
    ASSERT_TRUE(held.has_value());
    body.reset(); // the old pane is gone, as when the panel controller rebuilds its panes

    PaneBody rebuilt(*processor, getRegistry(), getThemeManager(), getShaderRegistry(), processor->getFramePacer());
    rebuilt.setBounds(0, 0, 640, 320);
    Oscillator oscillator;
    oscillator.setProcessingMode(ProcessingMode::Mono);
    rebuilt.addOscillator(oscillator);
    rebuilt.setAutoScale(false);
    rebuilt.setDisplaySamples(100);
    rebuilt.setSampleRate(static_cast<int>(kRate));
    auto* trace = rebuilt.getWaveformStack()->getWaveformAt(0);
    trace->setCaptureBuffer(live);

    rebuilt.holdWith(std::move(*held));

    EXPECT_TRUE(rebuilt.getWaveformStack()->isHeld());
    EXPECT_DOUBLE_EQ(rebuilt.getWaveformStack()->getHistoryOffsetSeconds(), 2.5);
    trace->advanceFrame();
    EXPECT_NEAR(trace->getDisplayedPeaks().primary, kLoud, 1e-4f) << "2.5 s before the original moment, not live";
    ASSERT_TRUE(rebuilt.getHistoryTimeline()->isVisible());
    EXPECT_DOUBLE_EQ(rebuilt.getHistoryTimeline()->getState().lengthSeconds, 4.0)
        << "the copy made when the user froze, not a new one of the 7 s the input has now";
}

class HeldHistorySecondSourceTest : public HistoryScrollbackTest
{
protected:
    std::shared_ptr<SharedCaptureBuffer> other = std::make_shared<SharedCaptureBuffer>(8192);
    SourceId otherId;
    int64_t otherTimestamp = 0;

    void SetUp() override
    {
        HistoryScrollbackTest::SetUp();
        writeLevel(*other, kLoud, 2000, otherTimestamp);
        writeLevel(*other, 0.7f, 2000, otherTimestamp);
        otherId = getRegistry().registerInstance("held-history-other", other, "Other", 2, kRate);
    }

    void TearDown() override
    {
        getRegistry().unregisterInstance(otherId);
        HistoryScrollbackTest::TearDown();
    }

    /// The level a trace shows after the next display tick.
    static float levelShownBy(WaveformComponent& trace)
    {
        trace.advanceFrame();
        return trace.getDisplayedPeaks().primary;
    }
};

TEST_F(HeldHistorySecondSourceTest, ATraceAddedToAHeldPaneIsHeldAtTheSameOffset)
{
    body->setHoldDisplay(true);
    body->setHistoryOffsetSeconds(2.5);

    Oscillator added;
    added.setSourceId(otherId);
    added.setProcessingMode(ProcessingMode::Mono);
    body->addOscillator(added);
    writeLevel(*other, 0.2f, 500, otherTimestamp); // its input moves on

    auto* trace = body->getWaveformStack()->getWaveformAt(1);
    ASSERT_NE(trace, nullptr);
    EXPECT_TRUE(trace->isHoldDisplayEnabled());
    EXPECT_NEAR(levelShownBy(*trace), kLoud, 1e-4f) << "frozen when added, 2.5 s back like the rest of the pane";
    EXPECT_NEAR(shownLevel(), kLoud, 1e-4f) << "the first trace keeps its view";
}

TEST_F(HeldHistorySecondSourceTest, ATraceSwitchedToAnotherSourceWhileHeldShowsThatSourceHeld)
{
    body->setHoldDisplay(true);
    auto const oscillatorId = body->getWaveformStack()->getOscillatorAt(0)->getId();

    body->updateOscillatorSource(oscillatorId, otherId);
    writeLevel(*other, 0.2f, 500, otherTimestamp);

    EXPECT_NEAR(shownLevel(), 0.7f, 1e-4f) << "the new source, frozen when switched to; not the old copy, not live";
    auto const held = body->getHeldHistory();
    ASSERT_TRUE(held.has_value());
    EXPECT_EQ(held->copies.size(), 1u) << "the old source's copy is dropped";
    EXPECT_TRUE(held->copies.contains(other));
}
