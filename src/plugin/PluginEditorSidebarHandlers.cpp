/*
    MultiScoper - Plugin Editor Sidebar and Settings Handlers
*/

#include "ui/controllers/GpuRenderCoordinator.h"
#include "ui/controllers/OscillatorPanelController.h"
#include "ui/managers/DialogManager.h"
#include "ui/managers/DisplaySettingsManager.h"
#include "ui/managers/PerformanceMetricsController.h"
#include "ui/panels/StatusBarComponent.h"

#include "plugin/PluginEditor.h"

#include <set>

namespace multiscoper
{
namespace
{
using SourceIdSet = std::set<juce::String>;

SourceIdSet collectAvailableSourceIds(const std::vector<SourceInfo>& sources)
{
    SourceIdSet ids;
    for (const auto& source : sources)
        ids.insert(source.sourceId.id);
    return ids;
}

bool sourceIdExists(const SourceIdSet& ids, const SourceId& sourceId) { return ids.contains(sourceId.id); }
} // namespace

void MultiScoperPluginEditor::refreshSidebarOscillatorList(const std::vector<Oscillator>& oscillators)
{
    if (sidebar_ != nullptr)
        sidebar_->refreshOscillatorList(oscillators);
}

void MultiScoperPluginEditor::onSourcesChanged()
{
    const auto sources = processor_.getInstanceRegistry().getAllSources();
    const auto availableSourceIds = collectAvailableSourceIds(sources);

    const auto ownSourceId = processor_.getSourceId();
    const bool ownSourceAvailable = ownSourceId.isValid() && sourceIdExists(availableSourceIds, ownSourceId);

    auto& state = processor_.getState();
    auto oscillators = state.getOscillators();
    bool updated = false;

    // Adopt own source for oscillators that have no source yet, but do NOT
    // clear persisted-but-currently-unresolved bindings: a sibling plugin's
    // registration may arrive moments later (async deferRegistration, or
    // setStateInformation/prepareToPlay racing), and wiping the binding here
    // would permanently destroy it. Targeted clearing happens only via
    // onSourceRemoved when the registry explicitly reports a removal.
    for (auto& osc : oscillators)
    {
        const auto currentSourceId = osc.getSourceId();

        if (currentSourceId.isNoSource())
            continue;

        if (!currentSourceId.isValid() && ownSourceAvailable)
        {
            osc.setSourceId(ownSourceId);
            state.updateOscillator(osc);
            updated = true;
        }
    }

    if (updated && oscillatorPanelController_ != nullptr)
        oscillatorPanelController_->refreshPanels();
}

void MultiScoperPluginEditor::onSourceRemoved(const SourceId& sourceId)
{
    auto& state = processor_.getState();
    auto oscillators = state.getOscillators();
    bool updated = false;

    for (auto& osc : oscillators)
    {
        if (osc.getSourceId() == sourceId)
        {
            osc.clearSource();
            state.updateOscillator(osc);
            updated = true;
        }
    }

    if (updated && oscillatorPanelController_ != nullptr)
        oscillatorPanelController_->refreshPanels();
}

void MultiScoperPluginEditor::onThemeChanged(const ColorTheme& newTheme)
{
    // Push the new theme into the project-wide LookAndFeel so raw JUCE
    // widgets (Label/ListBox/AlertWindow/PopupMenu/etc.) update their
    // colour IDs in lockstep with MultiScoper-themed components.
    lookAndFeel_.applyTheme(newTheme);

    // Whatever changed the theme (dropdown, theme editor, another instance, a recall),
    // the session saves it and the sidebar shows it.
    processor_.getState().setThemeName(newTheme.name);
    syncThemeOptions();

    repaint();

    if (statusBar_ != nullptr)
        statusBar_->repaint();

    if (sidebar_ != nullptr)
        sidebar_->repaint();

    if (oscillatorPanelController_ != nullptr)
    {
        for (auto& pane : oscillatorPanelController_->getPaneComponents())
        {
            if (pane != nullptr)
                pane->repaint();
        }
    }

    // In GPU mode, PaneComponent/PaneBody/WaveformComponent deliberately skip
    // their own background fills so the OpenGL layer (which JUCE composites
    // *beneath* the component tree) shows through.  That means the visible
    // pane background comes from the GL clear colour — which defaults to
    // transparent-black.  Push the theme's pane colour into the GL renderer
    // so light themes don't leave a dark clear behind dark text.
    if (renderCoordinator_ != nullptr)
    {
        renderCoordinator_->setBackgroundColour(newTheme.backgroundPane);
        // Continuous GL repainting is disabled; if audio is silent the GL
        // context would otherwise skip repainting and the waveforms would
        // render with the previous theme's colours until audio resumes.
        renderCoordinator_->forceRepaint();
    }
}

void MultiScoperPluginEditor::onLayoutChanged()
{
    if (editorLayout_ != nullptr)
        resized();
}

void MultiScoperPluginEditor::toggleSidebar()
{
    if (sidebar_ != nullptr)
        sidebar_->toggleCollapsed();
}

void MultiScoperPluginEditor::onSidebarWidthChanged(int newWidth)
{
    windowLayout_.setSidebarWidth(newWidth);
    processor_.getState().setSidebarWidth(newWidth);
    resized();
}

void MultiScoperPluginEditor::onSidebarCollapsedStateChanged(bool collapsed)
{
    windowLayout_.setSidebarCollapsed(collapsed);
    processor_.getState().setSidebarCollapsed(collapsed);
    resized();
}

void MultiScoperPluginEditor::sidebarWidthChanged(int newWidth) { onSidebarWidthChanged(newWidth); }

// The width a new instance opens with: the user's, recorded once per drag
void MultiScoperPluginEditor::sidebarResizeFinished(int width)
{
    processor_.getGlobalPreferences().setDefaultSidebarWidth(width);
}

void MultiScoperPluginEditor::sidebarCollapsedStateChanged(bool collapsed)
{
    onSidebarCollapsedStateChanged(collapsed);
}

void MultiScoperPluginEditor::timingModeChanged(TimingMode mode) { processor_.getTimingEngine().setTimingMode(mode); }

void MultiScoperPluginEditor::noteIntervalChanged(NoteInterval interval)
{
    processor_.getTimingEngine().setNoteIntervalFromEntity(interval);
}

void MultiScoperPluginEditor::timeIntervalChanged(float ms) { processor_.getTimingEngine().setTimeIntervalMs(ms); }

void MultiScoperPluginEditor::hostSyncChanged(bool enabled)
{
    processor_.getTimingEngine().setHostSyncEnabled(enabled);
}

void MultiScoperPluginEditor::waveformModeChanged(WaveformMode mode)
{
    auto& timingEngine = processor_.getTimingEngine();

    switch (mode)
    {
        case WaveformMode::FreeRunning:
            timingEngine.setWaveformTriggerMode(WaveformTriggerMode::None);
            timingEngine.setSyncToPlayhead(false);
            break;
        case WaveformMode::RestartOnPlay:
            timingEngine.setWaveformTriggerMode(WaveformTriggerMode::None);
            timingEngine.setSyncToPlayhead(true);
            break;
        case WaveformMode::RestartOnNote:
            timingEngine.setWaveformTriggerMode(WaveformTriggerMode::Midi);
            timingEngine.setSyncToPlayhead(false);
            break;
        case WaveformMode::Triggered:
        {
            auto const* timingSection = sidebar_ != nullptr ? sidebar_->getTimingSection() : nullptr;
            const auto edge = timingSection != nullptr ? timingSection->getTriggerEdge() : TriggerEdge::Rising;
            timingEngine.setWaveformTriggerMode(waveformTriggerModeForEdge(edge));
            timingEngine.setSyncToPlayhead(false);
            break;
        }
    }

    applyDisplayTrigger();
}

void MultiScoperPluginEditor::bpmChanged(float bpm) { processor_.getTimingEngine().setInternalBPM(bpm); }

void MultiScoperPluginEditor::triggerEdgeChanged(TriggerEdge edge)
{
    auto& timingEngine = processor_.getTimingEngine();

    // The edge only takes effect while an edge trigger is active; otherwise the
    // sidebar keeps it for the next time Triggered is selected.
    if (edgeForWaveformTriggerMode(timingEngine.getConfig().triggerMode).has_value())
    {
        timingEngine.setWaveformTriggerMode(waveformTriggerModeForEdge(edge));
        applyDisplayTrigger();
    }
}

void MultiScoperPluginEditor::triggerLevelChanged(float level)
{
    processor_.getTimingEngine().setTriggerThreshold(level);
    applyDisplayTrigger();
}

void MultiScoperPluginEditor::applyDisplayTrigger()
{
    if (displaySettingsManager_)
        displaySettingsManager_->setTriggerForAll(processor_.getTimingEngine().getDisplayTrigger());
}

void MultiScoperPluginEditor::gainChanged(float dB)
{
    processor_.getState().setGainDb(dB);
    setGainDbForAllPanes(dB);
}

void MultiScoperPluginEditor::showGridChanged(bool enabled)
{
    processor_.getState().setShowGridEnabled(enabled);
    setShowGridForAllPanes(enabled);
    // Grid visibility toggle is a pure visual change; silent audio would
    // leave it unrendered until audio resumes.
    if (renderCoordinator_ != nullptr)
        renderCoordinator_->forceRepaint();
}

void MultiScoperPluginEditor::autoScaleChanged(bool enabled)
{
    processor_.getState().setAutoScaleEnabled(enabled);
    setAutoScaleForAllPanes(enabled);
    // Autoscale changes the vertical mapping — must repaint even if no new
    // samples arrive for a while.
    if (renderCoordinator_ != nullptr)
        renderCoordinator_->forceRepaint();
}

void MultiScoperPluginEditor::layoutChanged(int columnCount)
{
    const int normalizedColumns = juce::jlimit(1, 3, columnCount);
    processor_.getState().setColumnLayout(static_cast<ColumnLayout>(normalizedColumns));
    processor_.getGlobalPreferences().setDefaultColumnLayout(normalizedColumns); // What a new instance opens with
    resized();
}

void MultiScoperPluginEditor::themeChanged(const juce::String& themeName)
{
    processor_.getState().setThemeName(themeName);
    processor_.getThemeService().setCurrentTheme(themeName);
}

void MultiScoperPluginEditor::themeEditorRequested()
{
    // Themes created or renamed in the editor must appear in the dropdown afterwards
    if (dialogManager_ != nullptr)
        dialogManager_->showThemeEditor([this] { syncThemeOptions(); });
}

void MultiScoperPluginEditor::gpuRenderingChanged(bool enabled) { setGpuRenderingEnabled(enabled); }

// User preferences: every open editor follows through globalPreferencesChanged()
void MultiScoperPluginEditor::statusBarChanged(bool shown)
{
    processor_.getGlobalPreferences().setShowStatusBar(shown);
}

void MultiScoperPluginEditor::tooltipsChanged(bool enabled)
{
    processor_.getGlobalPreferences().setTooltipsEnabled(enabled);
}

void MultiScoperPluginEditor::globalPreferencesChanged() { applyInterfacePreferences(); }

void MultiScoperPluginEditor::applyInterfacePreferences()
{
    auto const& preferences = processor_.getGlobalPreferences();
    bool const tooltips = preferences.getTooltipsEnabled();
    if (!tooltips)
        tooltipWindow_.reset();
    else if (tooltipWindow_ == nullptr)
        tooltipWindow_ = std::make_unique<juce::TooltipWindow>(this);

    bool const statusBar = preferences.getShowStatusBar();
    if (statusBar_ != nullptr && statusBar_->isVisible() != statusBar)
    {
        statusBar_->setVisible(statusBar);
        // Measuring paused while the bar was hidden: start the readouts afresh
        if (statusBar && metricsController_ != nullptr)
            metricsController_->restartReadings();
        resized(); // The panes take the bar's height, or give it back
    }

    if (auto* options = sidebar_ != nullptr ? sidebar_->getOptionsSection() : nullptr)
    {
        options->setStatusBarShown(statusBar);
        options->setTooltipsEnabled(tooltips);
    }
}

bool MultiScoperPluginEditor::isStatusBarShown() const { return statusBar_ != nullptr && statusBar_->isVisible(); }

juce::Rectangle<int> MultiScoperPluginEditor::getPaneArea() const
{
    return viewport_ != nullptr ? viewport_->getBounds() : juce::Rectangle<int>{};
}

void MultiScoperPluginEditor::qualityPresetChanged(QualityPreset preset)
{
    auto config = processor_.getState().getCaptureQualityConfig();
    if (config.qualityPreset == preset)
        return;

    config.qualityPreset = preset;
    processor_.getState().setCaptureQualityConfig(config);
}

void MultiScoperPluginEditor::bufferDurationChanged(BufferDuration duration)
{
    auto config = processor_.getState().getCaptureQualityConfig();
    if (config.bufferDuration == duration)
        return;

    config.bufferDuration = duration;
    processor_.getState().setCaptureQualityConfig(config);
}

void MultiScoperPluginEditor::autoAdjustQualityChanged(bool enabled)
{
    auto config = processor_.getState().getCaptureQualityConfig();
    if (config.autoAdjustQuality == enabled)
        return;

    config.autoAdjustQuality = enabled;
    processor_.getState().setCaptureQualityConfig(config);
}

void MultiScoperPluginEditor::onConfigPopupClosed()
{
    if (dialogManager_ != nullptr)
        dialogManager_->closeConfigPopup();
}

void MultiScoperPluginEditor::updateTimingSidebarMode(TimingMode mode)
{
    if (sidebar_ == nullptr)
        return;

    if (auto* timingSection = sidebar_->getTimingSection())
        timingSection->setTimingMode(mode);
}

void MultiScoperPluginEditor::updateTimingSidebarHostSyncEnabled(bool enabled)
{
    if (sidebar_ == nullptr)
        return;

    if (auto* timingSection = sidebar_->getTimingSection())
        timingSection->setHostSyncEnabled(enabled);
}

void MultiScoperPluginEditor::updateTimingSidebarHostBpm(float bpm)
{
    if (sidebar_ == nullptr)
        return;

    if (auto* timingSection = sidebar_->getTimingSection())
        timingSection->setHostBPM(bpm);
}

} // namespace multiscoper
