/*
    MultiScoper - Plugin Editor Header
    Main plugin GUI
*/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#if MULTISCOPER_ENABLE_OPENGL
    #include <juce_opengl/juce_opengl.h>
#endif
#include "core/GlobalPreferences.h"
#include "core/ServiceContext.h"
#include "ui/components/TestId.h"
#include "ui/layout/SidebarComponent.h"
#include "ui/layout/WindowLayout.h"
#include "ui/theme/MultiScoperLookAndFeel.h"

#include "plugin/PluginProcessor.h"
#include "rendering/GpuStatus.h"

namespace multiscoper
{

// Forward declarations
struct ColorTheme;
struct GridConfiguration;
class PaneComponent;
class PaneContainerComponent;
class StatusBarComponent;
class SourceCoordinator;
class ThemeCoordinator;
class LayoutCoordinator;
class PluginTestServer;
class OpenGLLifecycleManager;
class PluginEditorLayout;
class PerformanceMetricsController;
class GpuRenderCoordinator;
class OscillatorPanelController;
class DialogManager;
class DisplaySettingsManager;

/**
 * Adapter class to bridge SidebarComponent::Listener to MultiScoperPluginEditor
 * This avoids multiple inheritance with conflicting method signatures
 */
// SidebarListenerAdapter removed - OscillatorPanelController listens directly

/**
 * Adapter class to bridge OscillatorConfigDialog::Listener to MultiScoperPluginEditor
 */
class ConfigPopupListenerAdapter;

/**
 * Adapter class to bridge TimingEngine::Listener to MultiScoperPluginEditor
 */
class TimingEngineListenerAdapter;

/**
 * Main plugin editor component.
 * Uses coordinator classes to handle listener callbacks, reducing direct
 * coupling and improving testability.
 */
class MultiScoperPluginEditor
    : public juce::AudioProcessorEditor
    , public juce::DragAndDropContainer
    , public SidebarComponent::Listener
    , public TestIdSupport
    , private MultiScoperPluginProcessor::StateListener
    , private GlobalPreferences::Listener
    , private juce::Timer
{
public:
    /// Construct the editor, wiring all coordinators and UI subsystems.
    explicit MultiScoperPluginEditor(MultiScoperPluginProcessor& processor);
    ~MultiScoperPluginEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void parentHierarchyChanged() override;

    /// Toggle sidebar visibility (collapse/expand).
    void toggleSidebar();

    /// Handle sidebar width drag events from layout coordinator.
    void onSidebarWidthChanged(int newWidth);
    /// Handle sidebar collapsed state toggle.
    void onSidebarCollapsedStateChanged(bool collapsed);

    /// Sync timing sidebar display when timing mode changes.
    void updateTimingSidebarMode(TimingMode mode);
    /// Sync timing sidebar host-sync toggle display.
    void updateTimingSidebarHostSyncEnabled(bool enabled);
    /// Sync timing sidebar BPM display from host.
    void updateTimingSidebarHostBpm(float bpm);
    /// Force-sync all timing sidebar presenter fields from current engine
    /// state. Use after bulk engine config mutations (e.g. setConfig() from
    /// harness state reset or state-load) that bypass the listener chain so
    /// the presenter's guarded setters fire for the next user interaction.
    /// Must be called on the message thread.
    void refreshTimingSidebarFromEngine();

    /// Push the engine's display trigger (mode, edge, level) to every waveform.
    void applyDisplayTrigger();

    /// Called when oscillator config popup closes (refresh panels).
    void onConfigPopupClosed();

    /// Access the underlying processor (for adapter classes).
    MultiScoperPluginProcessor& getProcessor() { return processor_; }

    /// Apply grid visibility setting to all panes.
    void setShowGridForAllPanes(bool enabled);
    /// Apply grid configuration to all panes.
    void setGridConfigForAllPanes(const GridConfiguration& config);
    /// Apply auto-scale setting to all panes.
    void setAutoScaleForAllPanes(bool enabled);
    /// Apply gain (dB) setting to all panes.
    void setGainDbForAllPanes(float dB);
    /// Set display sample count for all panes.
    void setDisplaySamplesForAllPanes(int samples);
    /// Set display sample rate for all panes.
    void setSampleRateForAllPanes(int sampleRate);

    /// Switch between GPU (OpenGL) and software rendering.
    void setGpuRenderingEnabled(bool enabled);
    /// Whether the GPU path is really drawing (all-false in software mode).
    [[nodiscard]] GpuStatus getGpuStatus() const;
    /// GPU mode cannot draw on this machine: switch to software rendering (toggle and
    /// saved state follow) and say why in the status bar.
    void handleGpuUnavailable();
    /// Whether hovering a control shows its tooltip here (the user's Tooltips preference).
    [[nodiscard]] bool areTooltipsShown() const { return tooltipWindow_ != nullptr; }
    /// Whether the status bar shows (the user's Status Bar preference).
    [[nodiscard]] bool isStatusBarShown() const;
    /// The area panes are laid out in: left of the sidebar, above the status bar when it shows.
    [[nodiscard]] juce::Rectangle<int> getPaneArea() const;

    /// Status-bar hint shown while handleGpuUnavailable()'s fallback is in effect.
    static constexpr const char* GPU_UNAVAILABLE_HINT = "OpenGL 3.3 unavailable - using software rendering";

    /// Get pane components (test access only).
    const std::vector<std::unique_ptr<PaneComponent>>& getPaneComponents() const;
    /// Force-refresh all oscillator panels from current state.
    void refreshPanels();

    /// Get the oscillator panel controller (for test server and adapters).
    OscillatorPanelController* getOscillatorPanelController() const { return oscillatorPanelController_.get(); }

    /// Refresh sidebar oscillator list with current oscillators.
    void refreshSidebarOscillatorList(const std::vector<Oscillator>& oscillators);

private:
    void timerCallback() override;

    // A host recalled a session/preset while the editor is open
    void stateRestored() override;
    /// Show the saved display options (grid, gain, layout, theme, GPU, quality) in the sidebar.
    void syncOptionsFromState();
    /// Show the theme list and the theme in use in the sidebar dropdown.
    void syncThemeOptions();
    /// Open the sidebar at the project's saved width, collapsed if it was left collapsed.
    void syncSidebarFromState();
    /// Size the window as the project left it (a new instance: the size the user last
    /// closed one at), within the window limits.
    void syncSizeFromState();

    // Construction helpers (split to keep constructor under readability-function-size)
    void initUIComponents();
    void initManagers();
    void initControllerAndSettings();
    void initTimingEngine();

    // Coordinator callbacks
    void onSourcesChanged();
    void onSourceRemoved(const SourceId& sourceId);
    void onThemeChanged(const ColorTheme& newTheme);
    void onLayoutChanged();

    // SidebarComponent::Listener (non-oscillator events)
    void sidebarWidthChanged(int newWidth) override;
    void sidebarResizeFinished(int width) override;
    void sidebarCollapsedStateChanged(bool collapsed) override;
    void timingModeChanged(TimingMode mode) override;
    void noteIntervalChanged(NoteInterval interval) override;
    void timeIntervalChanged(float ms) override;
    void hostSyncChanged(bool enabled) override;
    void waveformModeChanged(WaveformMode mode) override;
    void bpmChanged(float bpm) override;
    void triggerEdgeChanged(TriggerEdge edge) override;
    void triggerLevelChanged(float level) override;
    void gainChanged(float dB) override;
    void showGridChanged(bool enabled) override;
    void autoScaleChanged(bool enabled) override;
    void layoutChanged(int columnCount) override;
    void themeChanged(const juce::String& themeName) override;
    void themeEditorRequested() override;
    void gpuRenderingChanged(bool enabled) override;
    void qualityPresetChanged(QualityPreset preset) override;
    void bufferDurationChanged(BufferDuration duration) override;
    void autoAdjustQualityChanged(bool enabled) override;
    void statusBarChanged(bool shown) override;
    void tooltipsChanged(bool enabled) override;

    // GlobalPreferences::Listener: the user changed a preference, maybe in another instance
    void globalPreferencesChanged() override;
    /// Show the user's interface preferences (status bar, tooltips) and their Options toggles.
    void applyInterfacePreferences();

    MultiScoperPluginProcessor& processor_;
    ServiceContext serviceContext_;
    WindowLayout windowLayout_;

    // Editor-subtree LookAndFeel — maps raw JUCE widget colour IDs to
    // theme tokens so juce::Label / juce::TextEditor / juce::ComboBox /
    // juce::PopupMenu / juce::TooltipWindow inside this editor do not leak
    // LookAndFeel_V4 defaults into dark-theme dialogs. The process-wide
    // JUCE default LookAndFeel is deliberately NOT set from here — see
    // the ctor comment for the rationale and the AlertWindow trade-off.
    MultiScoperLookAndFeel lookAndFeel_;

    // Shows tooltips while the user's Tooltips preference is on. A child of this editor,
    // as JUCE asks of plugins, so it scales with the editor and opens no native window.
    std::unique_ptr<juce::TooltipWindow> tooltipWindow_;

    // Coordinators (manage listener registrations)
    std::unique_ptr<SourceCoordinator> sourceCoordinator_;
    std::unique_ptr<ThemeCoordinator> themeCoordinator_;
    std::unique_ptr<LayoutCoordinator> layoutCoordinator_;

    // UI Components
    std::unique_ptr<juce::Viewport> viewport_;
    std::unique_ptr<PaneContainerComponent> contentComponent_;

    // Controller now manages pane components
    std::unique_ptr<OscillatorPanelController> oscillatorPanelController_;

    std::unique_ptr<StatusBarComponent> statusBar_;
    std::unique_ptr<SidebarComponent> sidebar_;

    std::unique_ptr<TimingEngineListenerAdapter> timingEngineAdapter_;

    // Dialog Manager
    std::unique_ptr<DialogManager> dialogManager_;
    std::unique_ptr<ConfigPopupListenerAdapter> configPopupAdapter_;

    // Display Settings Manager
    std::unique_ptr<DisplaySettingsManager> displaySettingsManager_;

#if MULTISCOPER_ENABLE_TEST_SERVER
    // Test server (for automated UI testing). Only compiled in when
    // MULTISCOPER_ENABLE_TEST_SERVER is defined — production plugin builds must
    // not open port 9876. The standalone test harness flips this on.
    std::unique_ptr<PluginTestServer> testServer_;
#endif

    // State
    // Metrics handled by PerformanceMetricsController

    // Render Coordinator (handles OpenGL lifecycle)
    std::unique_ptr<GpuRenderCoordinator> renderCoordinator_;

    // Layout Engine
    std::unique_ptr<PluginEditorLayout> editorLayout_;

    // Metrics Controller
    std::unique_ptr<PerformanceMetricsController> metricsController_;

    // Until syncSizeFromState() first applies the project's window size, resized() sees
    // construction-time sizes (0×0, then the minimum setResizeLimits forces) that must not
    // overwrite it.
    bool savedSizeApplied_ = false;

    static constexpr int TIMER_REFRESH_RATE_HZ = 60;
    static constexpr int TEST_SERVER_PORT = 9876;
    static constexpr int MIN_CONTENT_WIDTH = 400;
    static constexpr int MIN_CONTENT_HEIGHT = 300;
    static constexpr int MIN_PANE_HEIGHT = 200;

    // TestIdSupport
    MULTISCOPER_TESTABLE();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MultiScoperPluginEditor)
};

} // namespace multiscoper
