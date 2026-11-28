/*
    MultiScoper - Waveform Pass
    Handles rendering of individual waveforms (geometry, grid).
*/

#pragma once

#include "rendering/GridRenderer.h"
#include "rendering/ShaderRegistry.h"
#include "rendering/WaveformGLRenderer.h"
#include "rendering/WaveformRenderState.h"
#include "rendering/WaveformShader.h"

#include <juce_opengl/juce_opengl.h>

#include <memory>
#include <unordered_map>

namespace multiscoper
{

class WaveformPass
{
public:
    /// Create an uninitialized waveform pass.
    WaveformPass();
    ~WaveformPass();

    /// Initialize grid renderer, shader registry, and compile shaders.
    bool initialize(juce::OpenGLContext& context);
    /// Release all GPU resources.
    void shutdown(juce::OpenGLContext& context);

    /// Update render state (trails, timing) before drawing a waveform.
    void prepareRender(const WaveformRenderData& data, WaveformRenderState& state, float deltaTime);
    /// Render the background grid for a waveform pane.
    void renderGrid(const WaveformRenderData& data);
    /// Render waveform geometry using the configured shader.
    void renderWaveformGeometry(const WaveformRenderData& data, const VisualConfiguration& config,
                                float accumulatedTime);

private:
    struct ViewportRect
    {
        int x, y, w, h;
    };
    ViewportRect computePaneViewport(const juce::Rectangle<float>& bounds) const;
    WaveformShader* resolveShader(const juce::String& shaderId);

    // Subsystems
    std::unique_ptr<GridRenderer> gridRenderer_;
    std::unique_ptr<ShaderRegistry> registry_;

    // Compiled per-instance shaders
    std::unordered_map<juce::String, std::unique_ptr<WaveformShader>, JuceStringHash> compiledShaders_;

    juce::OpenGLContext* context_ = nullptr;
    bool initialized_ = false;

    std::vector<juce::Point<float>> goniometerTrace_; // Reused each frame (no per-frame allocation)
};

} // namespace multiscoper
