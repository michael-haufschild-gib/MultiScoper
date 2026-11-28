/*
    MultiScoper - Source activity tests
    What the source picker reports for each track: sending audio, silent, or not processing (decision D29).
*/

#include "core/DecimatingCaptureBuffer.h"
#include "core/InstanceRegistry.h"
#include "core/SharedCaptureBuffer.h"
#include "core/SourceActivity.h"
#include "core/dsp/CaptureQualityConfig.h"
#include "ui/panels/SourceSelectorComponent.h"
#include "ui/theme/ThemeManager.h"

#include <cmath>
#include <gtest/gtest.h>
#include <map>
#include <numbers>

using namespace multiscoper;

namespace
{
constexpr double kRate = 48000.0;

/// A stereo 440 Hz sine at @p amplitude (silence for 0).
juce::AudioBuffer<float> tone(int numSamples, float amplitude)
{
    juce::AudioBuffer<float> block(2, numSamples);
    for (int i = 0; i < numSamples; ++i)
    {
        auto const sample = amplitude * std::sin(2.0f * std::numbers::pi_v<float> * 440.0f * static_cast<float>(i) /
                                                 static_cast<float>(kRate));
        block.setSample(0, i, sample);
        block.setSample(1, i, sample);
    }
    return block;
}

template <typename Buffer>
void writeTone(Buffer& buffer, double seconds, float amplitude)
{
    CaptureFrameMetadata metadata;
    metadata.sampleRate = kRate;
    buffer.write(tone(juce::roundToInt(seconds * kRate), amplitude), metadata);
}

std::uint32_t lastWrite(const IAudioBuffer& buffer) { return buffer.getLatestMetadata().writtenAtMs; }
} // namespace

TEST(SourceActivityTest, ABufferNobodyHasWrittenIsIdle)
{
    SharedCaptureBuffer const buffer;
    EXPECT_EQ(measureSourceActivity(buffer, juce::Time::getMillisecondCounter()), SourceActivity::Idle);
}

TEST(SourceActivityTest, AudioWrittenJustNowIsSignal)
{
    SharedCaptureBuffer buffer;
    writeTone(buffer, 0.1, 0.5f);
    EXPECT_EQ(measureSourceActivity(buffer, lastWrite(buffer)), SourceActivity::Signal);
}

TEST(SourceActivityTest, SilenceWrittenJustNowIsSilent)
{
    SharedCaptureBuffer buffer;
    writeTone(buffer, 0.1, 0.0f);
    EXPECT_EQ(measureSourceActivity(buffer, lastWrite(buffer)), SourceActivity::Silent);
}

TEST(SourceActivityTest, TheSignalFloorIsMinusSixtyDecibels)
{
    SharedCaptureBuffer buffer;
    writeTone(buffer, 0.1, juce::Decibels::decibelsToGain(-66.0f));
    EXPECT_EQ(measureSourceActivity(buffer, lastWrite(buffer)), SourceActivity::Silent);

    writeTone(buffer, 0.1, juce::Decibels::decibelsToGain(-54.0f));
    EXPECT_EQ(measureSourceActivity(buffer, lastWrite(buffer)), SourceActivity::Signal);
}

TEST(SourceActivityTest, OnlyTheNewestTenthOfASecondCounts)
{
    SharedCaptureBuffer buffer;
    writeTone(buffer, 1.0, 0.8f);
    writeTone(buffer, 0.15, 0.0f);
    EXPECT_EQ(measureSourceActivity(buffer, lastWrite(buffer)), SourceActivity::Silent)
        << "a track that just went quiet reads silent, not its loud past";

    writeTone(buffer, 0.01, 0.8f);
    EXPECT_EQ(measureSourceActivity(buffer, lastWrite(buffer)), SourceActivity::Signal);
}

TEST(SourceActivityTest, ABufferNotWrittenForHalfASecondIsIdle)
{
    SharedCaptureBuffer buffer;
    writeTone(buffer, 0.1, 0.5f);
    auto const written = lastWrite(buffer);
    EXPECT_NE(written, 0u) << "every write is stamped";

    EXPECT_EQ(measureSourceActivity(buffer, written + 500), SourceActivity::Signal);
    EXPECT_EQ(measureSourceActivity(buffer, written + 501), SourceActivity::Idle)
        << "the host stopped calling the instance (stopped track, bypass): the audio still in the buffer is old";
}

TEST(SourceActivityTest, AWriteStampedAfterTheClockWasReadIsRecent)
{
    // The audio thread can write between the reader taking "now" and reading the stamp.
    SharedCaptureBuffer buffer;
    writeTone(buffer, 0.1, 0.5f);
    EXPECT_EQ(measureSourceActivity(buffer, lastWrite(buffer) - 5), SourceActivity::Signal);
}

TEST(SourceActivityTest, TheDecimatingBufferLooksBackInItsCaptureRate)
{
    CaptureQualityConfig config;
    config.qualityPreset = QualityPreset::Eco;
    DecimatingCaptureBuffer buffer(config, static_cast<int>(kRate));
    ASSERT_LT(buffer.getCaptureRate(), static_cast<int>(kRate)) << "Eco must decimate for this test to mean anything";

    writeTone(buffer, 1.0, 0.8f);
    EXPECT_EQ(measureSourceActivity(buffer, lastWrite(buffer)), SourceActivity::Signal);

    // 150 ms of silence: a look-back sized at the source rate would reach back into the loud second.
    writeTone(buffer, 0.15, 0.0f);
    EXPECT_EQ(measureSourceActivity(buffer, lastWrite(buffer)), SourceActivity::Silent);
}

TEST(SourceActivityTest, ASourceWhoseInstanceIsGoneIsIdle)
{
    SourceInfo source;
    {
        auto const buffer = std::make_shared<SharedCaptureBuffer>();
        writeTone(*buffer, 0.1, 0.5f);
        source.buffer = buffer;
        EXPECT_EQ(measureSourceActivity(source), SourceActivity::Signal);
    }
    EXPECT_EQ(measureSourceActivity(source), SourceActivity::Idle);
}

TEST(SourceActivityTest, NamesAreStableForJson)
{
    EXPECT_EQ(toString(SourceActivity::Signal), "signal");
    EXPECT_EQ(toString(SourceActivity::Silent), "silent");
    EXPECT_EQ(toString(SourceActivity::Idle), "idle");
}

// ============================================================================
// The source picker
// ============================================================================

class SourcePickerActivityTest : public ::testing::Test
{
protected:
    ThemeManager themeManager;
    InstanceRegistry registry;
    std::shared_ptr<SharedCaptureBuffer> playing = std::make_shared<SharedCaptureBuffer>();
    std::shared_ptr<SharedCaptureBuffer> quiet = std::make_shared<SharedCaptureBuffer>();
    std::shared_ptr<SharedCaptureBuffer> stopped = std::make_shared<SharedCaptureBuffer>();

    void SetUp() override
    {
        registry.setDispatcher([](const std::function<void()>& f) { f(); });
        (void) registry.registerInstance("track-playing", playing, "Playing", 2, kRate);
        (void) registry.registerInstance("track-quiet", quiet, "Quiet", 2, kRate);
        (void) registry.registerInstance("track-stopped", stopped, "Stopped", 2, kRate);
        writeTone(*playing, 0.1, 0.5f);
        writeTone(*quiet, 0.1, 0.0f);
    }

    /// The picker's rows by source name.
    static std::map<juce::String, SourceListItem*> rowsOf(juce::Component& popup)
    {
        std::map<juce::String, SourceListItem*> rows;
        std::function<void(juce::Component&)> visit = [&](juce::Component& component) {
            if (auto* row = dynamic_cast<SourceListItem*>(&component))
                rows[row->getName()] = row;
            for (auto* child : component.getChildren())
                visit(*child);
        };
        visit(popup);
        return rows;
    }
};

TEST_F(SourcePickerActivityTest, ThePickerShowsWhichTracksAreSendingAudio)
{
    SourceSelectorPopup popup(themeManager, registry);
    auto const rows = rowsOf(popup);
    ASSERT_EQ(rows.size(), 3u);

    EXPECT_EQ(rows.at("Playing")->getActivity(), SourceActivity::Signal);
    EXPECT_EQ(rows.at("Quiet")->getActivity(), SourceActivity::Silent);
    EXPECT_EQ(rows.at("Stopped")->getActivity(), SourceActivity::Idle);

    EXPECT_EQ(rows.at("Playing")->getTooltip(), "Sending audio");
    EXPECT_EQ(rows.at("Quiet")->getTooltip(), "Silent");
    EXPECT_EQ(rows.at("Stopped")->getTooltip(), "Not processing (track stopped, bypassed or removed)");
}

TEST_F(SourcePickerActivityTest, AnOpenPickerFollowsATrackThatStartsPlaying)
{
    SourceSelectorPopup popup(themeManager, registry);
    ASSERT_EQ(rowsOf(popup).at("Stopped")->getActivity(), SourceActivity::Idle);

    writeTone(*stopped, 0.1, 0.5f);
    popup.refreshActivity(); // what the open popup's 5 Hz timer runs

    EXPECT_EQ(rowsOf(popup).at("Stopped")->getActivity(), SourceActivity::Signal);
}
