/*
    MultiScoper - GPU Render Coordinator Implementation
*/

#include "ui/controllers/GpuRenderCoordinator.h"

#include "rendering/effects/TrailsEffect.h"

#include <algorithm>
#include <utility>

namespace multiscoper
{

GpuRenderCoordinator::GpuRenderCoordinator(juce::AudioProcessorEditor& editor, StatusBarComponent& statusBar,
                                           FramePacer& framePacer)
    : statusBar_(statusBar)
    , framePacer_(framePacer)
{
    // Initialize OpenGL Lifecycle Manager
    glManager_ = std::make_unique<OpenGLLifecycleManager>(editor);
}

GpuRenderCoordinator::~GpuRenderCoordinator() { detach(); }

void GpuRenderCoordinator::setGpuRenderingEnabled(bool enabled)
{
    if (glManager_)
    {
        const bool wasEnabled = glManager_->isGpuRenderingEnabled();
        if (enabled && !wasEnabled)
            gpuUnavailableReported_ = false;
        glManager_->setGpuRenderingEnabled(enabled);
        statusBar_.setRenderingMode(enabled ? RenderingMode::OpenGL : RenderingMode::Software);

        // On transition to enabled, seed an explicit repaint so the GL
        // context draws a fresh frame rather than potentially showing
        // garbage pixels until the first signal-driven tick fires. Without
        // this, toggling GPU on while audio is silent leaves a blank /
        // uninitialised framebuffer on screen indefinitely.
        if (!wasEnabled && enabled)
            forceRepaint();
    }
}

bool GpuRenderCoordinator::isGpuRenderingEnabled() const { return glManager_ && glManager_->isGpuRenderingEnabled(); }

GpuStatus GpuRenderCoordinator::getGpuStatus() const { return glManager_ ? glManager_->getGpuStatus() : GpuStatus{}; }

void GpuRenderCoordinator::setOnGpuUnavailable(std::function<void()> callback)
{
    onGpuUnavailable_ = std::move(callback);
}

void GpuRenderCoordinator::checkGpuHealth(const GpuStatus& status)
{
    // contextReady is published after the engine attempt, so "ready without an
    // engine" is a definite failure, never a context that is still coming up.
    const bool engineFailed = status.contextReady && !status.engineReady;
    if (!engineFailed || gpuUnavailableReported_ || !isGpuRenderingEnabled())
        return;

    gpuUnavailableReported_ = true;
    if (onGpuUnavailable_)
        onGpuUnavailable_();
}

namespace
{

/// Visit every waveform of every pane.
template <typename Visit>
void forEachWaveform(const std::vector<std::unique_ptr<PaneComponent>>& panes, Visit&& visit)
{
    for (const auto& pane : panes)
        for (size_t i = 0; pane != nullptr && i < pane->getOscillatorCount(); ++i)
            if (auto* waveform = pane->getWaveformAt(i))
                visit(*waveform);
}

} // namespace

void GpuRenderCoordinator::updateRendering(const std::vector<std::unique_ptr<PaneComponent>>& panes)
{
    bool const gpu = isGpuRenderingEnabled();
    if (gpu)
    {
        checkGpuHealth(glManager_->getGpuStatus());
        if (!isGpuRenderingEnabled())
            return; // The unavailable-GPU handler switched to software rendering
    }

    // Software views paint on the message thread every instance and the host share
    if (!gpu && !framePacer_.tryStartFrame(juce::Time::getMillisecondCounterHiRes()))
        return; // A forced frame stays requested for the next tick

    bool const forced = std::exchange(frameRequested_, false);
    bool anyChanged = forced;
    forEachWaveform(panes, [forced, &anyChanged](WaveformComponent& waveform) {
        if (forced)
            waveform.requestFrame();
        if (waveform.advanceFrame()) // software views repaint themselves in here
            anyChanged = true;
    });

    if (gpu)
        presentGpuFrame(panes, anyChanged);
    else if (anyChanged)
        ++framesDrawn_;
}

double GpuRenderCoordinator::settleSecondsFor(const VisualConfiguration& config)
{
    double const trails = config.trails.enabled ? TrailsEffect::secondsToFadeOut(config.trails.decay) : 0.0;
    return std::max(kMinSettleSeconds, trails);
}

void GpuRenderCoordinator::presentGpuFrame(const std::vector<std::unique_ptr<PaneComponent>>& panes, bool anyChanged)
{
    double const now = juce::Time::getMillisecondCounterHiRes();
    if (anyChanged)
    {
        glManager_->pushWaveformData(panes);
        double settleSeconds = kMinSettleSeconds;
        forEachWaveform(panes, [&settleSeconds](WaveformComponent& waveform) {
            settleSeconds =
                std::max(settleSeconds, settleSecondsFor(VisualConfiguration::getPreset(waveform.getVisualPresetId())));
        });
        settleUntilMs_ = now + (settleSeconds * 1000.0);
        glManager_->triggerRepaint();
        ++framesDrawn_;
    }
    else if (now < settleUntilMs_)
    {
        glManager_->triggerRepaint();
        ++framesDrawn_;
    }
    // else idle: no GL frame, no GPU work
}

void GpuRenderCoordinator::forceRepaint() { frameRequested_ = true; }

void GpuRenderCoordinator::setBackgroundColour(juce::Colour colour)
{
    if (glManager_)
        glManager_->setBackgroundColour(colour);
}

void GpuRenderCoordinator::propagateGpuStateToPanes(const std::vector<std::unique_ptr<PaneComponent>>& panes) const
{
    bool const enabled = isGpuRenderingEnabled();
    forEachWaveform(panes, [enabled](WaveformComponent& waveform) { waveform.setGpuRenderingEnabled(enabled); });
}

void GpuRenderCoordinator::clearWaveforms()
{
    if (glManager_)
    {
        glManager_->clearAllWaveforms();
    }
}

void GpuRenderCoordinator::detach()
{
    if (glManager_)
    {
        glManager_->detach();
    }
}

} // namespace multiscoper
