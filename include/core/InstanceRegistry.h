/*
    MultiScoper - Instance Registry
    Thread-safe registry for all active MultiScoper instances, enabling multi-instance coordination.
    Owned by PluginFactory and injected via IInstanceRegistry interface.
*/

#pragma once

#include "core/Mutex.h"
#include "core/interfaces/IInstanceRegistry.h"

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>

#include <atomic>
#include <functional>
#include <memory>
#include <unordered_map>

namespace multiscoper
{

/**
 * Registry for all active MultiScoper plugin instances.
 * Provides source discovery and deduplication for multi-instance coordination.
 *
 * Thread safety: All public methods are thread-safe.
 *
 * Implements IInstanceRegistry interface for dependency injection.
 * Owned by PluginFactory - do not create directly except in tests.
 */
class InstanceRegistry : public IInstanceRegistry
{
public:
    /// Create an empty instance registry.
    InstanceRegistry();
    ~InstanceRegistry() override;
    /**
     * Register a new plugin instance as a signal source.
     * Returns the assigned SourceId (may be existing if deduplication applies).
     *
     * @param trackIdentifier DAW-provided track identifier for deduplication
     * @param captureBuffer The capture buffer for this instance
     * @param name User-friendly name for the source
     * @param channelCount Number of audio channels
     * @param sampleRate Current sample rate
     */
    [[nodiscard]] SourceId registerInstance(const juce::String& trackIdentifier,
                                            std::shared_ptr<IAudioBuffer> captureBuffer,
                                            const juce::String& name = "Track", int channelCount = 2,
                                            double sampleRate = 44100.0,
                                            std::shared_ptr<AnalysisEngine> analysisEngine = nullptr) override;

    /**
     * Unregister a plugin instance.
     * If another instance exists for the same track, it becomes the primary source.
     */
    void unregisterInstance(const SourceId& sourceId) override;

    /**
     * Get all available sources
     */
    [[nodiscard]] std::vector<SourceInfo> getAllSources() const override;

    /**
     * Get a specific source by ID
     */
    [[nodiscard]] std::optional<SourceInfo> getSource(const SourceId& sourceId) const override;

    /**
     * Get the capture buffer for a source
     */
    [[nodiscard]] std::shared_ptr<IAudioBuffer> getCaptureBuffer(const SourceId& sourceId) const override;

    /**
     * Update source metadata (name, sample rate, etc.)
     */
    void updateSource(const SourceId& sourceId, const juce::String& name, int channelCount, double sampleRate) override;

    /**
     * Shutdown the registry, clearing all sources and listeners.
     * Call during plugin/application teardown.
     */
    void shutdown();

    /**
     * Get the number of registered sources
     */
    [[nodiscard]] size_t getSourceCount() const override;

    /**
     * Add a listener for registry changes
     */
    void addListener(InstanceRegistryListener* listener) override;

    /**
     * Remove a listener
     */
    void removeListener(InstanceRegistryListener* listener) override;

    /**
     * Dispatcher function type for asynchronous notification handling.
     */
    using Dispatcher = std::function<void(std::function<void()>)>;

    /**
     * Set the dispatcher used for listener notifications.
     * Default uses juce::MessageManager::callAsync.
     * Use this to inject synchronous dispatching for unit tests.
     */
    void setDispatcher(Dispatcher dispatcher);

    // Prevent copying
    InstanceRegistry(const InstanceRegistry&) = delete;
    InstanceRegistry& operator=(const InstanceRegistry&) = delete;

private:
    struct RegisterOutcome
    {
        enum class Kind
        {
            Added,
            Updated,
            Rejected,
        };
        SourceId sourceId = SourceId::invalid();
        Kind kind = Kind::Rejected;
    };

    RegisterOutcome resolveOrInsertLocked(const juce::String& effectiveTrackId,
                                          const std::shared_ptr<IAudioBuffer>& captureBuffer, const juce::String& name,
                                          int validChannelCount, double validSampleRate,
                                          const std::shared_ptr<AnalysisEngine>& analysisEngine)
        MULTISCOPER_REQUIRES(mutex_);

    SourceId tryReuseExistingSource(const juce::String& trackIdentifier, std::shared_ptr<IAudioBuffer> captureBuffer,
                                    const juce::String& name, int channelCount, double sampleRate,
                                    std::shared_ptr<AnalysisEngine> analysisEngine) MULTISCOPER_REQUIRES(mutex_);
    SourceId insertNewSource(const juce::String& effectiveTrackId, std::shared_ptr<IAudioBuffer> captureBuffer,
                             const juce::String& name, int channelCount, double sampleRate,
                             std::shared_ptr<AnalysisEngine> analysisEngine) MULTISCOPER_REQUIRES(mutex_);
    void notifySourceAdded(const SourceId& sourceId);
    void notifySourceRemoved(const SourceId& sourceId);
    void notifySourceUpdated(const SourceId& sourceId);
    void dispatchNotification(const char* eventName, const SourceId& sourceId,
                              void (InstanceRegistryListener::*callback)(const SourceId&));

    mutable multiscoper::SharedMutex mutex_;
    std::unordered_map<SourceId, SourceInfo, SourceIdHash> sources_ MULTISCOPER_GUARDED_BY(mutex_);
    std::unordered_map<juce::String, SourceId> trackToSourceMap_ MULTISCOPER_GUARDED_BY(mutex_); // Deduplication map

    // Dispatcher for notifications. Guarded by dispatcherMutex_ because setDispatcher
    // may run concurrently with dispatchNotification — the former is typically
    // called during test setup on the message thread, the latter is triggered
    // by registerInstance/unregisterInstance which may run on audio or worker
    // threads in production. Without synchronization, assigning std::function
    // while another thread is copying it is a data race (std::function has no
    // thread-safe copy guarantee).
    mutable multiscoper::Mutex dispatcherMutex_;
    Dispatcher dispatcher_ MULTISCOPER_GUARDED_BY(dispatcherMutex_);

    // Using JUCE ListenerList for safe listener management
    // ListenerList handles removal during iteration and prevents dangling pointer issues
    juce::ListenerList<InstanceRegistryListener> listeners_;

    // Shutdown flag to prevent async notifications from accessing destroyed object
    std::atomic<bool> shuttingDown_{false};

    JUCE_DECLARE_WEAK_REFERENCEABLE(InstanceRegistry)
};

} // namespace multiscoper
