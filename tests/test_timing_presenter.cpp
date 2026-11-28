#include "core/dsp/TimingConfig.h"
#include "ui/panels/TimingPresenter.h"

#include <gtest/gtest.h>
#include <limits>
#include <vector>

using namespace multiscoper;

class TimingPresenterTest : public ::testing::Test
{
protected:
    TimingPresenter presenter;
};

TEST_F(TimingPresenterTest, DefaultInitialization)
{
    EXPECT_EQ(presenter.getTimingMode(), TimingMode::TIME);
    EXPECT_FLOAT_EQ(presenter.getTimeIntervalMs(), 500.0f);
    EXPECT_FALSE(presenter.isHostSyncEnabled());
    EXPECT_EQ(presenter.getWaveformMode(), WaveformMode::FreeRunning);
}

TEST_F(TimingPresenterTest, SetTimingModeUpdatesStateAndNotifies)
{
    bool notified = false;
    bool stateChanged = false;

    presenter.setOnTimingModeChanged([&](TimingMode mode) {
        notified = true;
        EXPECT_EQ(mode, TimingMode::MELODIC);
    });
    presenter.setOnStateChanged([&] { stateChanged = true; });

    presenter.setTimingMode(TimingMode::MELODIC);

    EXPECT_TRUE(notified);
    EXPECT_TRUE(stateChanged);
    EXPECT_TRUE(presenter.isMelodicMode());
    EXPECT_FALSE(presenter.isTimeMode());
}

TEST_F(TimingPresenterTest, SetTimeIntervalUpdatesStateAndNotifies)
{
    bool notified = false;
    presenter.setOnTimeIntervalChanged([&](float ms) {
        notified = true;
        EXPECT_FLOAT_EQ(ms, 1000.0f);
    });

    presenter.setTimeIntervalMs(1000.0f);

    EXPECT_TRUE(notified);
    EXPECT_FLOAT_EQ(presenter.getTimeIntervalMs(), 1000.0f);
}

TEST_F(TimingPresenterTest, HostSyncToggleUpdatesVisibilityHelpers)
{
    presenter.setTimingMode(TimingMode::MELODIC);
    presenter.setHostSyncEnabled(false);

    EXPECT_TRUE(presenter.shouldShowBPMField());
    EXPECT_FALSE(presenter.shouldShowBPMValue());

    presenter.setHostSyncEnabled(true);

    EXPECT_FALSE(presenter.shouldShowBPMField());
    EXPECT_TRUE(presenter.shouldShowBPMValue());
}

TEST_F(TimingPresenterTest, SyncBadgeVisibility)
{
    presenter.setTimingMode(TimingMode::MELODIC);
    presenter.setHostSyncEnabled(true);
    presenter.setSyncStatus(false);

    EXPECT_FALSE(presenter.shouldShowSyncedBadge());

    presenter.setSyncStatus(true);
    EXPECT_TRUE(presenter.shouldShowSyncedBadge());

    presenter.setTimingMode(TimingMode::TIME);
    EXPECT_FALSE(presenter.shouldShowSyncedBadge());
}

TEST_F(TimingPresenterTest, HostBpmUpdateDoesNotNotifyStateWhenHostBpmIsHidden)
{
    int stateChangedCount = 0;
    presenter.setOnStateChanged([&] { ++stateChangedCount; });

    // Default mode is TIME and host sync is disabled, so host BPM is not visible.
    presenter.setHostBPM(132.0f);

    EXPECT_EQ(stateChangedCount, 0);
    EXPECT_FLOAT_EQ(presenter.getHostBPM(), 132.0f);
}

TEST_F(TimingPresenterTest, HostBpmUpdateNotifiesStateWhenHostBpmIsVisible)
{
    int stateChangedCount = 0;
    presenter.setOnStateChanged([&] { ++stateChangedCount; });

    presenter.setTimingMode(TimingMode::MELODIC);
    presenter.setHostSyncEnabled(true);
    stateChangedCount = 0;

    presenter.setHostBPM(132.0f);

    EXPECT_EQ(stateChangedCount, 1);
    EXPECT_FLOAT_EQ(presenter.getHostBPM(), 132.0f);
}

TEST_F(TimingPresenterTest, WaveformModeChangeRefreshesViewState)
{
    // The view re-reads the dropdown and shows/hides trigger controls on state change,
    // so programmatic mode changes (state restore) must notify it.
    int stateChanges = 0;
    WaveformMode reported = WaveformMode::FreeRunning;
    presenter.setOnStateChanged([&] { ++stateChanges; });
    presenter.setOnWaveformModeChanged([&](WaveformMode mode) { reported = mode; });

    presenter.setWaveformMode(WaveformMode::Triggered);
    EXPECT_EQ(reported, WaveformMode::Triggered);
    EXPECT_EQ(stateChanges, 1);
    EXPECT_TRUE(presenter.isTriggeredMode());

    presenter.setWaveformMode(WaveformMode::Triggered);
    EXPECT_EQ(stateChanges, 1); // No-op set does not re-layout

    presenter.setWaveformMode(WaveformMode::RestartOnNote);
    EXPECT_FALSE(presenter.isTriggeredMode());
}

TEST_F(TimingPresenterTest, TriggerEdgeAndLevelNotifyOnChangeOnly)
{
    std::vector<TriggerEdge> edges;
    std::vector<float> levels;
    presenter.setOnTriggerEdgeChanged([&](TriggerEdge edge) { edges.push_back(edge); });
    presenter.setOnTriggerLevelChanged([&](float level) { levels.push_back(level); });

    EXPECT_EQ(presenter.getTriggerEdge(), TriggerEdge::Rising);
    EXPECT_FLOAT_EQ(presenter.getTriggerLevel(), 0.0f);

    presenter.setTriggerEdge(TriggerEdge::Falling);
    presenter.setTriggerEdge(TriggerEdge::Falling);
    presenter.setTriggerLevel(-0.25f);
    presenter.setTriggerLevel(-0.25f);

    EXPECT_EQ(edges, std::vector<TriggerEdge>{TriggerEdge::Falling});
    EXPECT_EQ(levels, std::vector<float>{-0.25f});
}

TEST_F(TimingPresenterTest, TriggerLevelIsClampedToFullScaleAndRejectsNaN)
{
    presenter.setTriggerLevel(3.0f);
    EXPECT_FLOAT_EQ(presenter.getTriggerLevel(), 1.0f);

    presenter.setTriggerLevel(-7.0f);
    EXPECT_FLOAT_EQ(presenter.getTriggerLevel(), -1.0f);

    presenter.setTriggerLevel(std::numeric_limits<float>::quiet_NaN());
    EXPECT_FLOAT_EQ(presenter.getTriggerLevel(), 0.0f);
}
