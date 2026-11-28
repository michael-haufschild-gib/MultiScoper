/*
    MultiScoper - Waveform Stack
    Manages multiple waveform components within a pane body
*/

#pragma once

#include "core/Oscillator.h"
#include "core/dsp/TimingConfig.h"
#include "ui/components/TestId.h"
#include "ui/panels/WaveformComponent.h"
#include "ui/theme/IThemeService.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <vector>

namespace multiscoper
{

// Forward declarations
class IAudioDataProvider;
class ShaderRegistry;
class IAudioBuffer;

/**
 * Manages a stack of waveform components.
 *
 * Responsibilities:
 * - Owns and manages WaveformComponent instances
 * - Lays the waveforms out stacked vertically, one strip per oscillator
 * - Propagates display settings to all waveforms
 * - Handles oscillator add/remove/update operations
 *
 * Extracted from PaneComponent for better separation of concerns.
 */
class WaveformStack
    : public juce::Component
    , public TestIdSupport
{
public:
    /// Construct a waveform stack that renders oscillator entries using the given providers.
    WaveformStack(IAudioDataProvider& dataProvider, IThemeService& themeService, ShaderRegistry& shaderRegistry,
                  FramePacer& framePacer);
    ~WaveformStack() override = default;

    // Component overrides
    void resized() override;

    // Oscillator management
    void addOscillator(const Oscillator& oscillator);
    void removeOscillator(const OscillatorId& oscillatorId);
    void clearOscillators();

    // Update oscillator properties
    void updateOscillatorSource(const OscillatorId& oscillatorId, const SourceId& newSourceId);
    void updateOscillator(const OscillatorId& oscillatorId, ProcessingMode mode, bool visible);
    void updateOscillatorName(const OscillatorId& oscillatorId, const juce::String& name);
    void updateOscillatorColor(const OscillatorId& oscillatorId, juce::Colour color);
    void updateOscillatorFull(const Oscillator& oscillator);

    // Get oscillator count
    size_t getOscillatorCount() const { return entries_.size(); }

    // Display settings - apply to all waveforms
    void setShowGrid(bool enabled);
    void setGridConfig(const GridConfiguration& config);
    void setAutoScale(bool enabled);
    /// Freeze every trace on a still copy of its source's history (one copy per source),
    /// keeping the frame on screen, or return them all to live audio.
    void setHoldDisplay(bool enabled);
    [[nodiscard]] bool isHeld() const { return held_; }

    /// A held stack's frozen view: one still copy per live source, and how far back the
    /// view ends. Keyed by the source's owner (not its address), so a copy is never
    /// mistaken for a newer buffer that happens to reuse a freed one's memory.
    struct HeldHistory
    {
        using Copies = std::map<std::weak_ptr<IAudioBuffer>, std::shared_ptr<FrozenCaptureBuffer>, std::owner_less<>>;
        Copies copies;
        double offsetSeconds = 0.0;
    };
    /// This stack's frozen view, for a replacement stack to take over; nothing while live.
    [[nodiscard]] std::optional<HeldHistory> getHeldHistory() const;
    /// Hold on the given copies at the given offset: every trace whose source has a copy
    /// shows it, and a source without one is frozen now. A rebuilt pane uses this to keep
    /// showing the moment its predecessor froze.
    void holdWith(HeldHistory history);
    /// While held: how far before the moment of freezing the view ends, in seconds,
    /// clamped so every trace keeps a full display window of history. Ignored while live.
    void setHistoryOffsetSeconds(double secondsBack);
    [[nodiscard]] double getHistoryOffsetSeconds() const { return historyOffsetSeconds_; }
    /// Largest offset setHistoryOffsetSeconds accepts; 0 while live.
    [[nodiscard]] double getMaxHistoryOffsetSeconds() const;
    /// History the frozen copies hold, in seconds (the shortest of them); 0 while live.
    [[nodiscard]] double getFrozenHistorySeconds() const;
    /// Length of one display window, in seconds (0 before any audio has been frozen).
    [[nodiscard]] double getWindowSeconds() const;
    void setGainDb(float dB);
    void setDisplaySamples(int samples);
    /// Edge trigger for every waveform, including ones added later.
    void setTrigger(const DisplayTriggerSettings& settings);
    /// Request all child waveforms to restart rendering from the given DAW timeline position.
    void requestRestartAtTimestamp(int64_t timelineSampleTimestamp);

    // Highlight a specific oscillator
    void highlightOscillator(const OscillatorId& oscillatorId);

    // Test access
    WaveformComponent* getWaveformAt(size_t index) const
    {
        return (index < entries_.size()) ? entries_[index].waveform.get() : nullptr;
    }
    const Oscillator* getOscillatorAt(size_t index) const
    {
        return (index < entries_.size()) ? &entries_[index].oscillator : nullptr;
    }

    /// A shown waveform and the oscillator it draws.
    struct VisibleTrace
    {
        WaveformComponent* waveform = nullptr;
        const Oscillator* oscillator = nullptr;
    };
    /// The shown waveform under a point in this stack's coordinates, or nothing. The
    /// pointers are valid until the stack's oscillators change.
    [[nodiscard]] std::optional<VisibleTrace> visibleTraceAt(juce::Point<int> point) const;

private:
    void updateLayout();
    /// While held: give every trace the copy of its live source, freezing a source new to
    /// the stack, drop copies no trace shows any more, and re-apply the view offset.
    void freezeTraces();
    static void configureWaveformFromOscillator(WaveformComponent& waveform, const Oscillator& oscillator);

    IAudioDataProvider& dataProvider_;
    IThemeService& themeService_;
    ShaderRegistry& shaderRegistry_;
    FramePacer& framePacer_;

    struct OscillatorEntry
    {
        Oscillator oscillator;
        std::unique_ptr<WaveformComponent> waveform;
    };

    std::vector<OscillatorEntry> entries_;
    DisplayTriggerSettings trigger_;
    int displaySamples_ = 0;

    bool held_ = false;
    double historyOffsetSeconds_ = 0.0;
    HeldHistory::Copies frozenCopies_; // one per shown source while held

    // TestIdSupport
    MULTISCOPER_TESTABLE();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WaveformStack)
};

} // namespace multiscoper
