/*
    MultiScoper - SeqLock Tests: tryRead
    The real-time-safe read: never blocks, and never returns a torn snapshot.
*/

#include "core/SeqLock.h"

#include "helpers/SeqLockPayloads.h"
#include "helpers/ThreadProgress.h"

#include <atomic>
#include <chrono>
#include <gtest/gtest.h>
#include <thread>

using namespace multiscoper;
using namespace multiscoper::test;

// ============================================================================
// tryRead: Real-time-safe non-blocking read
// ============================================================================

TEST(SeqLockTryReadTest, ReturnsValueWhenNoContention)
{
    SeqLock<CorrelatedPayload> lock;

    CorrelatedPayload payload;
    payload.a = 7;
    payload.b = 7;
    payload.c = 7;
    payload.d = 7.0;
    lock.write(payload);

    auto snapshot = lock.tryRead();
    ASSERT_TRUE(snapshot.has_value());
    EXPECT_EQ(snapshot->a, 7);
    EXPECT_EQ(snapshot->b, 7);
    EXPECT_EQ(snapshot->c, 7);
    EXPECT_DOUBLE_EQ(snapshot->d, 7.0);
}

TEST(SeqLockTryReadTest, DefaultInitializedReadSucceeds)
{
    SeqLock<CorrelatedPayload> const lock;
    auto snapshot = lock.tryRead();
    ASSERT_TRUE(snapshot.has_value());
    EXPECT_EQ(snapshot->a, 0);
    EXPECT_EQ(snapshot->b, 0);
    EXPECT_EQ(snapshot->c, 0);
    EXPECT_DOUBLE_EQ(snapshot->d, 0.0);
}

TEST(SeqLockTryReadTest, ConcurrentReadsAreEitherValidOrNullopt)
{
    // Under contention tryRead must NEVER return a torn snapshot.
    // It either returns nullopt (writer mid-write, or torn detected) or
    // a fully self-consistent payload. No yields.
    SeqLock<LargePayload> lock;
    std::atomic<bool> running{true};
    std::atomic<int> wc{0};
    std::atomic<int> validReads{0};
    std::atomic<int> nullReads{0};
    std::atomic<int> inconsistent{0};

    std::thread writer([&] {
        for (int64_t i = 1; running.load(std::memory_order_relaxed); ++i)
        {
            LargePayload payload;
            for (int64_t& value : payload.values)
                value = i;
            lock.write(payload);
            wc.fetch_add(1, std::memory_order_relaxed);
        }
    });

    std::thread reader([&] {
        while (running.load(std::memory_order_relaxed))
        {
            auto snapshot = lock.tryRead();
            if (!snapshot.has_value())
            {
                nullReads.fetch_add(1, std::memory_order_relaxed);
                continue;
            }
            int64_t const first = snapshot->values[0];
            for (int j = 1; j < 32; ++j)
            {
                if (snapshot->values[j] != first)
                {
                    inconsistent.fetch_add(1, std::memory_order_relaxed);
                    break;
                }
            }
            validReads.fetch_add(1, std::memory_order_relaxed);
        }
    });

    constexpr int kMinIterations = 1000;
    letThreadsRun(std::chrono::milliseconds(300),
                  [&] { return wc.load() > kMinIterations && validReads.load() + nullReads.load() > kMinIterations; });
    running.store(false, std::memory_order_relaxed);
    writer.join();
    reader.join();

    EXPECT_GT(wc.load(), kMinIterations);
    EXPECT_GT(validReads.load() + nullReads.load(), kMinIterations);
    EXPECT_EQ(inconsistent.load(), 0) << "tryRead returned torn snapshot (" << inconsistent.load() << " torn)";
}

TEST(SeqLockTryReadTest, ReturnsLatestValueAfterWriterStops)
{
    SeqLock<CorrelatedPayload> lock;
    for (int64_t i = 1; i <= 100; ++i)
    {
        CorrelatedPayload payload;
        payload.a = i;
        payload.b = i;
        payload.c = i;
        payload.d = static_cast<double>(i);
        lock.write(payload);
    }

    auto snapshot = lock.tryRead();
    ASSERT_TRUE(snapshot.has_value());
    EXPECT_EQ(snapshot->a, 100);
    EXPECT_EQ(snapshot->b, 100);
    EXPECT_EQ(snapshot->c, 100);
    EXPECT_DOUBLE_EQ(snapshot->d, 100.0);
}
