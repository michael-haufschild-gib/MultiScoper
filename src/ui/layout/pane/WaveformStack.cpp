/*
    MultiScoper - Waveform Stack Implementation
*/

#include "ui/layout/pane/WaveformStack.h"

#include "core/interfaces/IAudioBuffer.h"
#include "core/interfaces/IAudioDataProvider.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace multiscoper
{

namespace
{
std::shared_ptr<IAudioBuffer> resolveCaptureBufferForSource(IAudioDataProvider& provider, const SourceId& sourceId)
{
    if (sourceId.isNoSource())
    {
        // Explicitly disconnected from any source.
        return nullptr;
    }

    if (sourceId.isValid())
    {
        // Cross-instance binding: only use the selected source buffer.
        return provider.getBuffer(sourceId);
    }

    // Legacy/uninitialized source fallback during startup: use local processor source.
    return provider.getBuffer(provider.getSourceId());
}
} // namespace

void WaveformStack::configureWaveformFromOscillator(WaveformComponent& waveform, const Oscillator& oscillator)
{
    waveform.setProcessingMode(oscillator.getProcessingMode());
    waveform.setColour(oscillator.getColour());
    waveform.setOpacity(oscillator.getOpacity());
    waveform.setLineWidth(oscillator.getLineWidth());
    waveform.setVisualPresetId(oscillator.getVisualPresetId());
}

WaveformStack::WaveformStack(IAudioDataProvider& dataProvider, IThemeService& themeService,
                             ShaderRegistry& shaderRegistry, FramePacer& framePacer)
    : dataProvider_(dataProvider)
    , themeService_(themeService)
    , shaderRegistry_(shaderRegistry)
    , framePacer_(framePacer)
{
    setOpaque(false);
    // Allow mouse events to pass through to parent (for crosshair updates in PaneBody).
    setInterceptsMouseClicks(false, false);
}

void WaveformStack::resized() { updateLayout(); }

void WaveformStack::addOscillator(const Oscillator& oscillator)
{
    OscillatorEntry entry;
    entry.oscillator = oscillator;
    entry.waveform = std::make_unique<WaveformComponent>(themeService_, shaderRegistry_, framePacer_);

    configureWaveformFromOscillator(*entry.waveform, oscillator);
    entry.waveform->setTrigger(trigger_);

    auto const buffer = resolveCaptureBufferForSource(dataProvider_, oscillator.getSourceId());
    entry.waveform->setCaptureBuffer(buffer);

    // Add component first, then set visibility (JUCE requires this order)
    addChildComponent(*entry.waveform);
    entry.waveform->setVisible(oscillator.isVisible());
    entries_.push_back(std::move(entry));

    updateLayout();
    freezeTraces(); // a trace added to a held pane is held too
}

void WaveformStack::removeOscillator(const OscillatorId& oscillatorId)
{
    auto const it = std::ranges::find_if(
        entries_, [&oscillatorId](const OscillatorEntry& entry) { return entry.oscillator.getId() == oscillatorId; });

    if (it != entries_.end())
    {
        // Remove component from parent before destroying entry
        if (it->waveform)
            removeChildComponent(it->waveform.get());

        entries_.erase(it);
    }

    updateLayout();
    freezeTraces(); // drops the copy of a source no trace shows any more
}

void WaveformStack::clearOscillators()
{
    // Remove all child components before clearing
    for (auto const& entry : entries_)
    {
        if (entry.waveform)
            removeChildComponent(entry.waveform.get());
    }
    entries_.clear();
    frozenCopies_.clear();
    repaint();
}

void WaveformStack::updateOscillatorSource(const OscillatorId& oscillatorId, const SourceId& newSourceId)
{
    for (auto& entry : entries_)
    {
        if (entry.oscillator.getId() == oscillatorId)
        {
            entry.oscillator.setSourceId(newSourceId);

            auto const newBuffer = resolveCaptureBufferForSource(dataProvider_, newSourceId);
            entry.waveform->setCaptureBuffer(newBuffer);
            freezeTraces(); // a held trace switched to another source shows that source, held

            break;
        }
    }
}

void WaveformStack::updateOscillator(const OscillatorId& oscillatorId, ProcessingMode mode, bool visible)
{
    for (auto& entry : entries_)
    {
        if (entry.oscillator.getId() == oscillatorId)
        {
            entry.oscillator.setProcessingMode(mode);
            entry.oscillator.setVisible(visible);
            entry.waveform->setProcessingMode(mode);
            entry.waveform->setVisible(visible);
            break;
        }
    }
}

void WaveformStack::updateOscillatorName(const OscillatorId& oscillatorId, const juce::String& name)
{
    for (auto& entry : entries_)
    {
        if (entry.oscillator.getId() == oscillatorId)
        {
            entry.oscillator.setName(name);
            break;
        }
    }
}

void WaveformStack::updateOscillatorColor(const OscillatorId& oscillatorId, juce::Colour color)
{
    for (auto& entry : entries_)
    {
        if (entry.oscillator.getId() == oscillatorId)
        {
            entry.oscillator.setColour(color);
            entry.waveform->setColour(color);
            break;
        }
    }
}

void WaveformStack::updateOscillatorFull(const Oscillator& oscillator)
{
    for (auto& entry : entries_)
    {
        if (entry.oscillator.getId() == oscillator.getId())
        {
            // Sync capture buffer if the source binding changed
            bool const sourceChanged = entry.oscillator.getSourceId() != oscillator.getSourceId();
            if (sourceChanged)
                entry.waveform->setCaptureBuffer(
                    resolveCaptureBufferForSource(dataProvider_, oscillator.getSourceId()));

            entry.oscillator = oscillator;
            configureWaveformFromOscillator(*entry.waveform, oscillator);
            entry.waveform->setVisible(oscillator.isVisible());
            if (sourceChanged)
                freezeTraces();
            break;
        }
    }
}

void WaveformStack::setShowGrid(bool enabled)
{
    for (auto& entry : entries_)
    {
        if (entry.waveform)
            entry.waveform->setShowGrid(enabled);
    }
}

void WaveformStack::setGridConfig(const GridConfiguration& config)
{
    for (auto& entry : entries_)
    {
        if (entry.waveform)
            entry.waveform->setGridConfig(config);
    }
}

void WaveformStack::setAutoScale(bool enabled)
{
    for (auto& entry : entries_)
    {
        if (entry.waveform)
            entry.waveform->setAutoScale(enabled);
    }
}

void WaveformStack::setHoldDisplay(bool enabled)
{
    if (enabled == held_)
        return; // holding again keeps the moment already frozen
    if (enabled)
    {
        holdWith({});
        return;
    }
    held_ = false;
    historyOffsetSeconds_ = 0.0;
    frozenCopies_.clear();
    for (auto& entry : entries_)
    {
        if (!entry.waveform)
            continue;
        entry.waveform->setFrozenHistory(nullptr);
        entry.waveform->setHoldDisplay(false);
    }
}

std::optional<WaveformStack::HeldHistory> WaveformStack::getHeldHistory() const
{
    if (!held_)
        return std::nullopt;
    return HeldHistory{.copies = frozenCopies_, .offsetSeconds = historyOffsetSeconds_};
}

void WaveformStack::holdWith(HeldHistory history)
{
    held_ = true;
    frozenCopies_ = std::move(history.copies);
    historyOffsetSeconds_ = history.offsetSeconds;
    freezeTraces();
}

void WaveformStack::freezeTraces()
{
    if (!held_)
        return;
    HeldHistory::Copies shown;
    for (auto& entry : entries_)
    {
        if (!entry.waveform)
            continue;
        std::shared_ptr<FrozenCaptureBuffer> history;
        if (auto const live = entry.waveform->getCaptureBuffer(); live != nullptr)
        {
            auto& copy = shown[live];
            if (copy == nullptr)
            {
                auto const kept = frozenCopies_.find(live);
                copy = kept != frozenCopies_.end() ? kept->second : std::make_shared<FrozenCaptureBuffer>(*live);
            }
            history = copy;
        }
        entry.waveform->setFrozenHistory(std::move(history));
        entry.waveform->setHoldDisplay(true);
    }
    frozenCopies_ = std::move(shown);
    setHistoryOffsetSeconds(historyOffsetSeconds_); // new copies start at the shared offset
}

void WaveformStack::setHistoryOffsetSeconds(double secondsBack)
{
    if (!held_)
        return;
    historyOffsetSeconds_ = std::clamp(secondsBack, 0.0, getMaxHistoryOffsetSeconds());
    for (auto const& [source, copy] : frozenCopies_)
        copy->setViewOffset(static_cast<int>(std::lround(historyOffsetSeconds_ * copy->getSampleRate())));
    for (auto& entry : entries_)
    {
        if (entry.waveform)
            entry.waveform->requestFrame();
    }
}

double WaveformStack::getFrozenHistorySeconds() const
{
    std::optional<double> shortest;
    for (auto const& [source, copy] : frozenCopies_)
    {
        if (copy->getSampleRate() > 0.0)
        {
            double const seconds = copy->getFrozenSamples() / copy->getSampleRate();
            shortest = std::min(shortest.value_or(seconds), seconds);
        }
    }
    return shortest.value_or(0.0);
}

double WaveformStack::getWindowSeconds() const
{
    for (auto const& [source, copy] : frozenCopies_)
    {
        if (copy->getSampleRate() > 0.0)
            return displaySamples_ / copy->getSampleRate();
    }
    return 0.0;
}

double WaveformStack::getMaxHistoryOffsetSeconds() const
{
    return std::max(0.0, getFrozenHistorySeconds() - getWindowSeconds());
}

void WaveformStack::setGainDb(float dB)
{
    for (auto& entry : entries_)
    {
        if (entry.waveform)
            entry.waveform->setGainDb(dB);
    }
}

void WaveformStack::setDisplaySamples(int samples)
{
    displaySamples_ = samples;
    for (auto& entry : entries_)
    {
        if (entry.waveform)
            entry.waveform->setDisplaySamples(samples);
    }
    setHistoryOffsetSeconds(historyOffsetSeconds_); // a longer window narrows how far back a held view can go
}

void WaveformStack::setTrigger(const DisplayTriggerSettings& settings)
{
    trigger_ = settings;
    for (auto& entry : entries_)
    {
        if (entry.waveform)
            entry.waveform->setTrigger(settings);
    }
}

void WaveformStack::requestRestartAtTimestamp(int64_t timelineSampleTimestamp)
{
    for (auto& entry : entries_)
    {
        if (entry.waveform)
            entry.waveform->requestRestartAtTimestamp(timelineSampleTimestamp);
    }
}

void WaveformStack::highlightOscillator(const OscillatorId& oscillatorId)
{
    for (auto& entry : entries_)
    {
        if (entry.waveform)
        {
            bool const shouldHighlight = entry.oscillator.getId() == oscillatorId;
            entry.waveform->setHighlighted(shouldHighlight);
        }
    }
}

std::optional<WaveformStack::VisibleTrace> WaveformStack::visibleTraceAt(juce::Point<int> point) const
{
    for (const auto& entry : entries_)
    {
        auto* waveform = entry.waveform.get();
        if (waveform != nullptr && waveform->isVisible() && waveform->getBounds().contains(point))
            return VisibleTrace{.waveform = waveform, .oscillator = &entry.oscillator};
    }
    return std::nullopt;
}

void WaveformStack::updateLayout()
{
    if (entries_.empty())
        return;

    // Each oscillator gets an equal strip, with its own grid; the last takes the rounding remainder
    auto bounds = getLocalBounds();
    int const waveformHeight = bounds.getHeight() / static_cast<int>(entries_.size());
    for (size_t i = 0; i < entries_.size(); ++i)
    {
        int const height = (i == entries_.size() - 1) ? bounds.getHeight() : waveformHeight;
        entries_[i].waveform->setBounds(bounds.removeFromTop(height));
    }
}

} // namespace multiscoper
