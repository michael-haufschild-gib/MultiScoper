/*
    MultiScoper - Plugin Processor Header
    Main audio plugin processor
*/

#pragma once

#include "core/DecimatingCaptureBuffer.h"
#include "core/InstanceRegistry.h"
#include "core/MemoryBudgetManager.h"
#include "core/MultiScoperState.h"
#include "core/SharedCaptureBuffer.h"
#include "core/dsp/TimingEngine.h"
#include "core/interfaces/IAudioDataProvider.h"
#include "core/interfaces/IInstanceRegistry.h"
#include "ui/controllers/FramePacer.h"
#include "ui/theme/IThemeService.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <vector>

namespace multiscoper
{

class ShaderRegistry;
class PresetManager;
class GlobalPreferences;

/**
 * Aggregates the injected dependencies for MultiScoperPluginProcessor construction.
 */
struct PluginProcessorConfig
{
    IInstanceRegistry& instanceRegistry;
    IThemeService& themeService;
    ShaderRegistry& shaderRegistry;
    PresetManager& presetManager;
    MemoryBudgetManager& memoryBudgetManager;
    GlobalPreferences& globalPreferences;
    FramePacer& framePacer; // One per process: every instance paints on the same message thread
};

class MultiScoperPluginProcessor
    : public juce::AudioProcessor
    , public IAudioDataProvider
    , public juce::ValueTree::Listener
{
public:
    /// Construct with aggregated dependency config.
    explicit MultiScoperPluginProcessor(const PluginProcessorConfig& config);

    ~MultiScoperPluginProcessor() override;

    /// Told (message thread) after setStateInformation applied a saved session, so an
    /// open editor can show it — hosts recall sessions and presets with the UI open.
    class StateListener
    {
    public:
        virtual ~StateListener() = default;
        virtual void stateRestored() = 0;
    };
    /// Register a listener for state restores (message thread).
    void addStateListener(StateListener* listener) { stateListeners_.add(listener); }
    /// Unregister a state-restore listener (message thread).
    void removeStateListener(StateListener* listener) { stateListeners_.remove(listener); }

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    // The double-precision overload stays visible (GCC's -Woverloaded-virtual).
    using juce::AudioProcessor::processBlock;
    void processBlock(juce::AudioBuffer<float>& /*buffer*/, juce::MidiBuffer& /*midiMessages*/) override;
    /// Handle DAW track property updates (name, colour).
    void updateTrackProperties(const TrackProperties& properties) override;

    bool hasEditor() const override;

    [[nodiscard]] const juce::String getName() const override;

    [[nodiscard]] bool acceptsMidi() const override;
    [[nodiscard]] bool producesMidi() const override;
    [[nodiscard]] bool isMidiEffect() const override;
    [[nodiscard]] double getTailLengthSeconds() const override;

    [[nodiscard]] int getNumPrograms() override;
    [[nodiscard]] int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    [[nodiscard]] const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    /// Get the capture buffer for this instance's audio data.
    [[nodiscard]] std::shared_ptr<SharedCaptureBuffer> getCaptureBuffer() const;

    /// Get the instance registry for source discovery.
    IInstanceRegistry& getInstanceRegistry();
    /// Get the theme service for UI theming.
    IThemeService& getThemeService();
    /// Get the shader registry for GPU waveform shaders.
    ShaderRegistry& getShaderRegistry();
    /// Get the visual preset manager.
    PresetManager& getPresetManager();
    /// Get the user's preferences, shared by every instance.
    GlobalPreferences& getGlobalPreferences() { return globalPreferences_; }
    /// The process's software frame pacer, shared by every instance's editor.
    FramePacer& getFramePacer() { return framePacer_; }

    // IAudioDataProvider interface
    /// Get the capture buffer for the given source (local or from registry).
    std::shared_ptr<IAudioBuffer> getBuffer(const SourceId& sourceId) override;
    /// Get the mutable plugin state tree.
    MultiScoperState& getState() override;
    float getCpuUsage() const override { return cpuUsage_.load(std::memory_order_relaxed); }
    double getSampleRate() const override { return currentSampleRate_.load(std::memory_order_relaxed); }
    int getCaptureRate() const override;
    /// Get the timing engine for host-sync and trigger configuration.
    [[nodiscard]] TimingEngine& getTimingEngine() override;
    /// Get the source ID assigned to this plugin instance.
    [[nodiscard]] SourceId getSourceId() const override;

    // ValueTree::Listener overrides
    void valueTreePropertyChanged(juce::ValueTree& tree, const juce::Identifier& property) override;
    void valueTreeChildAdded(juce::ValueTree& /*parentTree*/, juce::ValueTree& /*child*/) override {}
    void valueTreeChildRemoved(juce::ValueTree& /*parentTree*/, juce::ValueTree& /*child*/, int /*index*/) override {}
    void valueTreeChildOrderChanged(juce::ValueTree& /*parentTree*/, int /*oldIndex*/, int /*newIndex*/) override {}
    void valueTreeParentChanged(juce::ValueTree& /*tree*/) override {}

private:
    juce::ListenerList<StateListener> stateListeners_;

    /// Hosts create editors through AudioProcessor::createEditorAndMakeActive(),
    /// which records the active editor; calling this directly would bypass that.
    juce::AudioProcessorEditor* createEditor() override;

    void deferRegistration(double sampleRate);
    void updateCpuUsage(int64_t startTicks, int numSamples);

    /**
     * Apply a persisted trackIdentifier that arrived via setStateInformation
     * after registration may already have happened under the provisional
     * ctor-generated UUID. Unregisters any prior registration and re-registers
     * under the persisted identity so cross-instance oscillator bindings
     * resolve to the stable SourceId.
     *
     * No-op when newTrackIdentifier is empty (legacy v2 state), when it equals
     * the current trackIdentifier_, or when prepareToPlay has not yet run
     * (sourceId_ still invalid — the eventual deferRegistration will pick up
     * the new value).
     */
    void reRegisterUnderPersistedTrackIdentifier(const juce::String& newTrackIdentifier);

    /// Apply a saved state (XML from setStateInformation): oscillators and layout,
    /// identity, timing and capture quality, then tell state listeners. Message
    /// thread only (parsing allocates; state_ is not thread-safe).
    void restoreState(const juce::String& xml);

    IInstanceRegistry& instanceRegistry_;      // Injected dependency
    IThemeService& themeService_;              // Injected dependency
    ShaderRegistry& shaderRegistry_;           // Injected dependency
    PresetManager& presetManager_;             // Injected dependency
    MemoryBudgetManager& memoryBudgetManager_; // Injected dependency
    GlobalPreferences& globalPreferences_;     // Injected dependency
    FramePacer& framePacer_;                   // Injected dependency

    // Capture buffer
    std::shared_ptr<DecimatingCaptureBuffer> captureBuffer_;
    std::shared_ptr<AnalysisEngine> analysisEngine_;

    // Unique identifier for this instance
    juce::String trackIdentifier_;
    juce::String sourceDisplayName_{"MultiScoper Track"};
    SourceId sourceId_;

    MultiScoperState state_;
    TimingEngine timingEngine_;

    std::atomic<double> currentSampleRate_{44100.0};
    std::atomic<int> currentBlockSize_{512};

    // CPU usage tracking
    std::atomic<float> cpuUsage_{0.0f};

    // Pre-calculated conversion factor for CPU timing (real-time safe)
    double ticksToSecondsScale_{0.0};

    // Immutable-snapshot state serialization for real-time safe getStateInformation().
    //
    // Message thread publishes new state as a shared_ptr<const vector<char>> under
    // stateLock_. Non-message threads read the snapshot via non-blocking tryLock;
    // if contended, the save is skipped (DAW will retry).
    // The pointed-to data is immutable (const vector) — no concurrent modification
    // is possible once published.
    std::shared_ptr<const std::vector<char>> publishedState_; // Protected by stateLock_
    mutable juce::SpinLock stateLock_;

    // Helper to update cached state (call from message thread only)
    void updateCachedState();

    // Thread-safe cache of capture quality config
    // Prevents race conditions when prepareToPlay reads state while UI modifies it
    CaptureQualityConfig cachedCaptureConfig_;
    mutable juce::SpinLock captureConfigLock_;

    // Helper to thread-safely get current capture config
    CaptureQualityConfig getCaptureQualityConfig() const;

    // Helper to thread-safely set current capture config
    void setCaptureQualityConfig(const CaptureQualityConfig& config);

    JUCE_DECLARE_WEAK_REFERENCEABLE(MultiScoperPluginProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MultiScoperPluginProcessor)
};

} // namespace multiscoper
