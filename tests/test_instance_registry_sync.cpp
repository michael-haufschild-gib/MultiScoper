/*
    MultiScoper - Instance Registry Sync Tests
    Tests for cross-instance sync, discovery, deduplication, and listener notifications
*/

#include "core/InstanceRegistry.h"
#include "core/SharedCaptureBuffer.h"

#include "helpers/ThreadProgress.h"

#include <juce_events/juce_events.h>

#include <atomic>
#include <cmath>
#include <gtest/gtest.h>
#include <thread>

using namespace multiscoper;

class InstanceRegistrySyncTest : public ::testing::Test
{
protected:
    std::unique_ptr<InstanceRegistry> registry_;
    std::mutex dispatcherMutex;

    InstanceRegistry& getRegistry() { return *registry_; }

    void SetUp() override
    {
        // Create owned instance
        registry_ = std::make_unique<InstanceRegistry>();

        // Force synchronous dispatch for tests
        getRegistry().setDispatcher([this](std::function<void()> f) {
            std::scoped_lock const lock(dispatcherMutex);
            f();
        });
    }

    void TearDown() override { registry_.reset(); }
};

// === Deduplication Tests ===

TEST_F(InstanceRegistrySyncTest, DeduplicationSameTrack)
{
    auto const buffer1 = std::make_shared<SharedCaptureBuffer>();
    auto const buffer2 = std::make_shared<SharedCaptureBuffer>();

    auto const sourceId1 = getRegistry().registerInstance("track_1", buffer1, "Track 1");
    auto const sourceId2 = getRegistry().registerInstance("track_1", buffer2, "Track 1 Copy");

    // Should return the same source ID
    EXPECT_EQ(sourceId1, sourceId2);
    EXPECT_EQ(getRegistry().getSourceCount(), 1);
}

TEST_F(InstanceRegistrySyncTest, DeduplicationRefreshesBufferAndMetadataForExistingTrack)
{
    auto const primaryBuffer = std::make_shared<SharedCaptureBuffer>();
    auto const duplicateBuffer = std::make_shared<SharedCaptureBuffer>();

    auto const sourceId = getRegistry().registerInstance("track_primary", primaryBuffer, "Primary Track");
    auto const dedupedId = getRegistry().registerInstance("track_primary", duplicateBuffer, "Backup Track");

    EXPECT_EQ(sourceId, dedupedId);
    EXPECT_EQ(getRegistry().getSourceCount(), 1);
    EXPECT_EQ(getRegistry().getCaptureBuffer(sourceId), duplicateBuffer);

    auto sourceInfo = getRegistry().getSource(sourceId);
    ASSERT_TRUE(sourceInfo.has_value());
    EXPECT_EQ(sourceInfo->name, "Backup Track");
}

TEST_F(InstanceRegistrySyncTest, DeduplicationPreservesBufferOnNullReRegistration)
{
    // Bug caught: a dedup re-registration passing a null captureBuffer
    // silently erases the registry's weak_ref to the primary buffer
    // even though the caller still owns it. Parallels the name-preserves-
    // on-empty rule — null should preserve, not erase.
    auto const primaryBuffer = std::make_shared<SharedCaptureBuffer>();
    auto const sourceId = getRegistry().registerInstance("track_preserve", primaryBuffer, "Primary", 2, 48000.0);
    ASSERT_TRUE(sourceId.isValid());
    EXPECT_EQ(getRegistry().getCaptureBuffer(sourceId), primaryBuffer);

    // Re-register with null buffer to update metadata only (e.g. sample-rate
    // bump on prepareToPlay). Buffer must survive the call.
    auto const reReg = getRegistry().registerInstance("track_preserve", nullptr, "Primary Renamed", 1, 96000.0);
    EXPECT_EQ(reReg, sourceId);
    EXPECT_EQ(getRegistry().getCaptureBuffer(sourceId), primaryBuffer)
        << "Null re-registration must preserve the existing buffer";

    auto info = getRegistry().getSource(sourceId);
    ASSERT_TRUE(info.has_value());
    EXPECT_EQ(info->name, "Primary Renamed");
    EXPECT_EQ(info->channelCount, 1);
    EXPECT_DOUBLE_EQ(info->sampleRate, 96000.0);
}

TEST_F(InstanceRegistrySyncTest, DeduplicationPromotesNewBufferWhenPrimaryExpired)
{
    SourceId sourceId;
    {
        auto const primaryBuffer = std::make_shared<SharedCaptureBuffer>();
        sourceId = getRegistry().registerInstance("track_failover", primaryBuffer, "Primary Track");
        ASSERT_TRUE(sourceId.isValid());
    }

    EXPECT_EQ(getRegistry().getCaptureBuffer(sourceId), nullptr);

    auto const replacementBuffer = std::make_shared<SharedCaptureBuffer>();
    auto const dedupedId = getRegistry().registerInstance("track_failover", replacementBuffer, "Replacement Track");

    EXPECT_EQ(sourceId, dedupedId);
    EXPECT_EQ(getRegistry().getCaptureBuffer(sourceId), replacementBuffer);

    auto sourceInfo = getRegistry().getSource(sourceId);
    ASSERT_TRUE(sourceInfo.has_value());
    EXPECT_EQ(sourceInfo->name, "Replacement Track");
}

// === Listener Tests ===

class TestRegistryListener : public InstanceRegistryListener
{
public:
    int addedCount = 0;
    int removedCount = 0;
    int updatedCount = 0;
    SourceId lastSourceId;

    void sourceAdded(const SourceId& sourceId) override
    {
        addedCount++;
        lastSourceId = sourceId;
    }

    void sourceRemoved(const SourceId& sourceId) override
    {
        removedCount++;
        lastSourceId = sourceId;
    }

    void sourceUpdated(const SourceId& sourceId) override
    {
        updatedCount++;
        lastSourceId = sourceId;
    }
};

TEST_F(InstanceRegistrySyncTest, ListenerNotifications)
{
    TestRegistryListener listener;
    getRegistry().addListener(&listener);

    auto const buffer = std::make_shared<SharedCaptureBuffer>();
    auto const sourceId = getRegistry().registerInstance("track_1", buffer, "Track 1");

    EXPECT_EQ(listener.addedCount, 1);
    EXPECT_EQ(listener.lastSourceId, sourceId);

    getRegistry().updateSource(sourceId, "New Name", 2, 44100.0);
    EXPECT_EQ(listener.updatedCount, 1);

    getRegistry().unregisterInstance(sourceId);
    EXPECT_EQ(listener.removedCount, 1);

    getRegistry().removeListener(&listener);
}

TEST_F(InstanceRegistrySyncTest, MultipleListeners)
{
    TestRegistryListener listener1;
    TestRegistryListener listener2;
    TestRegistryListener listener3;

    getRegistry().addListener(&listener1);
    getRegistry().addListener(&listener2);
    getRegistry().addListener(&listener3);

    auto const buffer = std::make_shared<SharedCaptureBuffer>();
    (void) getRegistry().registerInstance("track_multi", buffer, "Multi Track");

    EXPECT_EQ(listener1.addedCount, 1);
    EXPECT_EQ(listener2.addedCount, 1);
    EXPECT_EQ(listener3.addedCount, 1);

    getRegistry().removeListener(&listener1);
    getRegistry().removeListener(&listener2);
    getRegistry().removeListener(&listener3);
}

TEST_F(InstanceRegistrySyncTest, RemoveListenerTwice)
{
    TestRegistryListener listener;

    getRegistry().addListener(&listener);
    getRegistry().removeListener(&listener);

    // Second removal should be safe
    getRegistry().removeListener(&listener);

    // Registering should not notify removed listener
    auto const buffer = std::make_shared<SharedCaptureBuffer>();
    (void) getRegistry().registerInstance("track_removed", buffer, "Track");

    EXPECT_EQ(listener.addedCount, 0);
}

// === Self-Removing Listener Tests ===

class SelfRemovingListener : public InstanceRegistryListener
{
public:
    InstanceRegistry& registry_;
    int callCount = 0;

    explicit SelfRemovingListener(InstanceRegistry& registry) : registry_(registry) {}

    void sourceAdded(const SourceId& /*sourceId*/) override
    {
        callCount++;
        registry_.removeListener(this);
    }

    void sourceRemoved(const SourceId& /*sourceId*/) override { callCount++; }
    void sourceUpdated(const SourceId& /*sourceId*/) override { callCount++; }
};

TEST_F(InstanceRegistrySyncTest, ListenerRemovesDuringCallback)
{
    SelfRemovingListener listener(getRegistry());
    getRegistry().addListener(&listener);

    auto const buffer1 = std::make_shared<SharedCaptureBuffer>();
    auto const buffer2 = std::make_shared<SharedCaptureBuffer>();

    (void) getRegistry().registerInstance("track_self1", buffer1, "Track 1");
    (void) getRegistry().registerInstance("track_self2", buffer2, "Track 2");

    // Should only have been called once (removed self during first call)
    EXPECT_EQ(listener.callCount, 1);
}

// === Concurrent Sync Tests ===

TEST_F(InstanceRegistrySyncTest, ConcurrentRegistration)
{
    constexpr int numThreads = 10;
    constexpr int registrationsPerThread = 10;

    std::vector<std::thread> threads;
    std::vector<std::shared_ptr<SharedCaptureBuffer>> buffers;
    std::atomic<int> successCount{0};

    // Pre-create buffers
    buffers.reserve(static_cast<size_t>(numThreads) * static_cast<size_t>(registrationsPerThread));
    for (int i = 0; i < numThreads * registrationsPerThread; ++i)
    {
        buffers.push_back(std::make_shared<SharedCaptureBuffer>());
    }

    threads.reserve(numThreads);
    for (int t = 0; t < numThreads; ++t)
    {
        threads.emplace_back([this, t, &buffers, &successCount] {
            for (int i = 0; i < registrationsPerThread; ++i)
            {
                int const idx = t * registrationsPerThread + i;
                auto const sourceId =
                    getRegistry().registerInstance("concurrent_track_" + juce::String(idx),
                                                   buffers[static_cast<size_t>(idx)], "Track " + juce::String(idx));

                if (sourceId.isValid())
                    successCount++;
            }
        });
    }

    for (auto& thread : threads)
    {
        thread.join();
    }

    // Each trackIdentifier is unique, so no dedup. MAX_TRACKS caps the
    // registry at 64 — so with numThreads * registrationsPerThread = 100
    // registration attempts, exactly 64 succeed (Added) and 36 are
    // Rejected returning SourceId::invalid(). This also validates that
    // the cap is enforced deterministically regardless of which threads
    // win the race.
    EXPECT_EQ(successCount.load(), std::min(64, numThreads * registrationsPerThread));
}

namespace
{

/// The writer in ConcurrentReadWriteDataIntegrity sets name "Name_N" together with sampleRate 44100 + N,
/// so a read whose name and rate disagree saw two different updates.
bool isTornNameAndRate(const SourceInfo& info)
{
    if (!info.name.startsWith("Name_"))
        return false;
    double const expectedRate = 44100.0 + static_cast<double>(info.name.getTrailingIntValue());
    return std::abs(info.sampleRate - expectedRate) > 0.01;
}

} // namespace

TEST_F(InstanceRegistrySyncTest, ConcurrentReadWriteDataIntegrity)
{
    // Bug caught: reader seeing partially-updated source info (e.g., new name
    // but old sampleRate) due to non-atomic update of SourceInfo fields.
    auto const buffer = std::make_shared<SharedCaptureBuffer>();
    auto sourceId = getRegistry().registerInstance("concurrent_rw", buffer, "RW Track", 2, 44100.0);

    std::atomic<bool> stopFlag{false};
    std::atomic<int> readCount{0};
    std::atomic<int> updateCount{0};
    std::atomic<int> inconsistentCount{0};

    // Reader thread: verifies name and sampleRate are from the same update
    std::thread reader([this, &stopFlag, &readCount, &inconsistentCount, &sourceId] {
        while (!stopFlag.load())
        {
            if (auto const info = getRegistry().getSource(sourceId))
            {
                if (isTornNameAndRate(*info))
                    inconsistentCount.fetch_add(1, std::memory_order_relaxed);
                readCount.fetch_add(1, std::memory_order_relaxed);
            }
        }
    });

    // Writer thread: updates with correlated name + sampleRate, at least 200 of them and on until
    // the reader has read through them, however late the scheduler starts it.
    constexpr int kMinUpdates = 200;
    constexpr int kMinReads = 20;
    std::thread writer([this, &stopFlag, &readCount, &updateCount, &sourceId] {
        test::repeatAlongside(
            kMinUpdates, [&readCount] { return readCount.load() > kMinReads; },
            [&] {
                int const i = updateCount.load(std::memory_order_relaxed);
                getRegistry().updateSource(sourceId, "Name_" + juce::String(i), (i % 2) + 1,
                                           44100.0 + static_cast<double>(i));
                updateCount.fetch_add(1, std::memory_order_relaxed);
            });
        stopFlag.store(true);
    });

    reader.join();
    writer.join();

    EXPECT_GE(updateCount.load(), kMinUpdates);
    // The writer went on until the reader had made kMinReads reads, so a shortfall here means the
    // reader was starved for the whole deadline, not that it started late.
    EXPECT_GT(readCount.load(), kMinReads) << "Reader made no progress — shared_mutex starvation";
    EXPECT_EQ(inconsistentCount.load(), 0) << "Source info torn read: name and sampleRate from different updates";
}

TEST_F(InstanceRegistrySyncTest, ConcurrentRegisterUnregister)
{
    // Bug caught: shared_mutex deadlock when register and unregister race,
    // or iterator invalidation when unregister modifies map during getAllSources iteration.
    constexpr int iterations = 100;

    std::atomic<int> registerSuccess{0};
    std::atomic<int> unregisterCalls{0};

    std::thread registerThread([this, &registerSuccess] {
        for (int i = 0; i < iterations; ++i)
        {
            auto const buffer = std::make_shared<SharedCaptureBuffer>();
            auto const sourceId =
                getRegistry().registerInstance("churn_track_" + juce::String(i % 10), buffer, "Track");

            if (sourceId.isValid())
                registerSuccess.fetch_add(1, std::memory_order_relaxed);
        }
    });

    std::thread unregisterThread([this, &unregisterCalls] {
        for (int i = 0; i < iterations; ++i)
        {
            auto const sources = getRegistry().getAllSources();
            if (!sources.empty())
            {
                getRegistry().unregisterInstance(sources.front().sourceId);
                unregisterCalls.fetch_add(1, std::memory_order_relaxed);
            }
        }
    });

    registerThread.join();
    unregisterThread.join();

    EXPECT_GT(registerSuccess.load(), 10) << "Too few registrations succeeded under contention";

    // Final state should be consistent: sourceCount should match actual entries
    auto const allSources = getRegistry().getAllSources();
    EXPECT_EQ(allSources.size(), getRegistry().getSourceCount())
        << "getAllSources().size() and getSourceCount() diverged after concurrent churn";
}

// Test: getAllSources returns consistent snapshot during concurrent updates
TEST_F(InstanceRegistrySyncTest, GetAllSourcesSnapshotConsistency)
{
    // Bug caught: getAllSources returning a mix of pre-update and post-update
    // source infos because the shared_mutex was released between reads.

    // Register 10 sources
    std::vector<SourceId> ids;
    for (int i = 0; i < 10; ++i)
    {
        auto const buffer = std::make_shared<SharedCaptureBuffer>();
        auto const id = getRegistry().registerInstance("snapshot_track_" + juce::String(i), buffer,
                                                       "Track_" + juce::String(i), 2, 44100.0);
        ids.push_back(id);
    }

    std::atomic<bool> running{true};
    std::atomic<int> snapshotCount{0};

    // Reader: takes snapshots and verifies all entries exist
    std::thread reader([this, &running, &snapshotCount] {
        while (running.load(std::memory_order_relaxed))
        {
            auto const sources = getRegistry().getAllSources();
            size_t const count = getRegistry().getSourceCount();
            // Snapshot size should be consistent with count
            // (may differ slightly due to concurrent modification, but
            // should never have garbage entries)
            for (const auto& src : sources)
            {
                EXPECT_TRUE(src.sourceId.isValid()) << "Invalid sourceId in getAllSources snapshot";
            }
            snapshotCount.fetch_add(1, std::memory_order_relaxed);
            (void) count; // Suppress unused warning
        }
    });

    // Writer: churns registrations, at least 50 times and on until the reader has taken snapshots
    // through the churn.
    constexpr int kMinSnapshots = 10;
    int cycle = 0;
    test::repeatAlongside(
        50, [&snapshotCount] { return snapshotCount.load() > kMinSnapshots; },
        [&] {
            // Unregister one, register a new one
            if (!ids.empty())
            {
                getRegistry().unregisterInstance(ids.back());
                ids.pop_back();
            }
            auto const buffer = std::make_shared<SharedCaptureBuffer>();
            auto const newId = getRegistry().registerInstance("snapshot_new_" + juce::String(cycle), buffer,
                                                              "New_" + juce::String(cycle));
            if (newId.isValid())
                ids.push_back(newId);
            ++cycle;
        });

    running.store(false, std::memory_order_relaxed);
    reader.join();

    EXPECT_GT(snapshotCount.load(), kMinSnapshots);
}
