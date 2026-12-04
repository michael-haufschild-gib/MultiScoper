/*
    MultiScoper - Decimating Capture Buffer Concurrent Tests
    Thread safety of the DecimatingCaptureBuffer under concurrent write + read
    and concurrent write + reconfigure scenarios.

    Bug targets:
    - Torn read when reconfigure() swaps buffer_ while write() is in progress
    - Use-after-free when graveyard cleanup races with audio thread read
    - Data corruption when decimation ratio changes mid-write
    - SpinLock tryLock path drops frames silently without corrupting state
    - Stale context_ pointer used after reconfigure() replaces it
*/

#include "core/DecimatingCaptureBuffer.h"

#include "helpers/AudioBufferBuilder.h"
#include "helpers/ConcurrentCapture.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <gtest/gtest.h>
#include <thread>

using namespace multiscoper;
using namespace multiscoper::test;

class DecimatingCaptureBufferConcurrentTest : public ::testing::Test
{
protected:
    CaptureQualityConfig config;

    juce::AudioBuffer<float> generateDCBuffer(int numSamples, float value)
    {
        return AudioBufferBuilder().withChannels(2).withSamples(numSamples).withDC(value).build();
    }
};

// ============================================================================
// Concurrent write + read: data read back must be internally consistent
// (all samples in a DC block should be the same value within tolerance)
// ============================================================================

TEST_F(DecimatingCaptureBufferConcurrentTest, ConcurrentWriteReadDataIntegrity)
{
    // Use passthrough (ratio 1) so DC values are preserved exactly
    config.qualityPreset = QualityPreset::Ultra;
    DecimatingCaptureBuffer buffer(config, 44100);

    constexpr int kBlock = 64;
    CaptureFrameMetadata meta{};
    meta.sampleRate = 44100.0;
    meta.numChannels = 2;
    meta.numSamples = kBlock;
    constexpr int kMinEach = 100;
    DcBlockWriter writer(buffer, kBlock, 1000, 0.001f, meta);
    auto const tally =
        readUniformBlocks(buffer, kBlock, 0.002f, std::chrono::milliseconds(300), [&writer](const ReadTally& read) {
            return read.reads > kMinEach && writer.blocksWritten() > kMinEach;
        });
    writer.stop();

    EXPECT_GT(writer.blocksWritten(), kMinEach);
    EXPECT_GT(tally.reads, kMinEach);
    EXPECT_EQ(tally.torn, 0) << "Torn reads: " << tally.torn << "/" << tally.reads;
}

// ============================================================================
// Concurrent write + read with active decimation (ratio > 1)
// ============================================================================

TEST_F(DecimatingCaptureBufferConcurrentTest, ConcurrentWriteReadWithDecimation)
{
    config.qualityPreset = QualityPreset::Eco;
    DecimatingCaptureBuffer buffer(config, 44100);

    // With decimation, DC values get filtered, but the filter converges
    // to the DC level. We just verify no crash and metadata consistency.
    std::atomic<bool> running{true};
    std::atomic<int> wc{0};
    std::atomic<int> rc{0};
    std::atomic<int> metaBad{0};

    std::thread writer([&] {
        for (int i = 1; running.load(std::memory_order_relaxed); ++i)
        {
            CaptureFrameMetadata meta{};
            meta.sampleRate = 44100.0;
            meta.numChannels = 2;
            meta.numSamples = 256;
            meta.bpm = static_cast<double>(i);
            meta.timestamp = static_cast<int64_t>(i) * 100;
            auto const buf = generateDCBuffer(256, 0.5f);
            buffer.write(buf, meta);
            wc.fetch_add(1, std::memory_order_relaxed);
        }
    });

    std::thread reader([&] {
        while (running.load(std::memory_order_relaxed))
        {
            auto const m = buffer.getLatestMetadata();
            // If metadata has been written at least once, verify consistency
            if ((m.bpm >= 1.0 && m.timestamp > 0) && (!std::isfinite(m.bpm) || !std::isfinite(m.sampleRate)))

                // Timestamp should be correlated with bpm (both derived from i)
                // But timestamp is scaled by capture rate, so just verify finite
                metaBad.fetch_add(1, std::memory_order_relaxed);

            rc.fetch_add(1, std::memory_order_relaxed);
        }
    });

    constexpr int kMinEach = 50;
    letThreadsRun(std::chrono::milliseconds(300), [&] { return wc.load() > kMinEach && rc.load() > kMinEach; });
    running.store(false, std::memory_order_relaxed);
    writer.join();
    reader.join();

    EXPECT_GT(wc.load(), kMinEach);
    EXPECT_GT(rc.load(), kMinEach);
    EXPECT_EQ(metaBad.load(), 0);
}

// ============================================================================
// Write continues safely when reconfigure() is called concurrently
// The audio thread write() uses tryLock, so it drops frames when
// reconfigure() holds the lock. This test verifies:
// 1. No crash or use-after-free
// 2. Buffer remains functional after reconfiguration
// ============================================================================

TEST_F(DecimatingCaptureBufferConcurrentTest, ReconfigureDuringConcurrentWriteDoesNotCorrupt)
{
    config.qualityPreset = QualityPreset::Standard;
    DecimatingCaptureBuffer buffer(config, 44100);

    std::atomic<bool> running{true};
    std::atomic<int> wc{0};

    // Writer thread simulates audio thread
    std::thread writer([&] {
        while (running.load(std::memory_order_relaxed))
        {
            auto const buf = generateDCBuffer(256, 0.5f);
            CaptureFrameMetadata meta{};
            meta.sampleRate = 44100.0;
            meta.numChannels = 2;
            buffer.write(buf, meta);
            wc.fetch_add(1, std::memory_order_relaxed);
        }
    });

    // Main thread reconfigures repeatedly (message thread operation): at least 20 times, and on
    // until the writer has run through the reconfigurations.
    QualityPreset const presets[] = {QualityPreset::Eco, QualityPreset::Standard, QualityPreset::High,
                                     QualityPreset::Ultra};
    constexpr int kMinReconfigurations = 20;
    constexpr int kMinWrites = 50;
    int reconfigurations = 0;
    repeatAlongside(
        kMinReconfigurations, [&] { return wc.load() > kMinWrites; },
        [&] {
            config.qualityPreset = presets[reconfigurations++ % 4];
            buffer.configure(config, 44100);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        });

    running.store(false, std::memory_order_relaxed);
    writer.join();

    EXPECT_GT(wc.load(), kMinWrites) << "Writer should have processed many frames";
    EXPECT_GE(reconfigurations, kMinReconfigurations);

    // Buffer must still be functional after all reconfigurations
    auto const buf = generateDCBuffer(256, 0.3f);
    CaptureFrameMetadata meta{};
    meta.sampleRate = 44100.0;
    meta.numChannels = 2;
    buffer.write(buf, meta);

    EXPECT_GT(buffer.getAvailableSamples(), 0u);
}

// ============================================================================
// Read during reconfigure: reader must never see partial buffer state
// ============================================================================

TEST_F(DecimatingCaptureBufferConcurrentTest, ReadDuringReconfigureDoesNotCrash)
{
    // Bug caught: read() using a dangling shared_ptr to old buffer after
    // reconfigure() swaps it out, causing use-after-free.
    //
    // Note: After reconfigure, reads may return partial/empty data because
    // the new buffer starts empty. This test verifies no crash or segfault,
    // not data consistency across reconfigurations.
    config.qualityPreset = QualityPreset::Standard;
    DecimatingCaptureBuffer buffer(config, 44100);

    auto const initialBuf = generateDCBuffer(1024, 0.7f);
    CaptureFrameMetadata meta{};
    meta.sampleRate = 44100.0;
    meta.numChannels = 2;
    buffer.write(initialBuf, meta);

    std::atomic<bool> running{true};
    std::atomic<int> rc{0};

    std::thread reader([&] {
        std::vector<float> out(256);
        while (running.load(std::memory_order_relaxed))
        {
            // These calls must not crash, even during reconfigure
            (void) buffer.readBlocking(out.data(), 256, 0);
            (void) buffer.getLatestMetadata();
            (void) buffer.getAvailableSamples();
            (void) buffer.getCapacity();
            rc.fetch_add(1, std::memory_order_relaxed);
        }
    });

    // At least 20 reconfigurations, and on until the reader has run through them.
    constexpr int kMinReads = 100;
    int i = 0;
    repeatAlongside(
        20, [&] { return rc.load() > kMinReads; },
        [&] {
            config.qualityPreset = (i++ % 2 == 0) ? QualityPreset::Eco : QualityPreset::Standard;
            buffer.configure(config, 44100);

            auto const refillBuf = generateDCBuffer(1024, 0.7f);
            buffer.write(refillBuf, meta);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        });

    running.store(false, std::memory_order_relaxed);
    reader.join();

    EXPECT_GT(rc.load(), kMinReads) << "Reader should have completed many iterations";
}

// ============================================================================
// Multiple readers concurrent with writer (multi-pane scenario)
// ============================================================================

TEST_F(DecimatingCaptureBufferConcurrentTest, MultipleReadersWithConcurrentWriter)
{
    config.qualityPreset = QualityPreset::Standard;
    DecimatingCaptureBuffer buffer(config, 44100);

    constexpr int kReaders = 4;
    std::atomic<bool> running{true};
    std::atomic<int> wc{0};
    std::atomic<int> totalRc{0};

    std::thread writer([&] {
        int i = 0;
        while (running.load(std::memory_order_relaxed))
        {
            auto const buf = generateDCBuffer(128, static_cast<float>(i % 100) * 0.01f);
            CaptureFrameMetadata meta{};
            meta.sampleRate = 44100.0;
            meta.numChannels = 2;
            buffer.write(buf, meta);
            wc.fetch_add(1, std::memory_order_relaxed);
            ++i;
        }
    });

    std::vector<std::thread> readers;
    readers.reserve(kReaders);
    for (int r = 0; r < kReaders; ++r)
    {
        readers.emplace_back([&] {
            std::vector<float> out(128);
            while (running.load(std::memory_order_relaxed))
            {
                (void) buffer.readBlocking(out.data(), 128, 0);
                (void) buffer.readBlocking(out.data(), 128, 1);
                (void) buffer.getLatestMetadata();
                (void) buffer.getPeakLevel(0, 128);
                (void) buffer.getRMSLevel(0, 128);
                totalRc.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }

    constexpr int kMinEach = 100;
    letThreadsRun(std::chrono::milliseconds(300), [&] { return wc.load() > kMinEach && totalRc.load() > kMinEach; });
    running.store(false, std::memory_order_relaxed);
    writer.join();
    for (auto& t : readers)
        t.join();

    EXPECT_GT(wc.load(), kMinEach);
    EXPECT_GT(totalRc.load(), kMinEach);
}

// ============================================================================
// Clear racing with concurrent writes: must not leave buffer in corrupt state
// ============================================================================

TEST_F(DecimatingCaptureBufferConcurrentTest, ClearDuringConcurrentWriteIsSafe)
{
    config.qualityPreset = QualityPreset::Standard;
    DecimatingCaptureBuffer buffer(config, 44100);

    std::atomic<bool> running{true};
    std::atomic<int> wc{0};

    std::thread writer([&] {
        while (running.load(std::memory_order_relaxed))
        {
            auto const buf = generateDCBuffer(128, 0.5f);
            CaptureFrameMetadata meta{};
            meta.sampleRate = 44100.0;
            meta.numChannels = 2;
            buffer.write(buf, meta);
            wc.fetch_add(1, std::memory_order_relaxed);
        }
    });

    // At least 30 clears, and on until the writer has run through them.
    constexpr int kMinWrites = 50;
    repeatAlongside(
        30, [&] { return wc.load() > kMinWrites; },
        [&] {
            buffer.clear();
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        });

    running.store(false, std::memory_order_relaxed);
    writer.join();

    EXPECT_GT(wc.load(), kMinWrites);

    // Buffer must be functional after clear storm
    auto const buf = generateDCBuffer(256, 0.3f);
    CaptureFrameMetadata const meta{};
    buffer.write(buf, meta);
    EXPECT_GT(buffer.getAvailableSamples(), 0u);
}
