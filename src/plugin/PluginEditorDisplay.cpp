/*
    MultiScoper - Plugin Editor display
    Display settings applied to every pane, and how the panes are drawn (GPU or software).
*/

#include "ui/controllers/GpuRenderCoordinator.h"
#include "ui/controllers/OscillatorPanelController.h"
#include "ui/layout/sections/OptionsSection.h"
#include "ui/managers/DisplaySettingsManager.h"
#include "ui/panels/StatusBarComponent.h"

#include "plugin/PluginEditor.h"

namespace multiscoper
{

void MultiScoperPluginEditor::setShowGridForAllPanes(bool enabled)
{
    if (displaySettingsManager_ != nullptr)
        displaySettingsManager_->setShowGridForAll(enabled);
}

void MultiScoperPluginEditor::setGridConfigForAllPanes(const GridConfiguration& config)
{
    if (displaySettingsManager_ != nullptr)
        displaySettingsManager_->setGridConfigForAll(config);
    // Timing/grid changes affect the time axis and grid line placement
    // irrespective of audio activity; force one repaint so the new config
    // is visible immediately even when input is silent.
    if (renderCoordinator_ != nullptr)
        renderCoordinator_->forceRepaint();
}

void MultiScoperPluginEditor::setAutoScaleForAllPanes(bool enabled)
{
    if (displaySettingsManager_ != nullptr)
        displaySettingsManager_->setAutoScaleForAll(enabled);
}

void MultiScoperPluginEditor::setGainDbForAllPanes(float dB)
{
    if (displaySettingsManager_ != nullptr)
        displaySettingsManager_->setGainDbForAll(dB);
}

void MultiScoperPluginEditor::setDisplaySamplesForAllPanes(int samples)
{
    if (displaySettingsManager_ != nullptr)
        displaySettingsManager_->setDisplaySamplesForAll(samples);
    // Time-interval / sync changes scale the visible window — repaint so
    // the new display length is rendered even before audio resumes.
    if (renderCoordinator_ != nullptr)
        renderCoordinator_->forceRepaint();
}

void MultiScoperPluginEditor::setSampleRateForAllPanes(int sampleRate)
{
    if (displaySettingsManager_ != nullptr)
        displaySettingsManager_->setSampleRateForAll(sampleRate);
}

GpuStatus MultiScoperPluginEditor::getGpuStatus() const
{
    return renderCoordinator_ != nullptr ? renderCoordinator_->getGpuStatus() : GpuStatus{};
}

void MultiScoperPluginEditor::handleGpuUnavailable()
{
    // GPU mode would leave every pane blank; software rendering draws the same
    // picture. The toggle and saved state follow so the UI tells the truth;
    // switching GPU back on retries (e.g. after a driver update).
    setGpuRenderingEnabled(false);
    if (statusBar_ != nullptr)
        statusBar_->setHintText(GPU_UNAVAILABLE_HINT);
}

void MultiScoperPluginEditor::setGpuRenderingEnabled(bool enabled)
{
    if (renderCoordinator_ != nullptr)
        renderCoordinator_->setGpuRenderingEnabled(enabled);

    if (enabled && statusBar_ != nullptr && statusBar_->getHintText() == GPU_UNAVAILABLE_HINT)
        statusBar_->setHintText({});

    if (sidebar_ != nullptr && sidebar_->getOptionsSection() != nullptr)
        sidebar_->getOptionsSection()->setGpuRenderingEnabled(enabled);

    processor_.getState().setGpuRenderingEnabled(enabled);

    if (oscillatorPanelController_ != nullptr)
        oscillatorPanelController_->refreshPanels();
}

const std::vector<std::unique_ptr<PaneComponent>>& MultiScoperPluginEditor::getPaneComponents() const
{
    static const std::vector<std::unique_ptr<PaneComponent>> empty;
    if (oscillatorPanelController_ == nullptr)
        return empty;
    return oscillatorPanelController_->getPaneComponents();
}

void MultiScoperPluginEditor::refreshPanels()
{
    // OscillatorPanelController::refreshPanels() is the authoritative path
    // and already forces a GL repaint at its tail — no need to duplicate
    // the forceRepaint() here.
    if (oscillatorPanelController_ != nullptr)
        oscillatorPanelController_->refreshPanels();
}

} // namespace multiscoper
