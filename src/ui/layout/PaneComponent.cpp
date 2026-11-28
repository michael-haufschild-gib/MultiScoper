/*
    MultiScoper - Pane Component Implementation
*/

#include "ui/layout/PaneComponent.h"

#include "core/MultiScoperState.h"
#include "core/interfaces/IAudioDataProvider.h"
#include "ui/components/SurfacePainter.h"
#include "ui/components/SurfaceStyle.h"
#include "ui/theme/ThemeManager.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace multiscoper
{

namespace
{
// Shared between PaneComponent::paint and PaneHeader::paint. Square corners
// per design — keep both files in lockstep if the radius ever changes.
constexpr float PANE_CORNER_RADIUS = 0.0f;
} // namespace

PaneComponent::PaneComponent(IAudioDataProvider& dataProvider, ServiceContext& context, PaneId paneId)
    : dataProvider_(dataProvider)
    , themeService_(context.themeService)
    , shaderRegistry_(context.shaderRegistry)
    , paneId_(std::move(paneId))
    , paneName_("Pane")
{
    setOpaque(true);

    // Create header
    header_ = std::make_unique<PaneHeader>(themeService_);
    header_->setPaneName(paneName_);
    header_->onNameChanged = [this](const juce::String& newName) {
        paneName_ = newName;
        if (paneNameChangedCallback_)
            paneNameChangedCallback_(paneId_, newName);
    };
    header_->onCloseRequested = [this] {
        if (paneCloseCallback_)
            paneCloseCallback_(paneId_);
    };
    header_->onActionTriggered = [this](PaneAction action, bool state) { handleHeaderAction(action, state); };
    header_->onDragStarted = [this](const juce::MouseEvent& event) { handleDragStarted(event); };
    addAndMakeVisible(*header_);

    // Create body
    body_ = std::make_unique<PaneBody>(dataProvider_, context.instanceRegistry, themeService_, shaderRegistry_,
                                       context.framePacer);
    body_->onHoldChangeRequested = [this](bool held) { setHoldDisplay(held); };
    body_->onTriggerLevelDragged = [this](float level) {
        if (triggerLevelDraggedCallback_)
            triggerLevelDraggedCallback_(level);
    };
    addAndMakeVisible(*body_);
}

void PaneComponent::setPaneIndex(int index)
{
    paneIndex_ = index;

#if defined(TEST_HARNESS) || defined(MULTISCOPER_ENABLE_TEST_IDS)
    // Register pane with index-based testId
    auto const testId = juce::String("pane_") + juce::String(index);
    MULTISCOPER_REGISTER_TEST_ID(testId.toRawUTF8());
#endif
}

void PaneComponent::paint(juce::Graphics& g)
{
    auto const boundsF = getLocalBounds().toFloat();
    const auto& theme = themeService_.getCurrentTheme();
    const auto surface = SurfaceStyle::fromTheme(theme);

    // Tile treatment: rounded corners + subtle hairline border. Matches the
    // flat surface system used elsewhere and lets tiles breathe on dark bgs.
    constexpr float kPaneCornerRadius = PANE_CORNER_RADIUS;

    // Background fill is skipped in GPU mode — the GL renderer owns that pass.
#if MULTISCOPER_ENABLE_OPENGL
    bool const gpuEnabled = dataProvider_.getState().isGpuRenderingEnabled();
#else
    constexpr bool gpuEnabled = false;
#endif

    if (!gpuEnabled)
    {
        g.setColour(theme.backgroundPane);
        g.fillRoundedRectangle(boundsF, kPaneCornerRadius);
    }

    // Hairline border. Drag-over uses a slightly thicker accent ring so it
    // reads clearly over busy waveforms, but still 1.5px — not the old 3px
    // solid block.
    float const borderWidth = isDragOver_ ? 1.5f : 1.0f;
    auto const strokeBounds = boundsF.reduced(borderWidth * 0.5f);
    auto const strokeRadius = std::max(kPaneCornerRadius - (borderWidth * 0.5f), 0.0f);
    g.setColour(isDragOver_ ? theme.controlActive : surface.borderSubtle);
    g.drawRoundedRectangle(strokeBounds, strokeRadius, borderWidth);
}

void PaneComponent::resized()
{
    auto bounds = getLocalBounds();

    // Header at top
    if (header_)
        header_->setBounds(bounds.removeFromTop(PaneHeader::HEIGHT));

    // Body fills the rest
    if (body_)
        body_->setBounds(bounds);
}

void PaneComponent::handleHeaderAction(PaneAction action, bool state)
{
    switch (action)
    {
        case PaneAction::ToggleStats:
            if (body_)
                body_->setStatsVisible(state);
            break;

        case PaneAction::ToggleHold:
            setHoldDisplay(state);
            break;

        case PaneAction::Screenshot:
        case PaneAction::ReorderWaveforms:
            break;
    }
}

void PaneComponent::handleDragStarted(const juce::MouseEvent& event)
{
    // Find DragAndDropContainer
    if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor(this))
    {
        // Create drag description with pane ID
        juce::var dragDescription;
        dragDescription = juce::var(paneId_.id);

        // Create a snapshot image for dragging
        auto const snapshot = createComponentSnapshot(getLocalBounds(), true, 1.0f);

        // Make semi-transparent
        juce::Image const dragImage(juce::Image::ARGB, snapshot.getWidth(), snapshot.getHeight(), true);
        juce::Graphics dragG(dragImage);
        dragG.setOpacity(0.7f);
        dragG.drawImageAt(snapshot, 0, 0);

        const auto eventRelativeToPane = event.getEventRelativeTo(this);
        auto mouseDownInPane = eventRelativeToPane.getMouseDownPosition();
        mouseDownInPane.x = juce::jlimit(0, juce::jmax(0, dragImage.getWidth() - 1), mouseDownInPane.x);
        mouseDownInPane.y = juce::jlimit(0, juce::jmax(0, dragImage.getHeight() - 1), mouseDownInPane.y);
        juce::Point<int> const dragImageOffset(-mouseDownInPane.x, -mouseDownInPane.y);

        container->startDragging(dragDescription, this, juce::ScaledImage(dragImage), true, &dragImageOffset,
                                 &event.source);
    }
}

void PaneComponent::updateHeaderLegend()
{
    if (!header_ || !body_)
        return;

    std::vector<PaneHeader::LegendEntry> legend;
    if (auto const* stack = body_->getWaveformStack())
    {
        for (size_t i = 0; i < stack->getOscillatorCount(); ++i)
        {
            if (auto const* oscillator = stack->getOscillatorAt(i))
                legend.push_back({.name = oscillator->getName(),
                                  .colour = oscillator->getColour(),
                                  .mode = oscillator->getProcessingMode(),
                                  .visible = oscillator->isVisible()});
        }
    }
    header_->setLegend(std::move(legend));
}

bool PaneComponent::isInterestedInDragSource(const SourceDetails& dragSourceDetails)
{
    // Accept drags from other PaneComponents
    if (auto const* sourcePane = dynamic_cast<PaneComponent*>(dragSourceDetails.sourceComponent.get()))
    {
        return sourcePane->getPaneId().id != paneId_.id;
    }
    return false;
}

void PaneComponent::itemDragEnter(const SourceDetails& /*dragSourceDetails*/)
{
    isDragOver_ = true;
    repaint();
}

void PaneComponent::itemDragExit(const SourceDetails& /*dragSourceDetails*/)
{
    isDragOver_ = false;
    repaint();
}

void PaneComponent::itemDropped(const SourceDetails& dragSourceDetails)
{
    isDragOver_ = false;
    repaint();

    // Get the dragged pane ID from the description
    if (dragSourceDetails.description.isString())
    {
        PaneId movedPaneId;
        movedPaneId.id = dragSourceDetails.description.toString();

        // Notify callback
        if (paneReorderedCallback_)
        {
            paneReorderedCallback_(movedPaneId, paneId_);
        }
    }
}

// Oscillator management - delegates to body

void PaneComponent::addOscillator(const Oscillator& oscillator)
{
    if (body_)
    {
        body_->addOscillator(oscillator);
        updateHeaderLegend();
    }
}

void PaneComponent::removeOscillator(const OscillatorId& oscillatorId)
{
    if (body_)
    {
        body_->removeOscillator(oscillatorId);
        updateHeaderLegend();
    }
}

void PaneComponent::clearOscillators()
{
    if (body_)
    {
        body_->clearOscillators();
        updateHeaderLegend();
    }
}

void PaneComponent::updateOscillatorSource(const OscillatorId& oscillatorId, const SourceId& newSourceId)
{
    if (body_)
        body_->updateOscillatorSource(oscillatorId, newSourceId);
}

void PaneComponent::updateOscillator(const OscillatorId& oscillatorId, ProcessingMode mode, bool visible)
{
    if (body_)
    {
        body_->updateOscillator(oscillatorId, mode, visible);
        updateHeaderLegend(); // The legend shows the mode and hidden traces
    }
}

void PaneComponent::updateOscillatorName(const OscillatorId& oscillatorId, const juce::String& name)
{
    if (body_)
    {
        body_->updateOscillatorName(oscillatorId, name);
        updateHeaderLegend(); // The legend names the traces
    }
}

void PaneComponent::updateOscillatorColor(const OscillatorId& oscillatorId, juce::Colour color)
{
    if (body_)
    {
        body_->updateOscillatorColor(oscillatorId, color);
        updateHeaderLegend(); // The legend shows the colour
    }
}

void PaneComponent::updateOscillatorFull(const Oscillator& oscillator)
{
    if (body_)
    {
        body_->updateOscillatorFull(oscillator);
        updateHeaderLegend();
    }
}

size_t PaneComponent::getOscillatorCount() const { return body_ ? body_->getOscillatorCount() : 0; }

// Display settings - delegates to body

void PaneComponent::setShowGrid(bool enabled)
{
    if (body_)
        body_->setShowGrid(enabled);
}

void PaneComponent::setGridConfig(const GridConfiguration& config)
{
    if (body_)
        body_->setGridConfig(config);
}

void PaneComponent::setAutoScale(bool enabled)
{
    if (body_)
        body_->setAutoScale(enabled);
}

void PaneComponent::toggleHoldDisplay() { setHoldDisplay(!isHeld_); }

void PaneComponent::setHoldDisplay(bool enabled)
{
    isHeld_ = enabled;
    if (body_)
        body_->setHoldDisplay(enabled);
    syncHoldButton();
}

std::optional<WaveformStack::HeldHistory> PaneComponent::getHeldHistory() const
{
    return body_ ? body_->getHeldHistory() : std::nullopt;
}

void PaneComponent::holdWith(WaveformStack::HeldHistory history)
{
    isHeld_ = true;
    if (body_)
        body_->holdWith(std::move(history));
    syncHoldButton();
}

void PaneComponent::syncHoldButton()
{
    // Called after a programmatic change; skipping an unchanged button avoids a loop
    if (header_ && header_->getActionBar() &&
        header_->getActionBar()->isActionToggled(PaneAction::ToggleHold) != isHeld_)
        header_->getActionBar()->setActionToggled(PaneAction::ToggleHold, isHeld_);
}

void PaneComponent::setGainDb(float dB)
{
    if (body_)
        body_->setGainDb(dB);
}

void PaneComponent::setDisplaySamples(int samples)
{
    if (body_)
        body_->setDisplaySamples(samples);
}

void PaneComponent::setTrigger(const DisplayTriggerSettings& settings)
{
    if (body_)
        body_->setTrigger(settings);
}

void PaneComponent::setSampleRate(int sampleRate)
{
    if (body_)
        body_->setSampleRate(sampleRate);
}

void PaneComponent::requestWaveformRestartAtTimestamp(int64_t timelineSampleTimestamp)
{
    if (body_)
        body_->requestWaveformRestartAtTimestamp(timelineSampleTimestamp);
}

void PaneComponent::highlightOscillator(const OscillatorId& oscillatorId)
{
    if (body_)
        body_->highlightOscillator(oscillatorId);
}

void PaneComponent::setPaneName(const juce::String& name)
{
    paneName_ = name;
    if (header_)
        header_->setPaneName(name);
}

juce::String PaneComponent::getPaneName() const { return paneName_; }

// Test access

WaveformComponent* PaneComponent::getWaveformAt(size_t index) const
{
    if (body_ && body_->getWaveformStack())
        return body_->getWaveformStack()->getWaveformAt(index);
    return nullptr;
}

const Oscillator* PaneComponent::getOscillatorAt(size_t index) const
{
    if (body_ && body_->getWaveformStack())
        return body_->getWaveformStack()->getOscillatorAt(index);
    return nullptr;
}

} // namespace multiscoper
