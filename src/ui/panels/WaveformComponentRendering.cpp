/*
    MultiScoper - Waveform Component Frames and Software Rendering
    Per-tick frame presentation (advanceFrame) and shader-based drawing for the CPU path
*/

#include "ui/panels/WaveformComponent.h"

#include "rendering/GoniometerGeometry.h"
#include "rendering/ShaderRegistry.h"
#include "rendering/WaveformShader.h"

#include <utility>

namespace multiscoper
{

bool WaveformComponent::advanceFrame()
{
    updateOpaqueness(); // follows theme switches, which reach this view only through paint()

    bool const requested = std::exchange(frameRequested_, false);
    if (!isVisible() || presenter_ == nullptr)
        return requested; // a view that was just hidden still reports it, so the GL scene drops it

    // A held view keeps its frame; with a frozen history it renders that history again
    // when something asks for a new frame (a scroll, a setting change).
    if (!holdDisplay_ || (requested && presenter_->isFrozen()))
        presenter_->process();

    auto const revision = presenter_->getFrameRevision();
    bool const changed = requested || revision != presentedRevision_;
    presentedRevision_ = revision;
    if (!changed)
        return false;

    // Any repaint() inside a GPU editor also makes the GL context redraw, so a GPU view
    // repaints only when the overlay it draws over the trace changed.
    auto const overlay = currentOverlayState();
    if (!gpuRenderingEnabled_ || requested || overlay != presentedOverlay_)
        repaint();
    presentedOverlay_ = overlay;
    return true;
}

WaveformComponent::OverlayState WaveformComponent::currentOverlayState() const
{
    if (presenter_ == nullptr)
        return {};
    return {.signalScale = presenter_->getSignalScale(),
            .correlation = presenter_->getCorrelation(),
            .triggered = presenter_->isFrameTriggered(),
            .hasData = presenter_->hasData()};
}

void WaveformComponent::updateOpaqueness()
{
    // A software frame fills the whole view with the pane background, so JUCE can skip
    // painting the pane behind it; a GPU frame stays transparent over the GL trace.
    setOpaque(!gpuRenderingEnabled_ && themeService_.getCurrentTheme().backgroundPane.isOpaque());
}

void WaveformComponent::drawWaveformWithShader(juce::Graphics& g, juce::Rectangle<int> bounds)
{
    auto* shader = shaderRegistry_.getShader(shaderId_);
    if (!shader)
        shader = shaderRegistry_.getShader(shaderRegistry_.getDefaultShaderId());

    if (!shader || !presenter_ || !presenter_->hasData())
        return;

    ShaderRenderParams params;
    params.colour = colour_;
    params.opacity = opacity_;
    params.lineWidth = lineWidth_;
    params.bounds = bounds.toFloat();
    params.isStereo = presenter_->isStereo();
    params.verticalScale = presenter_->getEffectiveScale();

    if (presenter_->getProcessingMode() == ProcessingMode::Goniometer)
    {
        buildGoniometerTrace(goniometerTrace_, presenter_->getDisplayBuffer1(), presenter_->getDisplayBuffer2(),
                             params.bounds, params.verticalScale);
        shader->renderPolylineSoftware(g, goniometerTrace_, params);
        return;
    }

    const auto& buffer2 = presenter_->getDisplayBuffer2();
    const std::vector<float>* channel2Ptr = params.isStereo ? &buffer2 : nullptr;
    shader->renderSoftware(g, presenter_->getDisplayBuffer1(), channel2Ptr, params);
}

} // namespace multiscoper
