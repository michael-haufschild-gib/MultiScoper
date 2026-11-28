/*
    MultiScoper - Capture Buffer Tests: Threading
    Core thread safety: torn reads, data integrity, ring wrap, metadata consistency.
    Extended concurrency tests in test_capture_buffer_concurrent.cpp.
*/

#include "core/SharedCaptureBuffer.h"

#include "helpers/AudioBufferBuilder.h"
#include "helpers/ConcurrentCapture.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <gtest/gtest.h>
#include <thread>
#include <vector>

using namespace multiscoper;
using namespace multiscoper::test;

class CaptureBufferThreadingTest : public ::testing::Test
{
protected:
    static constexpr size_t kCapacity = 1024;
    std::unique_ptr<SharedCaptureBuffer> buffer;

    void SetUp() override { buffer = std::make_unique<SharedCaptureBuffer>(kCapacity); }

    juce::AudioBuffer<float> generateDCBuffer(int numSamples, float value)
    {
        return AudioBufferBuilder().withChannels(2).withSamples(numSamples).withDC(value).build();
    }
};

// ============================================================================
// Concurrent write + read — verify data integrity, not just "no crash"
// ============================================================================

TEST_F(CaptureBufferThreadingTest, ConcurrentWriteReadDataIntegrity)
{
    constexpr int kBlock = 64;
    DcBlockWriter writer(*buffer, kBlock, 1000, 0.001f);
    auto const tally = readUniformBlocksUntil(*buffer, kBlock, 0.0001f, inMilliseconds(200));
    writer.stop();

    EXPECT_GT(writer.blocksWritten(), 100);
    EXPECT_GT(tally.reads, 100);
    EXPECT_EQ(tally.torn, 0) << "Torn reads: " << tally.torn << "/" << tally.reads;
}

// ============================================================================
// Multiple readers concurrently — epoch check under contention
// ============================================================================

TEST_F(CaptureBufferThreadingTest, MultiReaderConcurrentAccess)
{
    constexpr int kReaders = 4;
    constexpr int kBlock = 64;
    DcBlockWriter writer(*buffer, kBlock, 500, 0.002f);

    auto const deadline = inMilliseconds(200);
    std::vector<ReadTally> tallies(kReaders);
    std::vector<std::thread> readers;
    readers.reserve(kReaders);
    for (auto& tally : tallies)
        readers.emplace_back(
            [this, &tally, deadline] { tally = readUniformBlocksUntil(*buffer, kBlock, 0.0001f, deadline); });
    for (auto& reader : readers)
        reader.join();
    writer.stop();

    ReadTally total;
    for (const auto& tally : tallies)
        total += tally;
    EXPECT_GT(writer.blocksWritten(), 100);
    EXPECT_GT(total.reads, 100);
    EXPECT_EQ(total.torn, 0) << "Multi-reader torn: " << total.torn << "/" << total.reads;
}

// ============================================================================
// Metadata consistency (SeqLock) under rapid writes
// ============================================================================

TEST_F(CaptureBufferThreadingTest, MetadataConsistencyUnderConcurrency)
{
    std::atomic<bool> running{true};
    std::atomic<int> wc{0};
    std::atomic<int> rc{0};
    std::atomic<int> bad{0};

    std::thread writer([&] {
        for (int i = 1; running.load(std::memory_order_relaxed); ++i)
        {
            CaptureFrameMetadata m{};
            m.sampleRate = 1000.0 * i;
            m.bpm = static_cast<double>(i);
            m.timestamp = static_cast<int64_t>(i) * 100;
            m.numChannels = 2;
            m.isPlaying = (i % 2 == 0);
            buffer->write(generateDCBuffer(64, 0.5f), m);
            wc.fetch_add(1, std::memory_order_relaxed);
        }
    });

    std::thread reader([&] {
        while (running.load(std::memory_order_relaxed))
        {
            auto const m = buffer->getLatestMetadata();
            if (m.bpm >= 1.0 && m.bpm <= 1e7 && m.timestamp > 0)
            {
                bool const ok = std::abs(m.sampleRate - 1000.0 * m.bpm) < 0.01 &&
                                m.timestamp == static_cast<int64_t>(m.bpm) * 100 &&
                                m.isPlaying == (static_cast<int>(m.bpm) % 2 == 0);
                if (!ok)
                    bad.fetch_add(1, std::memory_order_relaxed);
            }
            rc.fetch_add(1, std::memory_order_relaxed);
        }
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    running.store(false, std::memory_order_relaxed);
    writer.join();
    reader.join();

    EXPECT_GT(wc.load(), 100);
    EXPECT_GT(rc.load(), 100);
    EXPECT_EQ(bad.load(), 0) << "Metadata torn: " << bad.load() << "/" << rc.load();
}

// ============================================================================
// clear() racing with concurrent reads
// ============================================================================

TEST_F(CaptureBufferThreadingTest, ClearDuringConcurrentReads)
{
    buffer->write(generateDCBuffer(static_cast<int>(kCapacity), 0.75f), CaptureFrameMetadata{});
    std::atomic<bool> running{true};
    std::atomic<int> rc{0};
    std::atomic<int> mixed{0};

    std::thread reader([&] {
        std::vector<float> out(128);
        while (running.load(std::memory_order_relaxed))
        {
            int const n = buffer->readBlocking(out.data(), 128, 0);
            if (n > 0)
            {
                bool hasOrig = false;
                bool hasZero = false;
                for (int i = 0; i < n; ++i)
                {
                    if (std::abs(out[static_cast<size_t>(i)] - 0.75f) < 0.001f)
                        hasOrig = true;
                    else if (std::abs(out[static_cast<size_t>(i)]) < 0.001f)
                        hasZero = true;
                }
                if (hasOrig && hasZero)
                    mixed.fetch_add(1, std::memory_order_relaxed);
            }
            rc.fetch_add(1, std::memory_order_relaxed);
        }
    });

    for (int c = 0; c < 50; ++c)
    {
        buffer->clear();
        std::this_thread::sleep_for(std::chrono::microseconds(50));
        buffer->write(generateDCBuffer(static_cast<int>(kCapacity), 0.75f), CaptureFrameMetadata{});
        std::this_thread::sleep_for(std::chrono::microseconds(50));
    }

    running.store(false, std::memory_order_relaxed);
    reader.join();

    EXPECT_GT(rc.load(), 10);
    EXPECT_EQ(mixed.load(), 0) << "Clear-during-read mixed: " << mixed.load() << "/" << rc.load();
}

// ============================================================================
// Ring wrap-around data integrity under concurrency (small buffer)
// ============================================================================

TEST_F(CaptureBufferThreadingTest, RingWrapDataIntegrity)
{
    buffer = std::make_unique<SharedCaptureBuffer>(256);
    constexpr int kBlock = 100; // not power-of-2 → split writes
    DcBlockWriter writer(*buffer, kBlock, 200, 0.005f);
    auto const tally = readUniformBlocksUntil(*buffer, kBlock, 0.0001f, inMilliseconds(300));
    writer.stop();

    EXPECT_GT(writer.blocksWritten(), 200);
    EXPECT_GT(tally.reads, 100);
    EXPECT_EQ(tally.torn, 0) << "Ring wrap corruption: " << tally.torn << "/" << tally.reads;
}
