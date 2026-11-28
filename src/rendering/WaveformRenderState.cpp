/*
    MultiScoper - Waveform Render State Implementation
*/

#include "rendering/WaveformRenderState.h"

#if MULTISCOPER_ENABLE_OPENGL

using namespace juce::gl;

namespace multiscoper
{

void WaveformRenderState::enableTrails(juce::OpenGLContext& context, int width, int height)
{
    if (trailsEnabled)
    {
        resizeHistoryFBO(context, width, height);
        return;
    }

    // Half float: an 8-bit history rounds a faint trail back to itself, so it never fades out
    for (auto* buffer : {&historyFBO, &nextHistoryFBO})
    {
        *buffer = std::make_unique<Framebuffer>();
        if (!(*buffer)->create(context, width, height, 0, GL_RGBA16F, false))
        {
            disableTrails(context);
            return;
        }
    }

    trailsEnabled = true;
    clearHistory();
}

void WaveformRenderState::disableTrails(juce::OpenGLContext& context)
{
    for (auto* buffer : {&historyFBO, &nextHistoryFBO})
    {
        if (*buffer)
        {
            (*buffer)->destroy(context);
            buffer->reset();
        }
    }
    trailsEnabled = false;
}

void WaveformRenderState::resizeHistoryFBO(juce::OpenGLContext& context, int width, int height)
{
    if (!trailsEnabled || !historyFBO || !nextHistoryFBO)
        return;
    if (historyFBO->width == width && historyFBO->height == height)
        return;

    historyFBO->resize(context, width, height);
    nextHistoryFBO->resize(context, width, height);
    // A re-created texture's contents are undefined
    clearHistory();
}

void WaveformRenderState::clearHistory()
{
    for (auto const* buffer : {&historyFBO, &nextHistoryFBO})
    {
        if (*buffer && (*buffer)->isValid())
        {
            (*buffer)->bind();
            (*buffer)->clear(LinearColour{.alpha = 0.0f}, false);
            (*buffer)->unbind();
        }
    }
}

void WaveformRenderState::updateTiming(float deltaTime)
{
    lastFrameTime = deltaTime;
    accumulatedTime += deltaTime;

    if (accumulatedTime > 1000.0f)
        accumulatedTime = std::fmod(accumulatedTime, 1000.0f);
}

void WaveformRenderState::release(juce::OpenGLContext& context) { disableTrails(context); }

} // namespace multiscoper

#endif // MULTISCOPER_ENABLE_OPENGL
