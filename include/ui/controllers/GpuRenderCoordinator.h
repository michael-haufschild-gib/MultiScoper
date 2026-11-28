/*
    MultiScoper - GPU Render Coordinator
    Manages OpenGL lifecycle and rendering state propagation
*/

#pragma once

#include "ui/controllers/FramePacer.h"
#include "ui/controllers/OpenGLLifecycleManager.h"
#include "ui/layout/PaneComponent.h"
#include "ui/panels/StatusBarComponent.h"

#include "rendering/VisualConfiguration.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace multiscoper
{

class GpuRenderCoordinator
{
public:
    /// Create a GPU render coordinator attached to the given editor and status bar. Software
    /// frames wait for framePacer, which every editor in the process shares.
    GpuRenderCoordinator(juce::AudioProcessorEditor& editor, StatusBarComponent& statusBar, FramePacer& framePacer);
    ~GpuRenderCoordinator();

    void setGpuRenderingEnabled(bool enabled);
    bool isGpuRenderingEnabled() const;
    /// Whether the GPU path is really drawing (context, profile, engine).
    [[nodiscard]] GpuStatus getGpuStatus() const;

    /// Called (message thread) when GPU mode cannot draw — the context came up but the
    /// render engine did not (e.g. shaders rejected by the driver). Fires once per enable.
    void setOnGpuUnavailable(std::function<void()> callback);
    /// Inspect the GPU status while GPU rendering is on and report an unusable GPU.
    /// updateRendering() calls this every tick with the live status.
    void checkGpuHealth(const GpuStatus& status);

    /// The editor's per-tick frame driver, in both render modes: advances every waveform one
    /// frame (WaveformComponent::advanceFrame) and presents only what changed. Software views
    /// repaint themselves; in GPU mode changed frames go to the GL renderer, which then keeps
    /// drawing a settle tail (settleSecondsFor) so time-driven effects (trails, film grain) finish.
    /// Software frames are paced by what painting them costs, across every editor (FramePacer).
    void updateRendering(const std::vector<std::unique_ptr<PaneComponent>>& panes);
    /// Frames drawn since this editor opened: ticks whose views repainted (software) or that
    /// asked the GL renderer for a frame. An idle display draws none (ADR-019).
    [[nodiscard]] std::uint64_t getFramesDrawn() const { return framesDrawn_; }
    /// Propagate GPU rendering state (enabled/disabled, context) to each pane.
    void propagateGpuStateToPanes(const std::vector<std::unique_ptr<PaneComponent>>& panes) const;
    /// Clear all registered waveforms from the GPU renderer.
    void clearWaveforms();
    /// Detach the OpenGL context from the editor.
    void detach();

    /// How long the GL scene must keep drawing after the last changed frame of a waveform drawn
    /// with `config`: kMinSettleSeconds so film grain does not freeze mid-step, longer while its
    /// trails are still fading out.
    [[nodiscard]] static double settleSecondsFor(const VisualConfiguration& config);
    static constexpr double kMinSettleSeconds = 0.5;

    /// Present every waveform on the next tick, even when no frame changed.
    /// Callers: scene changes no waveform reports itself (theme change, pane
    /// reorder, oscillator add/remove, resize).
    void forceRepaint();

    /// Push the theme background colour into the GL renderer so the visible
    /// clear matches the active theme.  Components that skip their background
    /// fill in GPU mode rely on this to avoid showing transparent-black in
    /// light themes, which otherwise makes dark text unreadable.
    void setBackgroundColour(juce::Colour colour);

private:
    /// Send changed frames to the GL renderer, or keep the settle tail drawing.
    void presentGpuFrame(const std::vector<std::unique_ptr<PaneComponent>>& panes, bool anyChanged);

    std::unique_ptr<OpenGLLifecycleManager> glManager_;
    StatusBarComponent& statusBar_;
    FramePacer& framePacer_; // Shared by every editor in the process (one message thread)
    std::function<void()> onGpuUnavailable_;
    bool gpuUnavailableReported_ = false;

    // Settle tail: the GL scene keeps drawing until this time (ms, Time::getMillisecondCounterHiRes)
    double settleUntilMs_ = 0.0;
    bool frameRequested_ = true;
    std::uint64_t framesDrawn_ = 0;
};

} // namespace multiscoper
