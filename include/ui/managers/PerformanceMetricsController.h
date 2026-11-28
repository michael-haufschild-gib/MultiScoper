/*
    MultiScoper - Performance Metrics Controller
    Handles calculation and reporting of performance metrics (FPS, CPU, Memory)
*/

#pragma once

#include "ui/panels/StatusBarComponent.h"

#include <cstdint>
#include <functional>

namespace multiscoper
{

class IAudioDataProvider;
class IInstanceRegistry;

class PerformanceMetricsController
{
public:
    /// How many frames the editor has drawn so far (GpuRenderCoordinator::getFramesDrawn).
    using FrameCounter = std::function<std::uint64_t()>;

    /// Construct the metrics controller wiring data sources to the status bar display.
    PerformanceMetricsController(IAudioDataProvider& dataProvider, IInstanceRegistry& instanceRegistry,
                                 StatusBarComponent& statusBar, FrameCounter framesDrawn);
    ~PerformanceMetricsController() = default;

    /// Publish the readouts that changed; called once per editor tick.
    void update();
    /// update() at a given time, in milliseconds on the getMillisecondCounterHiRes clock.
    void update(double nowMs);
    /// Forget the accumulated readings, so the next update() shows fresh values at once.
    void restartReadings();

private:
    IAudioDataProvider& dataProvider_;
    IInstanceRegistry& instanceRegistry_;
    StatusBarComponent& statusBar_;
    FrameCounter framesDrawn_;

    /// Labels repaint when their text changes, and inside a GPU editor every repaint is
    /// a full GL frame. CPU load is therefore shown as its mean over this window, which
    /// also makes the number readable instead of flickering every tick.
    static constexpr double CPU_PUBLISH_INTERVAL_MS = 500.0;

    void publishFps(double nowMs);
    void publishCpu(double nowMs);
    void publishCaptureFootprint();

    double cpuWindowStart_ = 0.0;
    double cpuSum_ = 0.0;
    int cpuSamples_ = 0;

    // Frame rate: frames drawn over a one-second window (the editor's ticks are not frames:
    // an idle display draws none)
    static constexpr double FPS_WINDOW_MS = 1000.0;
    bool fpsWindowOpen_ = false;
    double fpsWindowStart_ = 0.0;
    std::uint64_t fpsWindowFrames_ = 0;

    // Cached last-displayed values so we only repaint the status bar when
    // something the user would actually notice has changed.
    float lastCpuUsage_ = -1.0f;
    float lastMemoryMB_ = -1.0f;
    float lastFpsDisplayed_ = -1.0f;
    int lastOscillatorCount_ = -1;
    int lastSourceCount_ = -1;
};

} // namespace multiscoper
