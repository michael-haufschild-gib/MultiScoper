/*
    MultiScoper - Performance Metrics Controller Implementation
*/

#include "ui/managers/PerformanceMetricsController.h"

#include "core/MultiScoperState.h"
#include "core/dsp/CaptureQualityConfig.h"
#include "core/interfaces/IAudioDataProvider.h"
#include "core/interfaces/IInstanceRegistry.h"

#include <cmath>
#include <cstdint>
#include <utility>

namespace multiscoper
{

PerformanceMetricsController::PerformanceMetricsController(IAudioDataProvider& dataProvider,
                                                           IInstanceRegistry& instanceRegistry,
                                                           StatusBarComponent& statusBar, FrameCounter framesDrawn)
    : dataProvider_(dataProvider)
    , instanceRegistry_(instanceRegistry)
    , statusBar_(statusBar)
    , framesDrawn_(std::move(framesDrawn))
{
    restartReadings();
}

void PerformanceMetricsController::restartReadings()
{
    fpsWindowOpen_ = false;

    // Restore sentinel values so the first update() after reset unconditionally
    // repaints the status bar even if the new metric lands within the change
    // threshold of the previously displayed value.
    lastCpuUsage_ = -1.0f;
    cpuSum_ = 0.0;
    cpuSamples_ = 0;
    cpuWindowStart_ = juce::Time::getMillisecondCounterHiRes();
    lastMemoryMB_ = -1.0f;
    lastFpsDisplayed_ = -1.0f;
    lastOscillatorCount_ = -1;
    lastSourceCount_ = -1;
}

void PerformanceMetricsController::update() { update(juce::Time::getMillisecondCounterHiRes()); }

void PerformanceMetricsController::update(double nowMs)
{
    // Each status label repaints itself only when its text changes.
    publishFps(nowMs);
    publishCpu(nowMs);
    publishCaptureFootprint();
}

void PerformanceMetricsController::publishFps(double nowMs)
{
    auto const frames = framesDrawn_ ? framesDrawn_() : 0;
    if (!fpsWindowOpen_ || frames < fpsWindowFrames_)
    {
        fpsWindowOpen_ = true;
        fpsWindowStart_ = nowMs;
        fpsWindowFrames_ = frames;
        return;
    }
    if (nowMs - fpsWindowStart_ < FPS_WINDOW_MS)
        return;

    auto const fps =
        static_cast<float>(static_cast<double>(frames - fpsWindowFrames_) * 1000.0 / (nowMs - fpsWindowStart_));
    fpsWindowStart_ = nowMs;
    fpsWindowFrames_ = frames;

    // Show it when it drifts >= 2 (users can't tell 58 vs 58.4), on the first reading after a
    // reset, and whenever the display goes idle or starts drawing again
    bool const idleChanged = juce::exactlyEqual(fps, 0.0f) != juce::exactlyEqual(lastFpsDisplayed_, 0.0f);
    if (lastFpsDisplayed_ < 0.0f || idleChanged || std::abs(fps - lastFpsDisplayed_) >= 2.0f)
    {
        statusBar_.setFps(fps);
        lastFpsDisplayed_ = fps;
    }
}

void PerformanceMetricsController::publishCpu(double nowMs)
{
    cpuSum_ += static_cast<double>(dataProvider_.getCpuUsage());
    ++cpuSamples_;

    // The first reading after a reset shows at once; later ones once per window.
    if (lastCpuUsage_ >= 0.0f && nowMs - cpuWindowStart_ < CPU_PUBLISH_INTERVAL_MS)
        return;

    auto const cpu = static_cast<float>(cpuSum_ / static_cast<double>(cpuSamples_));
    statusBar_.setCpuUsage(cpu);
    lastCpuUsage_ = cpu;
    cpuSum_ = 0.0;
    cpuSamples_ = 0;
    cpuWindowStart_ = nowMs;
}

void PerformanceMetricsController::publishCaptureFootprint()
{
    // Memory usage — computed from capture quality config and source count.
    // Each source gets one DecimatingCaptureBuffer sized per the quality config.
    auto const captureConfig = dataProvider_.getState().getCaptureQualityConfig();
    size_t const perBufferBytes =
        captureConfig.calculateMemoryUsageBytes(static_cast<int>(dataProvider_.getSampleRate()));
    size_t const sourceCount = instanceRegistry_.getSourceCount();
    size_t const totalBytes = perBufferBytes * sourceCount;
    float const memoryMB = static_cast<float>(totalBytes) / (1024.0f * 1024.0f);
    if (std::abs(memoryMB - lastMemoryMB_) >= 0.1f)
    {
        statusBar_.setMemoryUsage(memoryMB);
        lastMemoryMB_ = memoryMB;
    }

    // Oscillator and source counts.
    int const oscillatorCount = dataProvider_.getState().getOscillatorCount();
    if (oscillatorCount != lastOscillatorCount_)
    {
        statusBar_.setOscillatorCount(oscillatorCount);
        lastOscillatorCount_ = oscillatorCount;
    }

    int const sourceCountInt = static_cast<int>(sourceCount);
    if (sourceCountInt != lastSourceCount_)
    {
        statusBar_.setSourceCount(sourceCountInt);
        lastSourceCount_ = sourceCountInt;
    }
}

} // namespace multiscoper
