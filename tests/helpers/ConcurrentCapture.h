/*
    MultiScoper - Concurrent capture test helpers
    A writer thread that streams uniform DC blocks, and the checks that catch torn reads of them:
    a block written as one level and read whole is uniform, so any non-uniform block is a torn read.
*/

#pragma once

#include "core/SharedCaptureBuffer.h"

#include "AudioBufferBuilder.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <span>
#include <thread>
#include <vector>

namespace multiscoper::test
{

/// True when every sample is within @p tolerance of the first.
inline bool isUniformBlock(std::span<const float> samples, float tolerance)
{
    if (samples.empty())
        return true;
    auto const first = samples.front();
    return std::ranges::all_of(samples,
                               [first, tolerance](float sample) { return std::abs(sample - first) <= tolerance; });
}

/// True when both channels of @p block hold the same samples (within @p tolerance).
inline bool channelsMatch(const juce::AudioBuffer<float>& block, float tolerance)
{
    for (int sample = 0; sample < block.getNumSamples(); ++sample)
        if (std::abs(block.getSample(0, sample) - block.getSample(1, sample)) > tolerance)
            return false;
    return true;
}

/// Streams stereo DC blocks into a buffer on its own thread until stop(): block i holds (i % levels) * step.
template <typename Buffer>
class DcBlockWriter
{
public:
    DcBlockWriter(Buffer& buffer, int blockSize, int levels, float step, CaptureFrameMetadata metadata = {})
        : thread_([this, &buffer, blockSize, levels, step, metadata] {
            for (int i = 0; running_.load(std::memory_order_relaxed); ++i)
            {
                auto const level = static_cast<float>(i % levels) * step;
                buffer.write(AudioBufferBuilder().withChannels(2).withSamples(blockSize).withDC(level).build(),
                             metadata);
                written_.fetch_add(1, std::memory_order_relaxed);
            }
        })
    {
    }

    ~DcBlockWriter() { stop(); }

    DcBlockWriter(const DcBlockWriter&) = delete;
    DcBlockWriter& operator=(const DcBlockWriter&) = delete;
    DcBlockWriter(DcBlockWriter&&) = delete;
    DcBlockWriter& operator=(DcBlockWriter&&) = delete;

    void stop()
    {
        running_.store(false, std::memory_order_relaxed);
        if (thread_.joinable())
            thread_.join();
    }

    [[nodiscard]] int blocksWritten() const { return written_.load(std::memory_order_relaxed); }

private:
    std::atomic<bool> running_{true};
    std::atomic<int> written_{0};
    std::thread thread_; // Declared last: starts once the counters exist
};

/// Reads attempted and torn (non-uniform) whole blocks.
struct ReadTally
{
    int reads = 0;
    int torn = 0;

    ReadTally& operator+=(const ReadTally& other)
    {
        reads += other.reads;
        torn += other.torn;
        return *this;
    }
};

/// Reads whole blocks of @p blockSize from channel 0 until @p deadline, counting the non-uniform ones.
template <typename Buffer>
ReadTally readUniformBlocksUntil(const Buffer& buffer, int blockSize, float tolerance,
                                 std::chrono::steady_clock::time_point deadline)
{
    ReadTally tally;
    std::vector<float> out(static_cast<size_t>(blockSize));
    while (std::chrono::steady_clock::now() < deadline)
    {
        if (buffer.readBlocking(out.data(), blockSize, 0) == blockSize && !isUniformBlock(out, tolerance))
            ++tally.torn;
        ++tally.reads;
    }
    return tally;
}

/// The moment @p ms from now.
inline std::chrono::steady_clock::time_point inMilliseconds(int ms)
{
    return std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
}

/// Calls @p step at least @p minCalls times, and on until @p othersRan() holds, so the calls overlap
/// the other threads however late the scheduler starts them (a fixed call count can finish before a
/// thread's first write on Windows). Stops at @p deadline regardless, leaving the caller's own progress
/// assertions to report the shortfall. Returns the number of calls.
template <typename Ready, typename Step>
int repeatAlongside(int minCalls, Ready&& othersRan, Step&& step, std::chrono::steady_clock::time_point deadline)
{
    int calls = 0;
    while ((calls < minCalls || !othersRan()) && std::chrono::steady_clock::now() < deadline)
    {
        step();
        ++calls;
    }
    return calls;
}

} // namespace multiscoper::test
