/*
    MultiScoper - Waveform Render State
    Per-waveform persistent state for the render engine
*/

#pragma once

#include "Framebuffer.h"
#include "VisualConfiguration.h"

#include <memory>
#include <utility>

#if MULTISCOPER_ENABLE_OPENGL

namespace multiscoper
{

/**
 * Persistent per-waveform state for the render engine.
 * Includes history FBOs for trails and visual configuration.
 */
struct WaveformRenderState
{
    int waveformId = 0;

    // Trails (stateful post-processing): the history the next frame fades, and the buffer that
    // frame's history is drawn into
    bool trailsEnabled = false;
    std::unique_ptr<Framebuffer> historyFBO;
    std::unique_ptr<Framebuffer> nextHistoryFBO;

    // Full visual configuration
    VisualConfiguration visualConfig;

    // Frame timing for effects
    float lastFrameTime = 0.0f;
    float accumulatedTime = 0.0f;

    /// Allocate the history framebuffers for trail persistence, cleared to no trail.
    void enableTrails(juce::OpenGLContext& context, int width, int height);
    /// Release the history framebuffers and disable trails.
    void disableTrails(juce::OpenGLContext& context);
    /// Resize the history framebuffers to new dimensions, dropping the trail drawn so far.
    void resizeHistoryFBO(juce::OpenGLContext& context, int width, int height);
    /// Make the history just drawn the one the next frame fades.
    void swapHistory() noexcept { std::swap(historyFBO, nextHistoryFBO); }

    /// Advance accumulated time by the given delta.
    void updateTiming(float deltaTime);
    /// Release all GPU resources owned by this state.
    void release(juce::OpenGLContext& context);

    [[nodiscard]] bool needsHistoryFBO() const { return visualConfig.trails.enabled; }

private:
    void clearHistory();
};

} // namespace multiscoper

#endif // MULTISCOPER_ENABLE_OPENGL
