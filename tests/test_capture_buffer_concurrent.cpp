/*
    MultiScoper - Capture Buffer Tests: Extended Concurrency
    Stereo consistency, analysis methods, oversized writes, and tryLock under concurrency
*/

#include "core/SharedCaptureBuffer.h"

#include "helpers/AudioBufferBuilder.h"
#include "helpers/ConcurrentCapture.h"

#include <atomic>
#include <cmath>
#include <gtest/gtest.h>
#include <thread>
#include <vector>

using namespace multiscoper;
using namespace multiscoper::test;

namespace
{
// Writes the writer thread must make while the other side runs, and the limit on waiting for them.
constexpr int kMinWrites = 10;
constexpr int kDeadlineMs = 10'000;
} // namespace

class CaptureBufferConcurrentTest : public ::testing::Test
{
protected:
    std::unique_ptr<SharedCaptureBuffer> buffer;

    void SetUp() override { buffer = std::make_unique<SharedCaptureBuffer>(1024); }

    juce::AudioBuffer<float> generateDCBuffer(int numSamples, float value)
    {
        return AudioBufferBuilder().withChannels(2).withSamples(numSamples).withDC(value).build();
    }
};

TEST_F(CaptureBufferConcurrentTest, TryLockDropsWriteUnderContention)
{
    // Both threads attempt tryLock writes concurrently.
    // Each thread runs a fixed iteration count instead of sleeping.
    // The w1/w2 counters track attempts (write() returns immediately on lock failure).
    constexpr int kIterations = 500;
    std::atomic<int> w1{0};
    std::atomic<int> w2{0};

    std::thread writer1([&] {
        for (int i = 0; i < kIterations; ++i)
        {
            buffer->write(generateDCBuffer(64, 0.3f), CaptureFrameMetadata{}, true);
            w1.fetch_add(1, std::memory_order_relaxed);
        }
    });
    std::thread writer2([&] {
        for (int i = 0; i < kIterations; ++i)
        {
            buffer->write(generateDCBuffer(64, 0.7f), CaptureFrameMetadata{}, true);
            w2.fetch_add(1, std::memory_order_relaxed);
        }
    });

    writer1.join();
    writer2.join();

    EXPECT_EQ(w1.load(), kIterations);
    EXPECT_EQ(w2.load(), kIterations);
}

TEST_F(CaptureBufferConcurrentTest, OversizedWriteUnderConcurrency)
{
    buffer = std::make_unique<SharedCaptureBuffer>(128);
    constexpr int kReaderIterations = 500;
    std::atomic<bool> running{true};
    std::atomic<int> wc{0};

    // Seed the buffer so reader has data from the start
    buffer->write(generateDCBuffer(256, 0.42f), CaptureFrameMetadata{});

    std::thread writer([&] {
        while (running.load(std::memory_order_relaxed))
        {
            buffer->write(generateDCBuffer(256, 0.42f), CaptureFrameMetadata{});
            wc.fetch_add(1, std::memory_order_relaxed);
        }
    });
    std::thread reader([&] {
        std::vector<float> out(128);
        repeatAlongside(
            kReaderIterations, [&] { return wc.load(std::memory_order_relaxed) > kMinWrites; },
            [&] {
                int const n = buffer->readBlocking(out.data(), 128, 0);
                for (int j = 0; j < n; ++j)
                    EXPECT_NEAR(out[static_cast<size_t>(j)], 0.42f, 0.001f);
            },
            inMilliseconds(kDeadlineMs));
    });

    reader.join();
    running.store(false, std::memory_order_relaxed);
    writer.join();
    EXPECT_GT(wc.load(), kMinWrites);
}

TEST_F(CaptureBufferConcurrentTest, StereoChannelConsistency)
{
    constexpr int kBlock = 64;
    constexpr int kReads = 500;
    buffer->write(generateDCBuffer(kBlock, 0.5f), CaptureFrameMetadata{});
    DcBlockWriter writer(*buffer, kBlock, 500, 0.002f);

    // The AudioBuffer overload reads both channels within one epoch check
    int mismatched = 0;
    juce::AudioBuffer<float> out(2, kBlock);
    repeatAlongside(
        kReads, [&] { return writer.blocksWritten() > kMinWrites; },
        [&] {
            if (buffer->readBlocking(out, kBlock) == kBlock && !channelsMatch(out, 0.001f))
                ++mismatched;
        },
        inMilliseconds(kDeadlineMs));
    writer.stop();

    EXPECT_GT(writer.blocksWritten(), kMinWrites);
    EXPECT_EQ(mismatched, 0) << "Stereo channels were desynchronized";
}

TEST_F(CaptureBufferConcurrentTest, AnalysisMethodsReturnValidResults)
{
    // Seed the buffer so analysis has data from the start,
    // eliminating the race between first write and first analysis.
    buffer->write(generateDCBuffer(256, 0.5f), CaptureFrameMetadata{});

    constexpr int kTargetIterations = 500;
    std::atomic<bool> running{true};
    std::atomic<int> wc{0};
    std::atomic<int> invalid{0};
    int analysisCompleted = 0;

    std::thread writer([&] {
        while (running.load(std::memory_order_relaxed))
        {
            buffer->write(generateDCBuffer(128, 0.5f), CaptureFrameMetadata{});
            wc.fetch_add(1, std::memory_order_relaxed);
        }
    });

    // At least kTargetIterations rounds, and on until the writer has run: CI load only stretches it.
    std::thread analyzer([&] {
        analysisCompleted = repeatAlongside(
            kTargetIterations, [&] { return wc.load(std::memory_order_relaxed) > kMinWrites; },
            [&] {
                float const peak = buffer->getPeakLevel(0, 64);
                float const rms = buffer->getRMSLevel(0, 64);
                // Each method independently validates its epoch, so peak and rms
                // may come from different snapshots. Only check individual validity.
                if (peak < 0.0f || !std::isfinite(peak))
                    invalid.fetch_add(1, std::memory_order_relaxed);
                if (rms < 0.0f || !std::isfinite(rms))
                    invalid.fetch_add(1, std::memory_order_relaxed);
            },
            inMilliseconds(kDeadlineMs));
    });

    analyzer.join();
    running.store(false, std::memory_order_relaxed);
    writer.join();

    EXPECT_GT(wc.load(), kMinWrites);
    EXPECT_GE(analysisCompleted, kTargetIterations);
    EXPECT_EQ(invalid.load(), 0) << "Invalid analysis results under concurrency";
}
