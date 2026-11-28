/*
    MultiScoper - Waveform Component Implementation
*/

#include "ui/panels/WaveformComponent.h"

#include "ui/controllers/FramePacer.h"
#include "ui/panels/CorrelationMeter.h"
#include "ui/panels/TriggerIndicator.h"
#include "ui/theme/ThemeManager.h"

#include "rendering/ShaderRegistry.h"
#include "rendering/VisualConfiguration.h"
#include "rendering/WaveformLanes.h"
#include "rendering/WaveformShader.h"

#include <type_traits>
#if MULTISCOPER_ENABLE_OPENGL
    #include "rendering/WaveformGLRenderer.h"

    #include <juce_audio_processors/juce_audio_processors.h>
#endif

namespace multiscoper
{

// Static counter for unique waveform IDs
std::atomic<int> WaveformComponent::nextWaveformId_{1};

//==============================================================================
// Accessibility Handler for WaveformComponent
//==============================================================================
class WaveformComponentAccessibilityHandler : public juce::AccessibilityHandler
{
public:
    explicit WaveformComponentAccessibilityHandler(WaveformComponent& waveform)
        : juce::AccessibilityHandler(waveform, juce::AccessibilityRole::image)
        , waveform_(waveform)
    {
    }

    juce::String getTitle() const override
    {
        // Build title based on processing mode
        switch (waveform_.getProcessingMode())
        {
            case ProcessingMode::FullStereo:
                return "Stereo Waveform Display";
            case ProcessingMode::Mono:
                return "Mono Waveform Display";
            case ProcessingMode::Left:
                return "Left Channel Waveform";
            case ProcessingMode::Right:
                return "Right Channel Waveform";
            case ProcessingMode::Mid:
                return "Mid Signal Waveform";
            case ProcessingMode::Side:
                return "Side Signal Waveform";
            case ProcessingMode::Goniometer:
                return "Stereo Field Goniometer";
        }
        return "Waveform Display";
    }

    juce::String getDescription() const override
    {
        if (!waveform_.hasWaveformData())
        {
            return "No Signal";
        }

        // Peak and RMS in dB for the screen reader
        const auto dB = [](float level) {
            return level > 0.0001f ? juce::String(20.0f * std::log10(level), 1) + " dB" : juce::String("-inf dB");
        };
        juce::String description = "Peak: " + dB(waveform_.getPeakLevel()) + ", RMS: " + dB(waveform_.getRMSLevel());
        if (const auto correlation = waveform_.getCorrelation())
            description << ", Correlation: " << juce::String(*correlation, 2);
        return description;
    }

    juce::String getHelp() const override { return "Audio waveform visualization. Peak and RMS levels are announced."; }

private:
    WaveformComponent& waveform_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WaveformComponentAccessibilityHandler)
};

std::unique_ptr<juce::AccessibilityHandler> WaveformComponent::createAccessibilityHandler()
{
    return std::make_unique<WaveformComponentAccessibilityHandler>(*this);
}

WaveformComponent::WaveformComponent(IThemeService& themeService, ShaderRegistry& shaderRegistry,
                                     FramePacer& framePacer)
    : themeService_(themeService)
    , shaderRegistry_(shaderRegistry)
    , framePacer_(framePacer)
    , presenter_(std::make_unique<WaveformPresenter>())
    , gridRenderer_(std::make_unique<SoftwareGridRenderer>(themeService))
    , visualPresetId_("default")
    , waveformId_(nextWaveformId_.fetch_add(1))
{
    updateOpaqueness();
}

WaveformComponent::~WaveformComponent() = default;

void WaveformComponent::paint(juce::Graphics& g)
{
    auto const paintStarted = juce::Time::getMillisecondCounterHiRes();
    const juce::ScopeGuard measurePaint{
        [this, paintStarted] { framePacer_.painted(juce::Time::getMillisecondCounterHiRes() - paintStarted); }};
    auto const bounds = getLocalBounds();

    const auto& theme = themeService_.getCurrentTheme();

    // FIX: Only draw background in software mode - in GPU mode, OpenGL renders directly
    // and filling background here would cover the GL waveform
    if (!gpuRenderingEnabled_)
    {
        g.setColour(theme.backgroundPane);
        g.fillRect(bounds);
    }

    // Draw highlight border if selected (works in both modes - drawn on top)
    if (highlighted_)
    {
        g.setColour(theme.controlActive.withAlpha(0.8f));
        g.drawRect(bounds.toFloat(), 2.0f);
    }

    // Draw grid only in software mode (GPU mode renders grid via GridRenderer)
    if (gridRenderer_ && gridRenderer_->isGridVisible() && !gpuRenderingEnabled_)
    {
        ProcessingMode const mode = presenter_ ? presenter_->getProcessingMode() : ProcessingMode::FullStereo;
        gridRenderer_->render(g, bounds, mode);
    }

    // In GPU mode, waveform is rendered by OpenGL (WaveformGLRenderer::renderOpenGL)
    // In software mode, draw waveform here using JUCE Graphics
    if (!gpuRenderingEnabled_)
        drawWaveformWithShader(g, bounds);

    // Draw grid labels on top of everything (works in both GPU and software mode)
    // Labels are drawn using JUCE Graphics which renders on top of OpenGL content
    if (gridRenderer_ && gridRenderer_->isGridVisible() && bounds.getWidth() > 100 && bounds.getHeight() > 60)
    {
        ProcessingMode const mode = presenter_ ? presenter_->getProcessingMode() : ProcessingMode::FullStereo;
        gridRenderer_->renderLabels(g, bounds, mode, presenter_ ? presenter_->getSignalScale() : 1.0f);
    }

    // Correlation meter under the goniometer (both render modes; silent frames hide it)
    if (const auto correlation = getCorrelation(); correlation && bounds.getWidth() > 100 && bounds.getHeight() > 60)
        drawCorrelationMeter(g, bounds.toFloat(), *correlation, theme);

    // Trigger level and TRIG'D / AUTO over time-domain views (both render modes)
    if (drawsTriggerIndicator())
        drawTriggerIndicator(g, triggerIndicatorLayout(), isFrameTriggered(), theme);

    // If no waveform data, show "No Signal" text (only in software mode)
    if (!gpuRenderingEnabled_ && !hasWaveformData() && bounds.getWidth() > 50 && bounds.getHeight() > 30)
    {
        g.setColour(theme.textSecondary.withAlpha(0.5f));
        g.setFont(14.0f);
        g.drawText("No Signal", bounds, juce::Justification::centred);
    }
}

void WaveformComponent::resized()
{
    if (presenter_)
        presenter_->setDisplayWidth(getWidth());
    frameRequested_ = true;
}

void WaveformComponent::visibilityChanged() { frameRequested_ = true; }

namespace
{
/// Store value in field and report whether that changed it.
template <typename T>
bool assignChanged(T& field, const T& value)
{
    bool same = false;
    if constexpr (std::is_floating_point_v<T>)
        same = juce::exactlyEqual(field, value); // any change of a stored value counts
    else
        same = field == value;
    if (same)
        return false;
    field = value;
    return true;
}
} // namespace

// Setters request a frame only when they change something: some run on every refresh
// pass, and an unconditional request would redraw idle editors continuously.

void WaveformComponent::setCaptureBuffer(std::shared_ptr<IAudioBuffer> buffer)
{
    if (presenter_ && presenter_->getCaptureBuffer() != buffer)
    {
        presenter_->setCaptureBuffer(std::move(buffer));
        frameRequested_ = true;
    }
}

void WaveformComponent::setProcessingMode(ProcessingMode mode)
{
    if (presenter_ && presenter_->getProcessingMode() != mode)
    {
        presenter_->setProcessingMode(mode);
        frameRequested_ = true;
    }
}

void WaveformComponent::setColour(juce::Colour colour)
{
    if (assignChanged(colour_, colour))
        frameRequested_ = true;
}

void WaveformComponent::setOpacity(float opacity)
{
    if (assignChanged(opacity_, juce::jlimit(0.0f, 1.0f, opacity)))
        frameRequested_ = true;
}

void WaveformComponent::setLineWidth(float width)
{
    if (assignChanged(lineWidth_, juce::jlimit(Oscillator::MIN_LINE_WIDTH, Oscillator::MAX_LINE_WIDTH, width)))
        frameRequested_ = true;
}

void WaveformComponent::setDisplaySamples(int samples)
{
    if (presenter_ == nullptr)
        return;
    const int before = presenter_->getDisplaySamples();
    presenter_->setDisplaySamples(samples);
    if (presenter_->getDisplaySamples() != before)
        frameRequested_ = true;
}

void WaveformComponent::setTrigger(const DisplayTriggerSettings& settings)
{
    if (presenter_ && presenter_->getTrigger() != settings)
    {
        presenter_->setTrigger(settings);
        frameRequested_ = true;
    }
}

void WaveformComponent::setVisualPresetId(const juce::String& presetId)
{
    if (!assignChanged(visualPresetId_, presetId.isNotEmpty() ? presetId : juce::String("default")))
        return;
    shaderId_ = shaderTypeToId(VisualConfiguration::getPreset(visualPresetId_).shaderType);
    frameRequested_ = true;
}

void WaveformComponent::setGpuRenderingEnabled(bool enabled)
{
    if (assignChanged(gpuRenderingEnabled_, enabled))
    {
        frameRequested_ = true;
        updateOpaqueness();
        repaint();
    }
}

void WaveformComponent::setGridConfig(const GridConfiguration& config)
{
    if (gridRenderer_)
        gridRenderer_->setGridConfig(config);
    frameRequested_ = true;
    repaint();
}

void WaveformComponent::setShowGrid(bool show)
{
    if (gridRenderer_)
        gridRenderer_->setShowGrid(show);
    frameRequested_ = true;
    repaint();
}

void WaveformComponent::setAutoScale(bool enabled)
{
    if (presenter_ && presenter_->isAutoScaleEnabled() != enabled)
    {
        presenter_->setAutoScale(enabled);
        frameRequested_ = true;
    }
}

void WaveformComponent::setHoldDisplay(bool enabled) { holdDisplay_ = enabled; }

void WaveformComponent::setGainDb(float dB)
{
    if (presenter_ == nullptr)
        return;
    const float before = presenter_->getGainLinear();
    presenter_->setGainDb(dB);
    if (!juce::exactlyEqual(presenter_->getGainLinear(), before))
        frameRequested_ = true;
}

void WaveformComponent::requestRestartAtTimestamp(int64_t timelineSampleTimestamp)
{
    if (presenter_)
        presenter_->requestRestartAtTimestamp(timelineSampleTimestamp);
}

void WaveformComponent::setHighlighted(bool highlighted)
{
    if (assignChanged(highlighted_, highlighted))
    {
        frameRequested_ = true;
        repaint();
    }
}

void WaveformComponent::setFrozenHistory(std::shared_ptr<FrozenCaptureBuffer> history)
{
    frozenHistory_ = std::move(history);
    if (presenter_)
        presenter_->setFrozenSource(frozenHistory_);
    frameRequested_ = true; // show the frozen moment (or live audio again) on the next tick
}

std::optional<WaveformComponent::HistoryView> WaveformComponent::getHistoryView() const
{
    if (frozenHistory_ == nullptr || frozenHistory_->getSampleRate() <= 0.0)
        return std::nullopt;
    double const rate = frozenHistory_->getSampleRate();
    return HistoryView{.offsetSeconds = frozenHistory_->getViewOffset() / rate,
                       .lengthSeconds = frozenHistory_->getFrozenSamples() / rate};
}

void WaveformComponent::forceUpdateWaveformData()
{
    // Leaves the presented revision alone, so the next advanceFrame() still shows this frame.
    if (!holdDisplay_ && presenter_)
        presenter_->process();
}

// advanceFrame, drawWaveformWithShader and the overlay state are in WaveformComponentRendering.cpp

void WaveformComponent::setWaveformId(int id) { waveformId_ = id; }

juce::Component* WaveformComponent::findEditorAncestor() const
{
    for (auto* p = getParentComponent(); p != nullptr; p = p->getParentComponent())
    {
        if (dynamic_cast<juce::AudioProcessorEditor*>(p) != nullptr)
            return p;
    }
    return nullptr;
}

void WaveformComponent::populateGLRenderData(WaveformRenderData& data) const
{
#if MULTISCOPER_ENABLE_OPENGL
    data.id = waveformId_;

    auto const* editorComponent = findEditorAncestor();
    data.bounds =
        (editorComponent != nullptr ? editorComponent->getLocalArea(this, getLocalBounds()) : getLocalBounds())
            .toFloat();

    if (presenter_)
    {
        data.channel1 = presenter_->getDisplayBuffer1();
        data.channel2 = presenter_->getDisplayBuffer2();
        data.isStereo = presenter_->isStereo();
        data.verticalScale = presenter_->getEffectiveScale();
        data.processingMode = presenter_->getProcessingMode();
    }

    data.colour = colour_;
    data.opacity = opacity_;
    data.lineWidth = lineWidth_;
    data.visible = isVisible();
    data.gridConfig = gridRenderer_ ? gridRenderer_->getGridConfig() : GridConfiguration{};

    const auto& theme = themeService_.getCurrentTheme();
    data.gridColors.gridMinor = theme.gridMinor;
    data.gridColors.gridMajor = theme.gridMajor;
    data.gridColors.gridZeroLine = theme.gridZeroLine;

    data.visualConfig = VisualConfiguration::getPreset(visualPresetId_);
#else
    juce::ignoreUnused(data);
#endif
}

// Getters
float WaveformComponent::getPeakLevel() const { return presenter_ ? presenter_->getPeakLevel() : 0.0f; }
float WaveformComponent::getRMSLevel() const { return presenter_ ? presenter_->getRMSLevel() : 0.0f; }
std::optional<float> WaveformComponent::getCorrelation() const
{
    return presenter_ ? presenter_->getCorrelation() : std::nullopt;
}

ProcessingMode WaveformComponent::getProcessingMode() const
{
    return presenter_ ? presenter_->getProcessingMode() : ProcessingMode::FullStereo;
}

bool WaveformComponent::isGridVisible() const { return gridRenderer_ ? gridRenderer_->isGridVisible() : true; }
bool WaveformComponent::isAutoScaleEnabled() const { return presenter_ ? presenter_->isAutoScaleEnabled() : true; }
float WaveformComponent::getGainLinear() const { return presenter_ ? presenter_->getGainLinear() : 1.0f; }
int WaveformComponent::getDisplaySamples() const { return presenter_ ? presenter_->getDisplaySamples() : 2048; }
std::shared_ptr<IAudioBuffer> WaveformComponent::getCaptureBuffer() const
{
    return presenter_ ? presenter_->getCaptureBuffer() : nullptr;
}

} // namespace multiscoper
