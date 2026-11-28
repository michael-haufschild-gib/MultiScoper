/*
    MultiScoper - Decimating Capture Buffer
    Capture buffer with configurable sample rate decimation and anti-aliasing
    Reduces memory usage while maintaining visual fidelity for waveform display
*/

#pragma once

#include "core/SharedCaptureBuffer.h"
#include "core/dsp/CaptureQualityConfig.h"
#include "core/interfaces/IAudioBuffer.h"

#include <juce_dsp/juce_dsp.h>

#include <array>
#include <atomic>
#include <memory>
#include <optional>
#include <vector>

namespace multiscoper
{

/**
 * Anti-aliasing lowpass filter for decimation
 * A Kaiser-window lowpass (JUCE FilterDesign) run as a decimating FIR: every input enters the
 * delay line, and only the samples the decimator keeps are computed
 *
 * Design principles:
 * - Linear phase, even order (a whole-sample delay; critical for accurate waveform display)
 * - Unity gain at DC: the taps are normalised, so a level reads what it is
 * - -60dB stopband from the output Nyquist (nothing aliases into the display)
 * - Kaiser window provides best control over stopband/transition tradeoff
 */
class DecimationFilter
{
public:
    // -60dB stopband ensures aliased frequencies are inaudible and invisible
    static constexpr float STOPBAND_ATTENUATION_DB = -60.0f;

    // Half the transition band as a fraction of the output Nyquist: at 0.1 the pass band
    // ends at 0.8 and the stop band starts at 1.0. Narrower = more taps.
    static constexpr double TRANSITION_WIDTH_RATIO = 0.1;

    /// Create a default decimation filter with no decimation (ratio = 1).
    DecimationFilter();

    /**
     * Configure filter for given decimation parameters: a Kaiser-window lowpass
     * (JUCE FilterDesign window method, even order), normalised to unity DC gain
     *
     * @param decimationRatio The decimation factor (2 = half rate, 4 = quarter rate, etc.)
     * @param sourceRate Source sample rate in Hz
     */
    void configure(int decimationRatio, double sourceRate);

    /// Feed one input sample into the delay line. Computes nothing: a decimator asks for
    /// output() only at the samples it keeps, so filtering costs 1/ratio of running the
    /// filter at the input rate.
    void push(float sample);

    /// The filtered value at the newest pushed sample.
    [[nodiscard]] float output() const;

    /// push() then output(): one filtered sample per input.
    float processSample(float sample);

    /**
     * Reset filter state (call when audio stream restarts)
     */
    void reset();

    /**
     * Get current decimation ratio
     */
    [[nodiscard]] int getDecimationRatio() const { return decimationRatio_; }

    /**
     * Check if decimation is needed (ratio > 1)
     */
    [[nodiscard]] bool isActive() const { return decimationRatio_ > 1; }

    /**
     * Get filter order (number of taps - 1)
     */
    [[nodiscard]] size_t getFilterOrder() const;

    /**
     * Get memory usage in bytes
     */
    [[nodiscard]] size_t getMemoryUsageBytes() const;

private:
    int decimationRatio_ = 1;
    std::vector<float> taps_{1.0f}; // Impulse response; a single unit tap passes the input through
    /// Delay line held twice over, so the newest taps_.size() inputs are always contiguous:
    /// history_[newest_ + k] is the input k samples ago.
    std::vector<float> history_ = std::vector<float>(2, 0.0f);
    size_t newest_ = 0;
};

/**
 * Capture buffer with built-in decimation for memory efficiency
 *
 * Wraps SharedCaptureBuffer and adds:
 * - Configurable decimation (reduce sample rate for storage)
 * - Anti-aliasing filter (prevent aliasing artifacts)
 * - Dynamic buffer resizing based on quality settings
 * - Memory usage tracking for dashboard display
 *
 * Thread safety:
 * - write() safe from audio thread (lock-free seqlock — no CAS or spinlock)
 * - read() safe from UI/render threads (brief blocking lock — NOT audio thread)
 */
class DecimatingCaptureBuffer : public IAudioBuffer
{
public:
    /**
     * Create a decimating capture buffer with default settings
     */
    DecimatingCaptureBuffer();

    /**
     * Create a decimating capture buffer with specific quality config
     * @param config Quality configuration (preset, duration, budget)
     * @param sourceRate Source audio sample rate
     */
    DecimatingCaptureBuffer(const CaptureQualityConfig& config, int sourceRate);

    ~DecimatingCaptureBuffer() override = default;

    // Non-copyable, non-movable
    DecimatingCaptureBuffer(const DecimatingCaptureBuffer&) = delete;
    DecimatingCaptureBuffer& operator=(const DecimatingCaptureBuffer&) = delete;
    DecimatingCaptureBuffer(DecimatingCaptureBuffer&&) = delete;
    DecimatingCaptureBuffer& operator=(DecimatingCaptureBuffer&&) = delete;

    //==========================================================================
    // Configuration
    //==========================================================================

    /**
     * Configure the buffer for a specific quality and source rate.
     * Reallocates (and so starts empty) only when the capture layout changes:
     * source rate, decimation, capture rate or capacity. A configure that
     * keeps the layout keeps the captured audio. Message thread only.
     * @param config Quality configuration
     * @param sourceRate Source audio sample rate in Hz
     */
    void configure(const CaptureQualityConfig& config, int sourceRate);

    /**
     * Update the quality preset only; reallocates only when the layout changes,
     * as configure() does.
     * @param preset New quality preset
     * @param sourceRate Source audio sample rate
     */
    void setQualityPreset(QualityPreset preset, int sourceRate);

    /**
     * Get current configuration
     */
    [[nodiscard]] const CaptureQualityConfig& getConfig() const { return config_; }

    /**
     * Get current source sample rate
     */
    [[nodiscard]] int getSourceRate() const { return sourceRate_.load(std::memory_order_relaxed); }

    /**
     * Get effective capture rate (after decimation)
     */
    [[nodiscard]] int getCaptureRate() const { return captureRate_.load(std::memory_order_relaxed); }

    /**
     * Get current decimation ratio
     */
    [[nodiscard]] int getDecimationRatio() const { return decimationRatio_.load(std::memory_order_relaxed); }

    //==========================================================================
    // Write Interface (Audio Thread)
    //==========================================================================

    /**
     * Write audio samples with decimation
     * Safe to call from audio thread (lock-free seqlock read)
     *
     * @param buffer Audio buffer containing samples
     * @param metadata Frame metadata
     */
    void write(const juce::AudioBuffer<float>& buffer, const CaptureFrameMetadata& metadata);

    /**
     * Write raw sample data with decimation
     * Safe to call from audio thread (lock-free seqlock read)
     *
     * @param samples Channel pointers to sample data
     * @param numSamples Number of samples per channel
     * @param numChannels Number of channels
     * @param metadata Frame metadata
     */
    void write(const float* const* samples, int numSamples, int numChannels, const CaptureFrameMetadata& metadata);

    //==========================================================================
    // Read Interface (UI/Render Thread — NOT audio thread)
    // Uses a brief blocking SpinLock to snapshot the buffer pointer.
    // Safe for render and message threads; do NOT call from audio thread.
    //==========================================================================

    /**
     * Blocking read (UI/message thread only — NOT real-time safe).
     * @param output Buffer to write samples into
     * @param numSamples Number of samples to read (at capture rate)
     * @param channel Channel index
     * @return Actual number of samples read
     */
    [[nodiscard]] int readBlocking(float* output, int numSamples, int channel = 0) const override;

    /**
     * Blocking read into span (UI/message thread only).
     */
    [[nodiscard]] int readBlocking(std::span<float> output, int channel = 0) const;

    /**
     * Blocking multi-channel read (UI/message thread only).
     */
    [[nodiscard]] int readBlocking(juce::AudioBuffer<float>& output, int numSamples) const override;

    /**
     * Real-time-safe single-pass snapshot read. Returns std::nullopt on torn read
     * or when the underlying buffer is being swapped.
     */
    [[nodiscard]] std::optional<int> readSnapshot(float* output, int numSamples, int channel = 0) const override;

    /**
     * Real-time-safe snapshot read into a span. Returns std::nullopt on torn read.
     */
    [[nodiscard]] std::optional<int> readSnapshot(std::span<float> output, int channel = 0) const;

    /**
     * Real-time-safe multi-channel snapshot read. Returns std::nullopt on torn read.
     */
    [[nodiscard]] std::optional<int> readSnapshot(juce::AudioBuffer<float>& output, int numSamples) const override;

    /**
     * Get the latest metadata
     */
    [[nodiscard]] CaptureFrameMetadata getLatestMetadata() const override;

    /**
     * Get buffer capacity in samples (at capture rate)
     */
    [[nodiscard]] size_t getCapacity() const override;

    /**
     * Get available samples (at capture rate)
     */
    [[nodiscard]] size_t getAvailableSamples() const override;

    /**
     * Get peak level for metering
     */
    [[nodiscard]] float getPeakLevel(int channel, int numSamples = 1024) const override;

    /**
     * Get RMS level for metering
     */
    [[nodiscard]] float getRMSLevel(int channel, int numSamples = 1024) const override;

    //==========================================================================
    // Memory Management
    //==========================================================================

    /**
     * Get current memory usage in bytes
     * Includes internal buffer and filter state
     */
    [[nodiscard]] size_t getMemoryUsageBytes() const;

    /**
     * Get memory usage as a formatted string (e.g., "1.2 MB")
     */
    [[nodiscard]] juce::String getMemoryUsageString() const;

    /**
     * Clear all buffer contents
     */
    void clear();

    //==========================================================================
    // Direct Buffer Access (for compatibility)
    //==========================================================================

    /**
     * Get the underlying capture buffer
     * Use with caution - bypasses decimation for reads
     */
    [[nodiscard]] std::shared_ptr<SharedCaptureBuffer> getInternalBuffer() const;

private:
    // Thread-safe processing context
    // Encapsulates all state required for the audio thread write operation
    struct ProcessingContext
    {
        std::array<DecimationFilter, SharedCaptureBuffer::MAX_CHANNELS> filters;
        std::array<int, SharedCaptureBuffer::MAX_CHANNELS> decimationCounters{};
        std::vector<float> scratchBuffer;
        size_t filterMemoryBytes = 0;
    };

    // Snapshot of rate atomics taken under lock in write(), passed to processing methods
    struct RateSnapshot
    {
        int decimationRatio;
        int captureRate;
        int sourceRate;
    };

    /// What reconfigure() does with captured audio when the layout it computes is
    /// the one already in use.
    enum class Contents
    {
        KeepIfLayoutUnchanged,
        Discard
    };

    void reconfigure(int sourceRate, Contents contents);
    /// Waits, bounded by kGracePeriodLimitMs, until no raw-pointer access is in flight.
    [[nodiscard]] bool waitForRawAccesses() const;

    /// Counts an access through the published raw pointers (write(), snapshot
    /// reads) as in flight for its whole duration: see rawAccessesInFlight_.
    class RawAccessScope
    {
    public:
        /// Counts the access in owner's rawAccessesInFlight_ until destruction.
        explicit RawAccessScope(const DecimatingCaptureBuffer& owner) noexcept;
        ~RawAccessScope();

        RawAccessScope(const RawAccessScope&) = delete;
        RawAccessScope& operator=(const RawAccessScope&) = delete;
        RawAccessScope(RawAccessScope&&) = delete;
        RawAccessScope& operator=(RawAccessScope&&) = delete;

    private:
        std::atomic<int>* count_;
    };
    void processAndWriteDecimated(SharedCaptureBuffer& buf, ProcessingContext& ctx, const float* const* samples,
                                  int numSamples, int numChannels, const CaptureFrameMetadata& metadata,
                                  const RateSnapshot& rates);
    static int decimateChannel(const float* src, float* dest, DecimationFilter& filter, int& counter, int numSamples,
                               int decRatio);
    [[nodiscard]] static std::shared_ptr<ProcessingContext> createProcessingContext(int srcRate, int decRatio);

    // Configuration — config_ is message-thread-only (protected by jassert).
    // sourceRate_, captureRate_, decimationRatio_ are written on message thread
    // and read on audio thread, so they use relaxed atomics for data-race freedom.
    CaptureQualityConfig config_;
    std::atomic<int> sourceRate_{44100};
    std::atomic<int> captureRate_{CaptureRate::STANDARD};
    std::atomic<int> decimationRatio_{1};

    // Lock-free seqlock for the audio thread write() path.
    // configSeq_ is odd while reconfigure() is updating, even otherwise.
    // publishedBuffer_/publishedContext_ are raw pointers to the objects owned
    // by buffer_/context_; grace-period reclamation (below) keeps a replaced
    // pair alive until no write can still be using it.
    std::atomic<uint32_t> configSeq_{0};
    std::atomic<SharedCaptureBuffer*> publishedBuffer_{nullptr};
    std::atomic<ProcessingContext*> publishedContext_{nullptr};

    // Shared ownership storage — still protected by bufferSwapLock_ for
    // UI/render thread reads.  Audio thread uses the lock-free published ptrs.
    std::shared_ptr<SharedCaptureBuffer> buffer_;
    mutable juce::SpinLock bufferSwapLock_;
    std::shared_ptr<ProcessingContext> context_;

    // Grace-period reclamation. Every access through the published raw pointers
    // (the audio thread's write(), lock-free snapshot reads) counts itself in
    // rawAccessesInFlight_ before it reads them; reconfigure() publishes the new
    // pair and frees the old one once it sees no access in flight: each access
    // then either has finished or reads the new pointers (a seq_cst fence on
    // each side). Accesses last microseconds, so the wait is short. One stalled
    // past kGracePeriodLimitMs leaves the old pair in retired_, freed by the next
    // reconfigure that sees no access in flight, or with this object.
    static constexpr double kGracePeriodLimitMs = 200.0;
    mutable std::atomic<int> rawAccessesInFlight_{0};
    struct RetiredResources
    {
        std::shared_ptr<SharedCaptureBuffer> buffer;
        std::shared_ptr<ProcessingContext> context;
    };
    std::vector<RetiredResources> retired_; // guarded by bufferSwapLock_
};

} // namespace multiscoper