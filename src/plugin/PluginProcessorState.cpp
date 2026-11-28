/*
    MultiScoper - Plugin Processor State Serialization
    getStateInformation, setStateInformation, and updateCachedState
*/

#include "core/MultiScoperLog.h"

#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"

namespace multiscoper
{

void MultiScoperPluginProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    // CRITICAL: Some DAWs (Pro Tools, Reaper) may call this from audio thread
    // during save operations. We must not allocate memory in that case.
    if (!juce::MessageManager::getInstance()->isThisTheMessageThread())
    {
        // Non-message-thread path: grab latest published state via non-blocking tryLock.
        // If the lock is contended (updateCachedState running), skip — DAW will retry.
        // NOTE: Cannot log here — audio thread.
        const juce::SpinLock::ScopedTryLockType tryLock(stateLock_);
        if (tryLock.isLocked())
        {
            auto const state = publishedState_;
            if (state && !state->empty())
                destData.replaceAll(state->data(), state->size());
        }
        return;
    }

    MULTISCOPER_LOG(PLUGIN, "getStateInformation: serializing on message thread");
    // Message thread path: perform full serialization then read the result.
    updateCachedState();

    std::shared_ptr<const std::vector<char>> state;
    {
        const juce::SpinLock::ScopedLockType lock(stateLock_);
        state = publishedState_;
    }
    if (state && !state->empty())
        destData.replaceAll(state->data(), state->size());
}

void MultiScoperPluginProcessor::updateCachedState()
{
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());

    // Persist the current trackIdentifier so cross-instance oscillator bindings
    // can resolve after DAW save/reload. See PluginProcessor.cpp::ctor and
    // reRegisterUnderPersistedTrackIdentifier.
    state_.setTrackIdentifier(trackIdentifier_);

    // Sync timing engine state to MultiScoperState before saving
    auto const timingState = timingEngine_.toValueTree();
    auto& stateTree = state_.getState();

    // Remove existing Timing node if present
    auto const existingTiming = stateTree.getChildWithName(StateIds::Timing);
    if (existingTiming.isValid())
        stateTree.removeChild(existingTiming, nullptr);

    // Add current timing state
    stateTree.appendChild(timingState, nullptr);

    auto const xmlString = state_.toXmlString();

    // Convert to UTF-8 bytes on message thread. The resulting vector is
    // wrapped in a const shared_ptr so the data is immutable once published.
    const char* utf8Ptr = xmlString.toRawUTF8();
    auto const utf8Size = xmlString.getNumBytesAsUTF8();

    auto newState = std::make_shared<const std::vector<char>>(utf8Ptr, utf8Ptr + utf8Size);
    {
        const juce::SpinLock::ScopedLockType lock(stateLock_);
        publishedState_ = std::move(newState);
    }
}

void MultiScoperPluginProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    // Defer to message thread: fromXmlString allocates, state_ isn't thread-safe.
    // WeakReference handles processor destruction before callback runs.
    auto doRestoreState = [weakThis = juce::WeakReference<MultiScoperPluginProcessor>(this),
                           xml = juce::String::createStringFromData(data, sizeInBytes)] {
        if (auto* processor = weakThis.get())
            processor->restoreState(xml);
    };

    if (juce::MessageManager::getInstance()->isThisTheMessageThread())
        doRestoreState();
    else
        juce::MessageManager::callAsync(std::move(doRestoreState));
}

void MultiScoperPluginProcessor::restoreState(const juce::String& xml)
{
    MULTISCOPER_LOG(PLUGIN, "setStateInformation: restoring state (" << xml.length() << " chars)");
    if (!state_.fromXmlString(xml))
    {
        MULTISCOPER_LOG(PLUGIN, "setStateInformation: FAILED to parse state XML (" << xml.length() << " chars)");
        return;
    }

    // Restore persisted trackIdentifier before any source-binding work so
    // the instance re-registers (or will register on prepareToPlay) under
    // its stable identity, letting oscillators with persisted sourceIds
    // resolve to the same sources across DAW save/reload.
    reRegisterUnderPersistedTrackIdentifier(state_.getTrackIdentifier());

    // Apply restored timing state. When the persisted state omits Timing
    // entirely we must reset to defaults explicitly — fromValueTree on
    // an invalid tree only clears runtime latches, so relying on it would
    // keep stale config from the pre-load session.
    auto const timingTree = state_.getState().getChildWithName(StateIds::Timing);
    timingEngine_.fromValueTree(timingTree.isValid() ? timingTree : juce::ValueTree(StateIds::Timing));

    // Apply the restored capture quality. Before the first prepareToPlay the
    // rate is a placeholder: prepareToPlay registers with this config instead.
    auto const captureConfig = state_.getCaptureQualityConfig();
    setCaptureQualityConfig(captureConfig);
    if (memoryBudgetManager_.isBufferRegistered(trackIdentifier_))
    {
        auto const sampleRate = static_cast<int>(currentSampleRate_.load(std::memory_order_relaxed));
        memoryBudgetManager_.setGlobalConfig(captureConfig, sampleRate);
        captureBuffer_->configure(captureConfig, sampleRate);
    }

    // Update cached state for real-time safe getStateInformation()
    updateCachedState();

    stateListeners_.call([](StateListener& l) { l.stateRestored(); });

    MULTISCOPER_LOG(PLUGIN,
                    "setStateInformation: restored successfully, " << state_.getOscillatorCount() << " oscillators");
}

} // namespace multiscoper
