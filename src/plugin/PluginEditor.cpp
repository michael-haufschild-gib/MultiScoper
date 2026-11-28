/*
    MultiScoper - Plugin Editor Implementation
    Main plugin GUI
*/

#include "plugin/PluginEditor.h"

#include "core/InstanceRegistry.h"
#include "ui/components/AnimationSettings.h"
#include "ui/components/SurfaceStyle.h"
#include "ui/controllers/GpuRenderCoordinator.h"
#include "ui/controllers/OscillatorPanelController.h"
#include "ui/layout/LayoutCoordinator.h"
#include "ui/layout/PaneComponent.h"
#include "ui/layout/PaneContainerComponent.h"
#include "ui/layout/PluginEditorLayout.h"
#include "ui/layout/SourceCoordinator.h"
#include "ui/managers/DialogManager.h"
#include "ui/managers/DisplaySettingsManager.h"
#include "ui/managers/PerformanceMetricsController.h"
#include "ui/panels/StatusBarComponent.h"
#include "ui/panels/WaveformComponent.h"
#include "ui/theme/ThemeCoordinator.h"
#include "ui/theme/ThemeManager.h"

#include "rendering/ShaderRegistry.h"
#include "rendering/VisualConfiguration.h"
#include "tools/PluginEditor_Adapters.h"
#if MULTISCOPER_ENABLE_TEST_SERVER
    #include "tools/test_server/PluginTestServer.h"
#endif

#include <cmath>
#include <limits>

namespace
{
int64_t convertTimelineTimestampToCaptureDomain(int64_t timestamp, int sourceRate, int captureRate)
{
    if (timestamp <= 0)
        return 0;

    if (sourceRate <= 0 || captureRate <= 0 || sourceRate == captureRate)
        return timestamp;

    const long double scaled = (static_cast<long double>(timestamp) * static_cast<long double>(captureRate)) /
                               static_cast<long double>(sourceRate);
    if (!std::isfinite(static_cast<double>(scaled)))
        return timestamp;
    if (scaled <= 0.0L)
        return 0;

    constexpr auto maxValue = static_cast<long double>(std::numeric_limits<int64_t>::max());
    if (scaled >= maxValue)
        return std::numeric_limits<int64_t>::max();

    return static_cast<int64_t>(std::llround(scaled));
}
} // namespace

namespace multiscoper
{

MultiScoperPluginEditor::MultiScoperPluginEditor(MultiScoperPluginProcessor& p)
    : AudioProcessorEditor(&p)
    , processor_(p)
    , serviceContext_{
          .instanceRegistry = processor_.getInstanceRegistry(),
          .themeService = processor_.getThemeService(),
          .shaderRegistry = processor_.getShaderRegistry(),
          .presetManager = processor_.getPresetManager(),
          .framePacer = processor_.getFramePacer(),
      }
{
    // Create coordinators. The dedicated onSourceRemoved callback is the only
    // path that clears oscillator source bindings — the aggregate onSourcesChanged
    // no longer destructively clears unresolved persisted bindings (they may
    // simply be waiting for a sibling plugin's prepareToPlay to complete).
    sourceCoordinator_ = std::make_unique<SourceCoordinator>(
        processor_.getInstanceRegistry(), [this] { onSourcesChanged(); },
        [this](const SourceId& sourceId) { onSourceRemoved(sourceId); });
    themeCoordinator_ = std::make_unique<ThemeCoordinator>(processor_.getThemeService(),
                                                           [this](const ColorTheme& theme) { onThemeChanged(theme); });
    layoutCoordinator_ = std::make_unique<LayoutCoordinator>(windowLayout_, [this] { onLayoutChanged(); });

    processor_.getThemeService().setCurrentTheme(processor_.getState().getThemeName());

    // Install the project-wide LookAndFeel BEFORE any child components are
    // constructed so their colour lookups (called in ctor) see themed values.
    // Seed it with the active theme so first paint is already themed.
    //
    // Only the editor subtree gets lookAndFeel_ — the process-wide
    // juce::LookAndFeel::setDefaultLookAndFeel() is deliberately NOT touched.
    // Writing the process-global default from a plugin is a supply-chain
    // hazard:
    //   (a) non-MultiScoper plugins loaded in the same DAW process would have
    //       their theme overridden until MultiScoper is unloaded, and
    //   (b) multi-instance destruction cannot reliably restore a known
    //       prior default because other instances write the same global
    //       concurrently.
    //
    // Trade-off: juce::AlertWindow::showMessageBoxAsync(...) with no
    // associated component uses the global default LookAndFeel, so those
    // (rare) alerts render with JUCE's stock LookAndFeel_V4 chrome rather
    // than MultiScoper's dark theme. All other popups (PopupMenu, TooltipWindow,
    // modal AlertWindow shown from a themed parent) inherit this editor's
    // LookAndFeel through the component hierarchy. If future UX work needs
    // themed async alerts, replace the showMessageBoxAsync call sites with
    // a custom AlertWindow that explicitly setLookAndFeel(&lookAndFeel_).
    lookAndFeel_.applyTheme(processor_.getThemeService().getCurrentTheme());
    setLookAndFeel(&lookAndFeel_);

    // Controls animate unless macOS / Windows asks to reduce motion
    AnimationSettings::updateFromSystem();

    initUIComponents();
    initManagers();
    initControllerAndSettings();
    initTimingEngine();
    processor_.addStateListener(this);
    processor_.getGlobalPreferences().addListener(this);
    applyInterfacePreferences();

    oscillatorPanelController_->createDefaultOscillatorIfNeeded();
    onSourcesChanged();
    oscillatorPanelController_->refreshPanels();

    setResizable(true, true);
    setResizeLimits(WindowLayout::MIN_WINDOW_WIDTH, WindowLayout::MIN_WINDOW_HEIGHT, WindowLayout::MAX_WINDOW_WIDTH,
                    WindowLayout::MAX_WINDOW_HEIGHT);
    syncSizeFromState();
    startTimerHz(TIMER_REFRESH_RATE_HZ);

#if MULTISCOPER_ENABLE_TEST_SERVER
    if (juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone)
    {
        testServer_ = std::make_unique<PluginTestServer>(*this);
        testServer_->start(TEST_SERVER_PORT);
        DBG("Test server started on port " << TEST_SERVER_PORT);
    }
#endif
}

void MultiScoperPluginEditor::initUIComponents()
{
    viewport_ = std::make_unique<juce::Viewport>();
    contentComponent_ = std::make_unique<PaneContainerComponent>(processor_.getThemeService());
    viewport_->setViewedComponent(contentComponent_.get(), false);
    viewport_->setScrollBarsShown(true, false);
    addAndMakeVisible(*viewport_);

    sidebar_ = std::make_unique<SidebarComponent>(serviceContext_);
    addAndMakeVisible(*sidebar_);

    statusBar_ = std::make_unique<StatusBarComponent>(processor_.getThemeService());
    addAndMakeVisible(*statusBar_);
}

void MultiScoperPluginEditor::initManagers()
{
    dialogManager_ =
        std::make_unique<DialogManager>(*this, processor_.getThemeService(), processor_.getInstanceRegistry());
    configPopupAdapter_ = std::make_unique<ConfigPopupListenerAdapter>(*this);
    dialogManager_->addConfigPopupListener(configPopupAdapter_.get());

    metricsController_ = std::make_unique<PerformanceMetricsController>(
        processor_, processor_.getInstanceRegistry(), *statusBar_,
        [this] { return renderCoordinator_ != nullptr ? renderCoordinator_->getFramesDrawn() : std::uint64_t{0}; });
    editorLayout_ =
        std::make_unique<PluginEditorLayout>(*this, *viewport_, *contentComponent_, *sidebar_, *statusBar_, processor_);
    renderCoordinator_ = std::make_unique<GpuRenderCoordinator>(*this, *statusBar_, processor_.getFramePacer());
    renderCoordinator_->setOnGpuUnavailable([this] { handleGpuUnavailable(); });

    bool const gpuRenderingEnabled = processor_.getState().isGpuRenderingEnabled();
    renderCoordinator_->setGpuRenderingEnabled(gpuRenderingEnabled);
    // Seed the GL clear colour from the active theme.  The theme is applied
    // before this manager is constructed (ctor line ~82), so the first
    // notify-listeners fires before the renderer exists.  Push the current
    // theme directly so GPU mode never flashes transparent-black before the
    // next theme change.
    renderCoordinator_->setBackgroundColour(processor_.getThemeService().getCurrentTheme().backgroundPane);
    syncOptionsFromState();
}

void MultiScoperPluginEditor::syncOptionsFromState()
{
    auto* options = sidebar_ != nullptr ? sidebar_->getOptionsSection() : nullptr;
    if (options == nullptr)
        return;

    // Setters are silent: they show the saved values without echoing them back
    const auto& state = processor_.getState();
    options->setShowGrid(state.isShowGridEnabled());
    options->setAutoScale(state.isAutoScaleEnabled());
    options->setGainDb(state.getGainDb());
    options->setColumnCount(static_cast<int>(state.getColumnLayout()));
    options->setGpuRenderingEnabled(state.isGpuRenderingEnabled());
    const auto quality = state.getCaptureQualityConfig();
    options->setQualityPreset(quality.qualityPreset);
    options->setBufferDuration(quality.bufferDuration);
    options->setAutoAdjustQuality(quality.autoAdjustQuality);
    syncThemeOptions();
}

void MultiScoperPluginEditor::syncSidebarFromState()
{
    if (sidebar_ == nullptr)
        return;
    const auto& state = processor_.getState();
    sidebar_->setSidebarWidth(state.getSidebarWidth());
    sidebar_->setCollapsed(state.isSidebarCollapsed());
    sidebar_->snapWidthToTarget(); // As it was left, without animating there
}

void MultiScoperPluginEditor::syncSizeFromState()
{
    const auto& state = processor_.getState();
    setSize(juce::jlimit(WindowLayout::MIN_WINDOW_WIDTH, WindowLayout::MAX_WINDOW_WIDTH, state.getEditorWidth()),
            juce::jlimit(WindowLayout::MIN_WINDOW_HEIGHT, WindowLayout::MAX_WINDOW_HEIGHT, state.getEditorHeight()));
    savedSizeApplied_ = true;
}

void MultiScoperPluginEditor::syncThemeOptions()
{
    auto* options = sidebar_ != nullptr ? sidebar_->getOptionsSection() : nullptr;
    if (options == nullptr)
        return;
    auto const& themes = processor_.getThemeService();
    options->setAvailableThemes(themes.getAvailableThemes());
    options->setCurrentTheme(themes.getCurrentTheme().name);
}

void MultiScoperPluginEditor::stateRestored()
{
    // Timing controls follow via TimingEngine::Listener::stateRestored.
    // Size first: every layout pass below records the window size into the state.
    syncSizeFromState();
    const auto& state = processor_.getState();
    processor_.getThemeService().setCurrentTheme(state.getThemeName());
    if (renderCoordinator_ != nullptr && renderCoordinator_->isGpuRenderingEnabled() != state.isGpuRenderingEnabled())
        setGpuRenderingEnabled(state.isGpuRenderingEnabled());
    syncOptionsFromState();
    syncSidebarFromState();
    refreshPanels(); // Oscillators, panes and their display settings
    resized();       // Column layout
}

void MultiScoperPluginEditor::initControllerAndSettings()
{
    // Two-phase initialization to resolve circular dependency:
    // Controller owns the pane vector, Manager needs to reference it,
    // but Controller needs Manager for applying settings.
    oscillatorPanelController_ = std::make_unique<OscillatorPanelController>(processor_, serviceContext_,
                                                                             *contentComponent_, *renderCoordinator_);

    // Snapshot callback prevents iterator invalidation if pane vector changes during settings updates
    displaySettingsManager_ = std::make_unique<DisplaySettingsManager>([this] {
        std::vector<PaneComponent*> snapshot;
        for (auto const& pane : oscillatorPanelController_->getPaneComponents())
        {
            if (pane)
                snapshot.push_back(pane.get());
        }
        return snapshot;
    });

    oscillatorPanelController_->initialize(sidebar_.get(), dialogManager_.get(), displaySettingsManager_.get());
    sidebar_->addListener(oscillatorPanelController_.get());
    sidebar_->addListener(this);
    syncSidebarFromState();

    oscillatorPanelController_->setLayoutNeededCallback([this] {
        if (editorLayout_)
            editorLayout_->updateLayout(oscillatorPanelController_->getPaneComponents());
    });
}

void MultiScoperPluginEditor::initTimingEngine()
{
    timingEngineAdapter_ = std::make_unique<TimingEngineListenerAdapter>(*this);
    processor_.getTimingEngine().addListener(timingEngineAdapter_.get());
    refreshTimingSidebarFromEngine();
}

void MultiScoperPluginEditor::refreshTimingSidebarFromEngine()
{
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());

    if (sidebar_ == nullptr)
        return;

    auto* timingSection = sidebar_->getTimingSection();
    if (timingSection == nullptr)
        return;

    auto const timingConfig = processor_.getTimingEngine().toEntityConfig();
    auto const engineTimingConfig = processor_.getTimingEngine().getConfig();

    const auto displayTrigger = processor_.getTimingEngine().getDisplayTrigger();

    WaveformMode waveformMode = WaveformMode::FreeRunning;
    if (engineTimingConfig.triggerMode == WaveformTriggerMode::Midi)
        waveformMode = WaveformMode::RestartOnNote;
    else if (displayTrigger.enabled)
        waveformMode = WaveformMode::Triggered;
    else if (engineTimingConfig.syncToPlayhead)
        waveformMode = WaveformMode::RestartOnPlay;

    // Edge and level first: selecting Triggered reads the section's edge. The engine
    // stores an edge only while an edge trigger is active; otherwise Rising is the default.
    timingSection->setTriggerLevel(displayTrigger.level);
    timingSection->setTriggerEdge(displayTrigger.enabled ? displayTrigger.edge : TriggerEdge::Rising);

    timingSection->setTimingMode(timingConfig.timingMode);
    timingSection->setTimeIntervalMs(timingConfig.timeIntervalMs);
    timingSection->setNoteInterval(timingConfig.noteInterval);
    timingSection->setHostSyncEnabled(timingConfig.hostSyncEnabled);
    timingSection->setHostBPM(timingConfig.hostBPM);
    timingSection->setWaveformMode(waveformMode);
}

MultiScoperPluginEditor::~MultiScoperPluginEditor()
{
    stopTimer();
    processor_.getGlobalPreferences().removeListener(this);
    // The size a new instance opens with: the one the user last closed a window at
    processor_.getGlobalPreferences().setDefaultEditorSize(getWidth(), getHeight());

    if (renderCoordinator_)
        renderCoordinator_->detach();

#if MULTISCOPER_ENABLE_TEST_SERVER
    if (testServer_)
        testServer_->stop();
#endif

    if (sidebar_ && oscillatorPanelController_)
        sidebar_->removeListener(oscillatorPanelController_.get());

    if (sidebar_)
        sidebar_->removeListener(this);

    if (dialogManager_ && configPopupAdapter_)
        dialogManager_->removeConfigPopupListener(configPopupAdapter_.get());

    if (timingEngineAdapter_)
        processor_.getTimingEngine().removeListener(timingEngineAdapter_.get());
    processor_.removeStateListener(this);

    // Detach LookAndFeel before lookAndFeel_ is destroyed. The process-wide
    // default is never modified by MultiScoper (see ctor comment), so no restore
    // is needed here.
    setLookAndFeel(nullptr);
}

void MultiScoperPluginEditor::parentHierarchyChanged()
{
    juce::AudioProcessorEditor::parentHierarchyChanged();
    if (getParentComponent() == nullptr && renderCoordinator_)
    {
        stopTimer();
        renderCoordinator_->detach();
        DBG("OpenGL context detached early");
    }
}

void MultiScoperPluginEditor::paint(juce::Graphics& g)
{
    if (!renderCoordinator_ || !renderCoordinator_->isGpuRenderingEnabled())
    {
        const auto& theme = themeCoordinator_->getCurrentTheme();

        // Solid base
        g.fillAll(theme.backgroundPrimary);

        // Subtle accent-tinted radial gradient overlay
        auto const glass = SurfaceStyle::fromTheme(theme);

        auto const bounds = getLocalBounds().toFloat();
        auto const accentLow = glass.accent.withAlpha(0.08f);
        auto const transparent = glass.accent.withAlpha(0.0f);

        // Top-left radial accent wash
        const juce::ColourGradient topLeft(accentLow, bounds.getWidth() * 0.2f, bounds.getHeight() * 0.1f, transparent,
                                           bounds.getWidth() * 0.7f, bounds.getHeight() * 0.6f, true);
        g.setGradientFill(topLeft);
        g.fillRect(bounds);

        // Bottom-right radial accent wash (dimmer)
        const juce::ColourGradient bottomRight(glass.accent.withAlpha(0.05f), bounds.getWidth() * 0.8f,
                                               bounds.getHeight() * 0.9f, transparent, bounds.getWidth() * 0.3f,
                                               bounds.getHeight() * 0.4f, true);
        g.setGradientFill(bottomRight);
        g.fillRect(bounds);
    }
}

void MultiScoperPluginEditor::resized()
{
    if (editorLayout_)
    {
        editorLayout_->resized();
        // Layout engine expects a vector of unique_ptr<PaneComponent>
        // We pass the one from the controller
        editorLayout_->updateLayout(oscillatorPanelController_->getPaneComponents());
    }
    // Remember the size with the project
    if (savedSizeApplied_)
        processor_.getState().setEditorSize(getWidth(), getHeight());
    // Resize changes the scene even when audio is silent — request a paint.
    if (renderCoordinator_)
        renderCoordinator_->forceRepaint();
}

void MultiScoperPluginEditor::timerCallback()
{
    processor_.getTimingEngine().dispatchPendingUpdates();

    // Readouts nobody can see are not measured
    if (metricsController_ && isStatusBarShown())
        metricsController_->update();

    if (displaySettingsManager_)
    {
        auto& timingEngine = processor_.getTimingEngine();
        const auto timingConfig = timingEngine.getConfig();
        const bool restartModeActive =
            timingConfig.syncToPlayhead || timingConfig.triggerMode == WaveformTriggerMode::Midi;

        if (restartModeActive && timingEngine.checkAndClearTrigger())
        {
            auto triggerTimestamp = static_cast<int64_t>(std::llround(timingConfig.lastSyncTimestamp));
            if (triggerTimestamp <= 0)
            {
                auto const hostTimestamp = timingEngine.getHostInfo().timeInSamples;
                if (hostTimestamp > 0)
                    triggerTimestamp = hostTimestamp;
            }

            const int sourceRate = juce::jmax(1, static_cast<int>(std::llround(processor_.getSampleRate())));
            const int captureRate = juce::jmax(1, processor_.getCaptureRate());
            triggerTimestamp = convertTimelineTimestampToCaptureDomain(triggerTimestamp, sourceRate, captureRate);

            displaySettingsManager_->requestWaveformRestartAtTimestampForAll(juce::jmax<int64_t>(0, triggerTimestamp));
        }
    }

    if (renderCoordinator_)
        renderCoordinator_->updateRendering(oscillatorPanelController_->getPaneComponents());
}

} // namespace multiscoper
