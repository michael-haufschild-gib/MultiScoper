/*
    MultiScoper - OpenGL Lifecycle Manager
    Manages OpenGL context attachment and renderer lifecycle
*/

#pragma once

#include "rendering/WaveformGLRenderer.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_opengl/juce_opengl.h>

namespace multiscoper
{

class PaneComponent;

class OpenGLLifecycleManager
{
public:
    /// Create a lifecycle manager and allocate an OpenGL context for the editor.
    explicit OpenGLLifecycleManager(juce::AudioProcessorEditor& editor);
    ~OpenGLLifecycleManager();

    void setGpuRenderingEnabled(bool enabled);
    bool isGpuRenderingEnabled() const { return gpuRenderingEnabled_; }

    /// Oldest GL API the waveform shaders compile on (GLSL 3.30 core).
    static inline const juce::OpenGLVersion MIN_GL_VERSION{3, 3};

    /// Pixel format, repaint policy and the core-profile version request applied
    /// before the context is attached.
    static void configureContext(juce::OpenGLContext& context);

    /// Live GPU state; all-false while GPU rendering is off.
    [[nodiscard]] GpuStatus getGpuStatus() const;

    /// Hand every waveform's current frame (trace, bounds, colours, visibility) to the GL
    /// renderer. GpuRenderCoordinator calls it only on ticks where some view reported a
    /// changed frame; continuous VSync-rate repainting is off, so idle editors cost nothing.
    void pushWaveformData(const std::vector<std::unique_ptr<PaneComponent>>& paneComponents);

    /// Request a single repaint on the GL context, from the editor's tick.
    void triggerRepaint();

    /// Push a theme-derived clear colour into the GL renderer.  The renderer
    /// defaults to transparent black, which shows through every pane in GPU
    /// mode regardless of the active theme; call this on theme change and on
    /// initial GPU enable so the visible clear matches `backgroundPane`.
    void setBackgroundColour(juce::Colour colour);

    WaveformGLRenderer* getRenderer() { return renderer_.get(); }
    juce::OpenGLContext& getContext() { return context_; }

    /// Detach the OpenGL context from the editor component.
    void detach();
    /// Remove all registered waveforms from the renderer.
    void clearAllWaveforms();

private:
    juce::AudioProcessorEditor& editor_;
    std::unique_ptr<WaveformGLRenderer> renderer_;
    juce::OpenGLContext context_;
    bool gpuRenderingEnabled_ = false;
    bool isDetached_ = true;
};

} // namespace multiscoper
