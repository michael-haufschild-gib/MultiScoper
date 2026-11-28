/*
    MultiScoper - Timing Presenter Implementation
*/

#include "ui/panels/TimingPresenter.h"

#include <cmath>

namespace multiscoper
{

TimingPresenter::TimingPresenter() = default;

void TimingPresenter::setTimingMode(TimingMode mode)
{
    if (currentMode_ != mode)
    {
        currentMode_ = mode;
        if (onTimingModeChanged_)
            onTimingModeChanged_(mode);
        notifyStateChanged();
    }
}

void TimingPresenter::setTimeIntervalMs(float ms)
{
    if (std::abs(currentTimeIntervalMs_ - ms) > 1e-4f)
    {
        currentTimeIntervalMs_ = ms;
        if (onTimeIntervalChanged_)
            onTimeIntervalChanged_(ms);
        // No state change (layout) needed usually
    }
}

void TimingPresenter::setNoteInterval(NoteInterval interval)
{
    if (currentNoteInterval_ != interval)
    {
        currentNoteInterval_ = interval;
        if (onNoteIntervalChanged_)
            onNoteIntervalChanged_(interval);
    }
}

void TimingPresenter::setHostSyncEnabled(bool enabled)
{
    if (hostSyncEnabled_ != enabled)
    {
        hostSyncEnabled_ = enabled;
        if (onHostSyncChanged_)
            onHostSyncChanged_(enabled);
        notifyStateChanged();
    }
}

void TimingPresenter::setWaveformMode(WaveformMode mode)
{
    if (waveformMode_ != mode)
    {
        waveformMode_ = mode;
        if (onWaveformModeChanged_)
            onWaveformModeChanged_(mode);
        // The view shows the selected mode and, for Triggered, the edge/level controls.
        notifyStateChanged();
    }
}

void TimingPresenter::setTriggerEdge(TriggerEdge edge)
{
    if (triggerEdge_ != edge)
    {
        triggerEdge_ = edge;
        if (onTriggerEdgeChanged_)
            onTriggerEdgeChanged_(edge);
        notifyStateChanged();
    }
}

void TimingPresenter::setTriggerLevel(float level)
{
    level = std::isfinite(level) ? juce::jlimit(-1.0f, 1.0f, level) : 0.0f;
    if (std::abs(triggerLevel_ - level) > 1e-4f)
    {
        triggerLevel_ = level;
        if (onTriggerLevelChanged_)
            onTriggerLevelChanged_(level);
        notifyStateChanged();
    }
}

void TimingPresenter::setHostBPM(float bpm)
{
    if (std::abs(hostBPM_ - bpm) > 1e-4f)
    {
        hostBPM_ = bpm;
        // Host BPM only affects visible UI while displaying host-synced melodic mode.
        if (shouldShowBPMValue())
            notifyStateChanged();
    }
}

void TimingPresenter::setInternalBPM(float bpm)
{
    if (std::abs(internalBPM_ - bpm) > 1e-4f)
    {
        internalBPM_ = bpm;
        if (onBPMChanged_)
            onBPMChanged_(bpm);
    }
}

void TimingPresenter::setSyncStatus(bool synced)
{
    if (isSynced_ != synced)
    {
        isSynced_ = synced;
        if (onSyncStatusChanged_)
            onSyncStatusChanged_(synced);
        notifyStateChanged();
    }
}

void TimingPresenter::notifyStateChanged()
{
    if (onStateChanged_)
        onStateChanged_();
}

} // namespace multiscoper
