/*
    MultiScoper - Pane Body Implementation
*/

#include "ui/layout/pane/PaneBody.h"

#include "core/MultiScoperState.h"
#include "core/analysis/AnalysisEngine.h"
#include "core/interfaces/IAudioDataProvider.h"
#include "core/interfaces/IInstanceRegistry.h"

#include "rendering/ShaderRegistry.h"

namespace multiscoper
{

PaneBody::PaneBody(IAudioDataProvider& dataProvider, IInstanceRegistry& instanceRegistry, IThemeService& themeService,
                   ShaderRegistry& shaderRegistry, FramePacer& framePacer)
    : dataProvider_(dataProvider)
    , instanceRegistry_(instanceRegistry)
    , themeService_(themeService)
{
    setTestId("pane_body");

    // Create waveform stack
    waveformStack_ = std::make_unique<WaveformStack>(dataProvider, themeService, shaderRegistry, framePacer);
    addAndMakeVisible(*waveformStack_);

    // Create crosshair overlay (always visible, follows mouse)
    // Pass a testId so the harness can observe crosshair presence and
    // visibility state — previously the overlay was invisible to e2e
    // assertions, so hover-driven crosshair logic had no coverage.
    crosshairOverlay_ = std::make_unique<CrosshairOverlay>(themeService, "crosshairOverlay");
    addChildComponent(*crosshairOverlay_);
    crosshairOverlay_->setVisible(false); // Hidden until mouse enters

    // Create stats overlay
    statsOverlay_ = std::make_unique<StatsOverlay>(themeService);
    statsOverlay_->setPosition(PaneOverlay::Position::TopRight);
    statsOverlay_->onResetStats = [this] { resetStats(); };
    addChildComponent(*statsOverlay_);
    // Overlay starts invisible - use setVisibleAnimated(true) via setStatsVisible to show

    historyTimeline_ = std::make_unique<HistoryTimeline>(themeService);
    historyTimeline_->onScrub = [this](double offsetSeconds) { setHistoryOffsetSeconds(offsetSeconds); };
    historyTimeline_->onLive = [this] {
        if (onHoldChangeRequested)
            onHoldChangeRequested(false);
    };
    addChildComponent(*historyTimeline_);
}

PaneBody::~PaneBody() { stopTimer(); }

void PaneBody::registerTestId() { MULTISCOPER_REGISTER_TEST_ID(testId_); }

void PaneBody::paint(juce::Graphics& g)
{
#if MULTISCOPER_ENABLE_OPENGL
    // In GPU mode, the OpenGL renderer handles the background.
    // Only fill if GPU rendering is disabled to avoid occluding the GL content.
    if (dataProvider_.getState().isGpuRenderingEnabled())
        return;
#endif

    const auto& theme = themeService_.getCurrentTheme();
    g.fillAll(theme.backgroundPrimary);
}

void PaneBody::resized()
{
    auto bounds = getLocalBounds().reduced(PADDING);

    // The scrubber sits under the traces while held, so it never covers audio
    if (historyTimeline_ && historyTimeline_->isVisible())
        historyTimeline_->setBounds(bounds.removeFromBottom(HistoryTimeline::HEIGHT));

    // Waveform stack takes the full area (minus padding)
    if (waveformStack_)
        waveformStack_->setBounds(bounds);

    // Crosshair overlay should match the waveform area exactly
    if (crosshairOverlay_)
        crosshairOverlay_->setBounds(bounds);

    // Stats overlay positions itself within the waveform area
    if (statsOverlay_)
        statsOverlay_->updatePositionInParent(bounds);
}

void PaneBody::mouseMove(const juce::MouseEvent& event)
{
    updateCrosshairPosition(event.getPosition());
    // Over a trigger level line the pointer says the line can be dragged up and down
    setMouseCursor(triggerLineAt(event.getPosition()) ? juce::MouseCursor::UpDownResizeCursor
                                                      : juce::MouseCursor::NormalCursor);
}

void PaneBody::mouseDown(const juce::MouseEvent& event)
{
    triggerDrag_ = event.mods.isPopupMenu() ? std::nullopt : triggerLineAt(event.getPosition());
}

void PaneBody::mouseDrag(const juce::MouseEvent& event)
{
    updateCrosshairPosition(event.getPosition());
    if (!triggerDrag_ || triggerDrag_->waveform == nullptr || !onTriggerLevelDragged)
        return;
    const auto& waveform = *triggerDrag_->waveform;
    onTriggerLevelDragged(
        waveform.triggerLevelAt(triggerDrag_->lane, waveform.getLocalPoint(this, event.getPosition()).toFloat().y));
}

void PaneBody::mouseUp(const juce::MouseEvent& /*event*/) { triggerDrag_.reset(); }

std::optional<PaneBody::TriggerLineGrab> PaneBody::triggerLineAt(juce::Point<int> pos) const
{
    if (!waveformStack_)
        return std::nullopt;
    auto const hit = waveformStack_->visibleTraceAt(waveformStack_->getLocalPoint(this, pos));
    if (!hit)
        return std::nullopt;
    auto* waveform = hit->waveform;
    auto const lane =
        waveform->triggerLineLaneAt(waveform->getLocalPoint(this, pos).toFloat().y, TRIGGER_GRAB_TOLERANCE);
    if (!lane)
        return std::nullopt;
    return TriggerLineGrab{.waveform = waveform, .lane = *lane};
}

void PaneBody::mouseEnter(const juce::MouseEvent& event)
{
    if (crosshairOverlay_)
    {
        crosshairOverlay_->setVisible(true);
        crosshairOverlay_->setCrosshairVisible(true);
    }
    updateCrosshairPosition(event.getPosition());
}

void PaneBody::mouseExit(const juce::MouseEvent& /*event*/)
{
    if (crosshairOverlay_)
    {
        crosshairOverlay_->setCrosshairVisible(false);
        crosshairOverlay_->setVisible(false);
    }
}

void PaneBody::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
    // Sideways scrolling moves through time; plain vertical scrolling still reaches the
    // editor's viewport. Positive deltas move the view left, into the past, as a
    // juce::Viewport scrolls its content.
    float const sideways =
        !juce::exactlyEqual(wheel.deltaX, 0.0f) ? wheel.deltaX : (event.mods.isShiftDown() ? wheel.deltaY : 0.0f);
    if (juce::exactlyEqual(sideways, 0.0f) || !waveformStack_ || waveformStack_->getOscillatorCount() == 0)
    {
        juce::Component::mouseWheelMove(event, wheel);
        return;
    }

    if (!waveformStack_->isHeld())
    {
        if (sideways < 0.0f || !onHoldChangeRequested)
            return;                  // live audio has no future to scroll into
        onHoldChangeRequested(true); // scrolling back freezes the display (PRD 003)
        if (!waveformStack_->isHeld())
            return;
    }

    double const step = static_cast<double>(sideways) * waveformStack_->getWindowSeconds() * WHEEL_WINDOWS_PER_UNIT;
    setHistoryOffsetSeconds(waveformStack_->getHistoryOffsetSeconds() + step);
}

void PaneBody::setHistoryOffsetSeconds(double secondsBack)
{
    if (!waveformStack_)
        return;
    waveformStack_->setHistoryOffsetSeconds(secondsBack);
    updateHistoryTimeline();
}

void PaneBody::updateHistoryTimeline()
{
    if (!historyTimeline_ || !waveformStack_)
        return;
    double const length = waveformStack_->getFrozenHistorySeconds();
    bool const show = waveformStack_->isHeld() && length > 0.0;
    historyTimeline_->setState({.lengthSeconds = length,
                                .windowSeconds = waveformStack_->getWindowSeconds(),
                                .offsetSeconds = waveformStack_->getHistoryOffsetSeconds()});
    if (historyTimeline_->isVisible() != show)
    {
        historyTimeline_->setVisible(show);
        resized();
    }
}

void PaneBody::updateCrosshairPosition(juce::Point<int> pos)
{
    if (!crosshairOverlay_)
        return;

    // Crosshair expects position relative to itself.
    crosshairOverlay_->setMousePosition(pos - crosshairOverlay_->getPosition());
    crosshairOverlay_->setReadout(readoutAt(pos));
}

std::optional<CrosshairReadout> PaneBody::readoutAt(juce::Point<int> pos) const
{
    if (!waveformStack_ || sampleRate_ <= 0 || displaySamples_ <= 0)
        return std::nullopt;

    auto const hit = waveformStack_->visibleTraceAt(waveformStack_->getLocalPoint(this, pos));
    if (!hit || hit->waveform->getWidth() <= 0)
        return std::nullopt;

    const auto& waveform = *hit->waveform;
    auto const local = waveform.getLocalPoint(this, pos).toFloat();
    float const across = juce::jlimit(0.0f, 1.0f, local.x / static_cast<float>(waveform.getWidth()));
    auto const level = waveform.traceLevelAt(local.y);
    auto const samples = waveform.traceSamplesAt(across);
    if (!level || !samples)
        return std::nullopt; // a goniometer has no time or level axis

    double const windowSeconds = static_cast<double>(displaySamples_) / static_cast<double>(sampleRate_);
    CrosshairReadout readout;
    readout.timeMs = across * static_cast<float>(windowSeconds * 1000.0);
    if (gridConfig_.timingMode == TimingMode::MELODIC && gridConfig_.bpm > 0.0f && gridConfig_.timeSigDenominator > 0)
    {
        // Counted from the window start, like the grid's beat labels. Tempo counts
        // quarter notes; the meter's beat is 1/denominator of a whole note.
        double const quarters = across * windowSeconds * static_cast<double>(gridConfig_.bpm) / 60.0;
        readout.position =
            musicalPositionText(quarters * gridConfig_.timeSigDenominator / 4.0, gridConfig_.timeSigNumerator);
    }
    readout.cursorLane = level->lane;
    readout.cursorValue = level->value;
    readout.source = hit->oscillator->getName();
    readout.mode = processingModeLabel(waveform.getProcessingMode());
    readout.colour = waveform.getColour();
    for (const auto& sample : *samples)
        readout.channels.push_back({.name = sample.channel, .value = sample.value});
    return readout;
}

// Oscillator management (delegates to WaveformStack)

void PaneBody::addOscillator(const Oscillator& oscillator)
{
    if (waveformStack_)
        waveformStack_->addOscillator(oscillator);
    updateHistoryTimeline(); // held: the traces' copies may have changed
}

void PaneBody::removeOscillator(const OscillatorId& oscillatorId)
{
    if (waveformStack_)
        waveformStack_->removeOscillator(oscillatorId);
    updateHistoryTimeline(); // held: the traces' copies may have changed
}

void PaneBody::clearOscillators()
{
    if (waveformStack_)
        waveformStack_->clearOscillators();
    updateHistoryTimeline(); // held: the traces' copies may have changed
}

void PaneBody::updateOscillatorSource(const OscillatorId& oscillatorId, const SourceId& newSourceId)
{
    if (waveformStack_)
        waveformStack_->updateOscillatorSource(oscillatorId, newSourceId);
    updateHistoryTimeline(); // held: the traces' copies may have changed
}

void PaneBody::updateOscillator(const OscillatorId& oscillatorId, ProcessingMode mode, bool visible)
{
    if (waveformStack_)
        waveformStack_->updateOscillator(oscillatorId, mode, visible);
}

void PaneBody::updateOscillatorName(const OscillatorId& oscillatorId, const juce::String& name)
{
    if (waveformStack_)
        waveformStack_->updateOscillatorName(oscillatorId, name);
}

void PaneBody::updateOscillatorColor(const OscillatorId& oscillatorId, juce::Colour color)
{
    if (waveformStack_)
        waveformStack_->updateOscillatorColor(oscillatorId, color);
}

void PaneBody::updateOscillatorFull(const Oscillator& oscillator)
{
    if (waveformStack_)
        waveformStack_->updateOscillatorFull(oscillator);
    updateHistoryTimeline(); // held: the traces' copies may have changed
}

size_t PaneBody::getOscillatorCount() const { return waveformStack_ ? waveformStack_->getOscillatorCount() : 0; }

// Display settings (delegates to WaveformStack)

void PaneBody::setShowGrid(bool enabled)
{
    if (waveformStack_)
        waveformStack_->setShowGrid(enabled);
}

void PaneBody::setGridConfig(const GridConfiguration& config)
{
    gridConfig_ = config;
    if (waveformStack_)
        waveformStack_->setGridConfig(config);
}

void PaneBody::setAutoScale(bool enabled)
{
    if (waveformStack_)
        waveformStack_->setAutoScale(enabled);
}

void PaneBody::setHoldDisplay(bool enabled)
{
    if (waveformStack_)
        waveformStack_->setHoldDisplay(enabled);
    updateHistoryTimeline();
}

std::optional<WaveformStack::HeldHistory> PaneBody::getHeldHistory() const
{
    return waveformStack_ ? waveformStack_->getHeldHistory() : std::nullopt;
}

void PaneBody::holdWith(WaveformStack::HeldHistory history)
{
    if (waveformStack_)
        waveformStack_->holdWith(std::move(history));
    updateHistoryTimeline();
}

void PaneBody::setGainDb(float dB)
{
    if (waveformStack_)
        waveformStack_->setGainDb(dB);
}

void PaneBody::setDisplaySamples(int samples)
{
    displaySamples_ = samples;
    if (waveformStack_)
        waveformStack_->setDisplaySamples(samples);
    updateHistoryTimeline(); // a longer window narrows how far back a held view can go
}

void PaneBody::setTrigger(const DisplayTriggerSettings& settings)
{
    if (waveformStack_)
        waveformStack_->setTrigger(settings);
}

void PaneBody::setSampleRate(int sampleRate)
{
    if (sampleRate > 0)
        sampleRate_ = sampleRate;
}

void PaneBody::requestWaveformRestartAtTimestamp(int64_t timelineSampleTimestamp)
{
    if (waveformStack_)
        waveformStack_->requestRestartAtTimestamp(timelineSampleTimestamp);
}

// Highlight oscillator

void PaneBody::highlightOscillator(const OscillatorId& oscillatorId)
{
    if (waveformStack_)
        waveformStack_->highlightOscillator(oscillatorId);
}

// Overlay control

void PaneBody::setStatsVisible(bool visible)
{
    if (statsOverlay_)
    {
        statsOverlay_->setVisibleAnimated(visible);
        if (visible)
            startTimerHz(STATS_UPDATE_HZ);
        else
            stopTimer();
    }
}

bool PaneBody::isStatsVisible() const { return statsOverlay_ && statsOverlay_->isVisible(); }

void PaneBody::timerCallback()
{
    if (isStatsVisible() && isShowing())
    {
        updateStats();
    }
    else
    {
        // Stop when stats are hidden OR when the component is not showing.
        // visibilityChanged() restarts the timer when we become visible again.
        stopTimer();
    }
}

void PaneBody::visibilityChanged()
{
    if (isShowing() && isStatsVisible())
        startTimerHz(STATS_UPDATE_HZ);
}

void PaneBody::updateStats()
{
    if (!waveformStack_ || !statsOverlay_)
        return;

    std::vector<OscillatorStats> stats;
    size_t const count = waveformStack_->getOscillatorCount();

    for (size_t i = 0; i < count; ++i)
    {
        const auto* osc = waveformStack_->getOscillatorAt(i);
        if (!osc)
            continue;

        auto const sourceId = osc->getSourceId();
        if (!sourceId.isValid())
            continue;

        auto sourceInfo = instanceRegistry_.getSource(sourceId);
        if (!sourceInfo.has_value() || !sourceInfo->analysisEngine)
            continue;

        OscillatorStats os;
        os.name = osc->getName();

        // Copy metrics manually from atomics to snapshot
        auto const copyMetrics = [](const ChannelMetrics& src, MetricSnapshot& dest) {
            dest.rmsDb = src.rmsDb.load(std::memory_order_relaxed);
            dest.peakDb = src.peakDb.load(std::memory_order_relaxed);
            dest.crestFactorDb = src.crestFactorDb.load(std::memory_order_relaxed);
            dest.dcOffset = src.dcOffset.load(std::memory_order_relaxed);
            dest.attackTimeMs = src.attackTimeMs.load(std::memory_order_relaxed);
            dest.decayTimeMs = src.decayTimeMs.load(std::memory_order_relaxed);
            dest.maxPeakDb = src.maxPeakDb.load(std::memory_order_relaxed);
        };

        const auto& srcMetrics = sourceInfo->analysisEngine->getMetrics();
        copyMetrics(srcMetrics.left, os.left);
        copyMetrics(srcMetrics.right, os.right);

        os.hasSignal = (os.left.rmsDb > -90.0f || os.right.rmsDb > -90.0f);

        stats.push_back(std::move(os));
    }

    statsOverlay_->updateStats(stats);
}

void PaneBody::resetStats()
{
    if (!waveformStack_)
        return;
    size_t const count = waveformStack_->getOscillatorCount();

    for (size_t i = 0; i < count; ++i)
    {
        const auto* osc = waveformStack_->getOscillatorAt(i);
        if (!osc)
            continue;

        auto const sourceId = osc->getSourceId();
        if (!sourceId.isValid())
            continue;

        auto sourceInfo = instanceRegistry_.getSource(sourceId);
        if (sourceInfo.has_value() && sourceInfo->analysisEngine)
        {
            sourceInfo->analysisEngine->resetAccumulated();
        }
    }
}

} // namespace multiscoper
