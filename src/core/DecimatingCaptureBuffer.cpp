/*
    MultiScoper - Decimating Capture Buffer Implementation
    Anti-aliasing: a Kaiser-window lowpass (JUCE FilterDesign) computed only at the kept samples
*/

#include "core/DecimatingCaptureBuffer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <thread>
#include <utility>

namespace multiscoper
{

namespace
{

int64_t scaleTimelineTimestamp(int64_t timestamp, int sourceRate, int targetRate)
{
    if (timestamp <= 0)
        return 0;

    if (sourceRate <= 0 || targetRate <= 0 || sourceRate == targetRate)
        return timestamp;

    const long double scaled = (static_cast<long double>(timestamp) * static_cast<long double>(targetRate)) /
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

//==============================================================================
// DecimationFilter Implementation
// A Kaiser-window lowpass (JUCE FilterDesign) run as a decimating FIR: every input
// enters the delay line, only kept samples are computed
//==============================================================================

DecimationFilter::DecimationFilter() = default; // A single unit tap: passthrough

void DecimationFilter::configure(int decimationRatio, double sourceRate)
{
    decimationRatio_ = juce::jmax(1, decimationRatio);

    if (decimationRatio_ <= 1 || sourceRate <= 0)
    {
        // No filtering needed - passthrough
        taps_.assign(1, 1.0f);
        history_.assign(2, 0.0f);
        reset();
        return;
    }

    // Pass band to 1 - 2 * TRANSITION_WIDTH_RATIO of the output Nyquist, stop band from
    // the output Nyquist: what
    // reaches the stop band is down by STOPBAND_ATTENUATION_DB, and the transition
    // band lies below the output Nyquist, so nothing folds back into the display.
    double const targetNyquist = sourceRate / static_cast<double>(decimationRatio_) / 2.0;
    double const cutoffFrequency = targetNyquist * (1.0 - TRANSITION_WIDTH_RATIO); // centre of the transition band
    double const transitionWidth =                                                 // in cycles per source sample
        juce::jlimit(0.01, 0.49, (2.0 * TRANSITION_WIDTH_RATIO * targetNyquist) / sourceRate);

    // Kaiser's order and beta for the attenuation (the formulas behind JUCE's
    // designFIRLowpassKaiserMethod), with the order rounded up to even: JUCE's window
    // method places the centre tap correctly only for even orders, and an even order
    // gives a whole-sample delay.
    static_assert(STOPBAND_ATTENUATION_DB < -50.0f, "beta formula below is Kaiser's for attenuation above 50 dB");
    double const attenuationDb = -static_cast<double>(STOPBAND_ATTENUATION_DB);
    auto const beta = static_cast<float>(0.1102 * (attenuationDb - 8.7));
    int order = static_cast<int>(
        std::ceil((attenuationDb - 7.95) / (2.285 * juce::MathConstants<double>::twoPi * transitionWidth)));
    order += order % 2;

    auto const design = juce::dsp::FilterDesign<float>::designFIRLowpassWindowMethod(
        static_cast<float>(cutoffFrequency), sourceRate, static_cast<size_t>(order),
        juce::dsp::WindowingFunction<float>::kaiser, beta);
    auto const* const designed = design->getRawCoefficients();
    taps_.assign(designed, designed + design->getFilterOrder() + 1);

    // The windowed sinc's taps sum to only about 1: normalise them so a level passes
    // through unchanged (the scope's readings are measurements)
    double sum = 0.0;
    for (float const tap : taps_)
        sum += static_cast<double>(tap);
    for (float& tap : taps_)
        tap = static_cast<float>(static_cast<double>(tap) / sum);

    history_.assign(2 * taps_.size(), 0.0f);
    reset();
}

void DecimationFilter::push(float sample)
{
    auto const size = taps_.size();
    newest_ = (newest_ == 0 ? size : newest_) - 1; // Older inputs now sit one slot further on
    history_[newest_] = sample;
    history_[newest_ + size] = sample;
}

float DecimationFilter::output() const
{
    // Four running sums keep the multiply-adds independent of one another
    float const* const input = history_.data() + newest_;
    float const* const taps = taps_.data();
    size_t const size = taps_.size();
    std::array<float, 4> sums{};
    size_t k = 0;
    for (; k + 4 <= size; k += 4)
        for (size_t lane = 0; lane < 4; ++lane)
            sums[lane] += taps[k + lane] * input[k + lane];
    for (; k < size; ++k)
        sums[0] += taps[k] * input[k];
    return (sums[0] + sums[1]) + (sums[2] + sums[3]);
}

float DecimationFilter::processSample(float sample)
{
    push(sample);
    return output();
}

void DecimationFilter::reset()
{
    std::ranges::fill(history_, 0.0f);
    newest_ = 0;
}

size_t DecimationFilter::getFilterOrder() const { return taps_.size() - 1; }

size_t DecimationFilter::getMemoryUsageBytes() const { return (taps_.size() + history_.size()) * sizeof(float); }

//==============================================================================
// DecimatingCaptureBuffer Implementation
//==============================================================================

DecimatingCaptureBuffer::DecimatingCaptureBuffer() { reconfigure(sourceRate_.load(), Contents::Discard); }

DecimatingCaptureBuffer::DecimatingCaptureBuffer(const CaptureQualityConfig& config, int sourceRate)
    : config_(config)
    , sourceRate_(sourceRate)
{
    reconfigure(sourceRate, Contents::Discard);
}

void DecimatingCaptureBuffer::configure(const CaptureQualityConfig& config, int sourceRate)
{
    // Precondition: configure allocates memory — must not be called from audio thread.
    // Some hosts (Pro Tools) call prepareToPlay from audio thread, which defers to message thread.
    jassert(!juce::MessageManager::getInstanceWithoutCreating() ||
            juce::MessageManager::getInstance()->isThisTheMessageThread());
    // Precondition: source rate must be positive for meaningful buffer sizing
    jassert(sourceRate > 0);

    config_ = config;
    reconfigure(sourceRate, Contents::KeepIfLayoutUnchanged);
}

void DecimatingCaptureBuffer::setQualityPreset(QualityPreset preset, int sourceRate)
{
    config_.qualityPreset = preset;
    reconfigure(sourceRate, Contents::KeepIfLayoutUnchanged);
}

std::shared_ptr<DecimatingCaptureBuffer::ProcessingContext>
DecimatingCaptureBuffer::createProcessingContext(int srcRate, int decRatio)
{
    auto newContext = std::make_shared<ProcessingContext>();

    for (auto& filter : newContext->filters)
    {
        filter.configure(decRatio, static_cast<double>(srcRate));
    }

    std::fill(newContext->decimationCounters.begin(), newContext->decimationCounters.end(), 0);

    static constexpr size_t MAX_EXPECTED_BLOCK_SIZE = 8192;
    newContext->scratchBuffer.resize(SharedCaptureBuffer::MAX_CHANNELS * MAX_EXPECTED_BLOCK_SIZE);

    newContext->filterMemoryBytes = 0;
    for (const auto& filter : newContext->filters)
    {
        newContext->filterMemoryBytes += filter.getMemoryUsageBytes();
    }

    return newContext;
}

void DecimatingCaptureBuffer::reconfigure(int sourceRate, Contents contents)
{
    jassert(!juce::MessageManager::getInstanceWithoutCreating() ||
            juce::MessageManager::getInstance()->isThisTheMessageThread());

    const int newDecRatio = config_.getDecimationRatio(sourceRate);
    const int newCapRate = (sourceRate > 0 && newDecRatio > 0) ? juce::jmax(1, sourceRate / newDecRatio)
                                                               : juce::jmax(1, config_.getCaptureRate(sourceRate));

    size_t const bufferSamples = config_.calculateBufferSizeSamples(newCapRate);
    size_t powerOf2Size = 1;
    while (powerOf2Size < bufferSamples && powerOf2Size <= (SIZE_MAX / 2))
        powerOf2Size *= 2;

    // buffer_ is written only here, on this thread, so it is read without the lock
    if (contents == Contents::KeepIfLayoutUnchanged && buffer_ != nullptr &&
        sourceRate == sourceRate_.load(std::memory_order_relaxed) &&
        newDecRatio == decimationRatio_.load(std::memory_order_relaxed) &&
        newCapRate == captureRate_.load(std::memory_order_relaxed) && powerOf2Size == buffer_->getCapacity())
        return;

    auto newBuffer = std::make_shared<SharedCaptureBuffer>(powerOf2Size);
    auto newContext = createProcessingContext(sourceRate, newDecRatio);

    RetiredResources replaced;
    {
        const juce::SpinLock::ScopedLockType sl(bufferSwapLock_);

        // Seqlock write: odd sequence signals "update in progress" to the
        // audio thread, which will drop the frame rather than read torn state.
        configSeq_.fetch_add(1, std::memory_order_release); // → odd

        // Publish rate atomics and raw pointers for the audio thread's
        // lock-free seqlock read path.
        sourceRate_.store(sourceRate, std::memory_order_relaxed);
        decimationRatio_.store(newDecRatio, std::memory_order_relaxed);
        captureRate_.store(newCapRate, std::memory_order_relaxed);
        publishedBuffer_.store(newBuffer.get(), std::memory_order_relaxed);
        publishedContext_.store(newContext.get(), std::memory_order_relaxed);

        configSeq_.fetch_add(1, std::memory_order_release); // → even

        replaced = {.buffer = std::exchange(buffer_, std::move(newBuffer)),
                    .context = std::exchange(context_, std::move(newContext))};
    }

    if (!waitForRawAccesses())
    {
        // An access is stalled with the old pointers: keep them until a later grace period
        const juce::SpinLock::ScopedLockType sl(bufferSwapLock_);
        retired_.push_back(std::move(replaced));
        return;
    }

    // No access can be using any replaced pair: free them (outside the lock, as
    // readers holding a copy may also be the last owner)
    std::vector<RetiredResources> released;
    {
        const juce::SpinLock::ScopedLockType sl(bufferSwapLock_);
        released.swap(retired_);
    }
}

DecimatingCaptureBuffer::RawAccessScope::RawAccessScope(const DecimatingCaptureBuffer& owner) noexcept
    : count_(&owner.rawAccessesInFlight_)
{
    count_->fetch_add(1, std::memory_order_relaxed);
    // Pairs with the fence in waitForRawAccesses(): either reconfigure() sees
    // this access in flight, or this access reads the newly published pointers.
    std::atomic_thread_fence(std::memory_order_seq_cst);
}

DecimatingCaptureBuffer::RawAccessScope::~RawAccessScope() { count_->fetch_sub(1, std::memory_order_release); }

bool DecimatingCaptureBuffer::waitForRawAccesses() const
{
    // Pairs with the fence in RawAccessScope: see rawAccessesInFlight_
    std::atomic_thread_fence(std::memory_order_seq_cst);

    double const deadline = juce::Time::getMillisecondCounterHiRes() + kGracePeriodLimitMs;
    while (rawAccessesInFlight_.load(std::memory_order_acquire) != 0)
    {
        if (juce::Time::getMillisecondCounterHiRes() > deadline)
            return false;
        std::this_thread::yield();
    }
    return true;
}

void DecimatingCaptureBuffer::write(const juce::AudioBuffer<float>& buffer, const CaptureFrameMetadata& metadata)
{
    const int numChannels = juce::jmin(buffer.getNumChannels(), static_cast<int>(SharedCaptureBuffer::MAX_CHANNELS));
    const int numSamples = buffer.getNumSamples();

    const float* channels[SharedCaptureBuffer::MAX_CHANNELS] = {nullptr}; // NOLINT(misc-const-correctness)
    for (int ch = 0; ch < numChannels; ++ch)
    {
        channels[ch] = buffer.getReadPointer(ch);
    }

    write(channels, numSamples, numChannels, metadata);
}

void DecimatingCaptureBuffer::write(const float* const* samples, int numSamples, int numChannels,
                                    const CaptureFrameMetadata& metadata)
{
    // Counted as in flight before the pointers are read, so reconfigure() frees
    // a replaced buffer only after this write is done with it.
    const RawAccessScope rawAccess(*this);

    // Lock-free seqlock read: snapshot published pointers and rates without
    // touching the SpinLock.  If reconfigure() is mid-update (odd sequence)
    // or finishes between our two reads (sequence mismatch), drop the frame.
    const uint32_t seq1 = configSeq_.load(std::memory_order_acquire);
    if ((seq1 & 1u) != 0u)
        return; // reconfigure() in progress — drop frame

    auto* buf = publishedBuffer_.load(std::memory_order_relaxed);
    auto* ctx = publishedContext_.load(std::memory_order_relaxed);
    int const decRatio = decimationRatio_.load(std::memory_order_relaxed);
    int const capRate = captureRate_.load(std::memory_order_relaxed);
    int const srcRate = sourceRate_.load(std::memory_order_relaxed);

    const uint32_t seq2 = configSeq_.load(std::memory_order_acquire);
    if (seq1 != seq2)
        return; // reconfigure() started or completed during snapshot — drop frame

    if (numSamples <= 0 || numChannels <= 0 || buf == nullptr || ctx == nullptr)
        return;

    const int actualChannels = juce::jmin(numChannels, static_cast<int>(SharedCaptureBuffer::MAX_CHANNELS));

    if (decRatio <= 1)
    {
        // No decimation - still normalize metadata into capture domain for consistency.
        CaptureFrameMetadata passthroughMeta = metadata;
        passthroughMeta.numSamples = numSamples;
        passthroughMeta.sampleRate = static_cast<double>(capRate);
        passthroughMeta.timestamp = scaleTimelineTimestamp(metadata.timestamp, srcRate, capRate);
        buf->write(samples, numSamples, actualChannels, passthroughMeta, true);
        return;
    }

    // Process with decimation — pass buf/ctx and snapshotted rates to avoid re-reading atomics
    processAndWriteDecimated(*buf, *ctx, samples, numSamples, actualChannels, metadata,
                             {.decimationRatio = decRatio, .captureRate = capRate, .sourceRate = srcRate});
}

int DecimatingCaptureBuffer::decimateChannel(const float* src, float* dest, DecimationFilter& filter, int& counter,
                                             int numSamples, int decRatio)
{
    int writeIdx = 0;
    for (int i = 0; i < numSamples; ++i)
    {
        filter.push(src ? src[i] : 0.0f);
        if (++counter >= decRatio)
        {
            dest[writeIdx++] = filter.output(); // Only the kept samples are filtered
            counter = 0;
        }
    }
    return writeIdx;
}

void DecimatingCaptureBuffer::processAndWriteDecimated(SharedCaptureBuffer& buf, ProcessingContext& ctx,
                                                       const float* const* samples, int numSamples, int numChannels,
                                                       const CaptureFrameMetadata& metadata, const RateSnapshot& rates)
{
    jassert(rates.decimationRatio >= 1);
    if (rates.decimationRatio < 1)
        return;

    const size_t maxPerCh = ctx.scratchBuffer.size() / SharedCaptureBuffer::MAX_CHANNELS;
    const int safeSamples =
        std::min(numSamples, static_cast<int>(maxPerCh * static_cast<size_t>(rates.decimationRatio)));

    float* scratchPtrs[SharedCaptureBuffer::MAX_CHANNELS];
    int decimatedCount = 0;

    for (int ch = 0; ch < numChannels; ++ch)
    {
        scratchPtrs[ch] = ctx.scratchBuffer.data() + (static_cast<size_t>(ch) * maxPerCh);
        int const count =
            decimateChannel(samples[ch], scratchPtrs[ch], ctx.filters[static_cast<size_t>(ch)],
                            ctx.decimationCounters[static_cast<size_t>(ch)], safeSamples, rates.decimationRatio);
        if (ch == 0)
            decimatedCount = count;
    }

    if (decimatedCount > 0)
    {
        CaptureFrameMetadata meta = metadata;
        meta.numSamples = decimatedCount;
        meta.sampleRate = static_cast<double>(rates.captureRate);
        meta.timestamp = scaleTimelineTimestamp(metadata.timestamp, rates.sourceRate, rates.captureRate);
        buf.write(const_cast<const float**>(scratchPtrs), decimatedCount, numChannels, meta, true);
    }
}

} // namespace multiscoper
