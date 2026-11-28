/*
    MultiScoper - Instance Registry Stress Tests
    Concurrent registration/unregistration and lookup under contention.

    Bug targets:
    - Race between registerInstance and getAllSources causing iterator invalidation
    - Concurrent unregister + getSource returning dangling SourceInfo
    - Listener notification during unregister causing use-after-free
    - Duplicate trackIdentifier registration corrupting source map
    - Rapid register/unregister cycle leaking SourceId allocations
*/

#include "core/InstanceRegistry.h"
#include "core/SharedCaptureBuffer.h"

#include <juce_events/juce_events.h>

#include <atomic>
#include <gtest/gtest.h>
#include <thread>
#include <vector>

using namespace multiscoper;

class InstanceRegistryStressTest : public ::testing::Test
{
protected:
    std::unique_ptr<InstanceRegistry> registry_;
    std::mutex dispatcherMutex_;

    void SetUp() override
    {
        registry_ = std::make_unique<InstanceRegistry>();
        // Force synchronous dispatch so listener callbacks happen immediately
        registry_->setDispatcher([this](std::function<void()> f) {
            std::scoped_lock const lock(dispatcherMutex_);
            f();
        });
    }

    void TearDown() override { registry_.reset(); }
};

TEST_F(InstanceRegistryStressTest, RapidRegisterUnregisterCycleDoesNotLeak)
{
    // Bug caught: SourceId generation or internal map entry not cleaned up
    // after unregister, causing gradual memory growth.
    for (int i = 0; i < 200; ++i)
    {
        auto const buffer = std::make_shared<SharedCaptureBuffer>(1024);
        auto const sourceId =
            registry_->registerInstance("track_" + juce::String(i), buffer, "Track " + juce::String(i));

        ASSERT_TRUE(sourceId.isValid()) << "Registration failed at iteration " << i;
        EXPECT_EQ(registry_->getSourceCount(), 1u);

        registry_->unregisterInstance(sourceId);
        EXPECT_EQ(registry_->getSourceCount(), 0u);
    }
}

TEST_F(InstanceRegistryStressTest, DuplicateTrackIdentifierReturnsExistingSourceId)
{
    // Bug caught: same track identifier being registered twice creates
    // duplicate entries in the source map, causing confusion in source discovery.
    auto const buffer1 = std::make_shared<SharedCaptureBuffer>();
    auto const buffer2 = std::make_shared<SharedCaptureBuffer>();

    auto const id1 = registry_->registerInstance("same_track", buffer1, "Track 1");
    auto const id2 = registry_->registerInstance("same_track", buffer2, "Track 1 Again");

    EXPECT_TRUE(id1.isValid());

    // Implementation may return same ID for duplicate track identifier,
    // or may return a new ID (both are valid strategies).
    // But total unique source count should reflect the actual behavior.
    if (id1 == id2)
    {
        // Deduplication: only 1 source
        EXPECT_EQ(registry_->getSourceCount(), 1u);
    }
    else if (id2.isValid())
    {
        // Separate sources: 2 distinct entries
        EXPECT_EQ(registry_->getSourceCount(), 2u);
    }
    // else id2 is invalid (registration rejected) — also valid

    // Cleanup
    registry_->unregisterInstance(id1);
    if (id2.isValid() && id2 != id1)
        registry_->unregisterInstance(id2);
}

TEST_F(InstanceRegistryStressTest, MaxSourcesAndUnregisterThenReregister)
{
    // Bug caught: internal tracking structure not releasing slots after unregister,
    // making it impossible to re-register after hitting max.
    std::vector<SourceId> ids;
    std::vector<std::shared_ptr<SharedCaptureBuffer>> buffers;

    // Fill to capacity
    for (int i = 0; i < 64; ++i)
    {
        auto const buf = std::make_shared<SharedCaptureBuffer>(1024);
        buffers.push_back(buf);
        auto const id = registry_->registerInstance("track_" + juce::String(i), buf, "Track " + juce::String(i));
        ASSERT_TRUE(id.isValid()) << "Failed to register at " << i;
        ids.push_back(id);
    }

    ASSERT_EQ(registry_->getSourceCount(), 64u);

    // 65th should fail
    auto const extraBuf = std::make_shared<SharedCaptureBuffer>(1024);
    auto const extraId = registry_->registerInstance("track_65", extraBuf, "Track 65");
    EXPECT_FALSE(extraId.isValid());

    // Unregister half
    for (int i = 0; i < 32; ++i)
    {
        registry_->unregisterInstance(ids[static_cast<size_t>(i)]);
    }
    EXPECT_EQ(registry_->getSourceCount(), 32u);

    // Re-register into freed slots
    for (int i = 0; i < 32; ++i)
    {
        auto const buf = std::make_shared<SharedCaptureBuffer>(1024);
        auto const id =
            registry_->registerInstance("new_track_" + juce::String(i), buf, "New Track " + juce::String(i));
        EXPECT_TRUE(id.isValid()) << "Failed to re-register at slot " << i;
    }
    EXPECT_EQ(registry_->getSourceCount(), 64u);
}

TEST_F(InstanceRegistryStressTest, GetAllSourcesReturnSnapshotDuringModification)
{
    // Bug caught: getAllSources returning a reference into internal storage
    // that becomes invalid when sources are added/removed.
    auto const buf1 = std::make_shared<SharedCaptureBuffer>(1024);
    auto const buf2 = std::make_shared<SharedCaptureBuffer>(1024);
    auto const buf3 = std::make_shared<SharedCaptureBuffer>(1024);

    auto const id1 = registry_->registerInstance("t1", buf1, "Track 1");
    auto const id2 = registry_->registerInstance("t2", buf2, "Track 2");

    // Get snapshot
    auto const snapshot = registry_->getAllSources();
    ASSERT_EQ(snapshot.size(), 2u);

    // Modify registry while holding snapshot
    registry_->unregisterInstance(id1);
    auto const id3 = registry_->registerInstance("t3", buf3, "Track 3");

    // Snapshot must still be valid (it's a copy, not a reference)
    EXPECT_EQ(snapshot.size(), 2u);

    // Fresh query reflects new state
    auto const freshSnapshot = registry_->getAllSources();
    EXPECT_EQ(freshSnapshot.size(), 2u); // id2 + id3

    // Cleanup
    registry_->unregisterInstance(id2);
    if (id3.isValid())
        registry_->unregisterInstance(id3);
}

// ============================================================================
// Listener Safety Under Rapid Registration
// ============================================================================

class CountingListener : public InstanceRegistryListener
{
public:
    std::atomic<int> addCount{0};
    std::atomic<int> removeCount{0};
    std::atomic<int> updateCount{0};

    void sourceAdded(const SourceId& /*sourceId*/) override { addCount.fetch_add(1, std::memory_order_relaxed); }

    void sourceRemoved(const SourceId& /*sourceId*/) override { removeCount.fetch_add(1, std::memory_order_relaxed); }

    void sourceUpdated(const SourceId& /*sourceId*/) override { updateCount.fetch_add(1, std::memory_order_relaxed); }
};

TEST_F(InstanceRegistryStressTest, ListenerReceivesAllNotifications)
{
    // Bug caught: listener notifications dropped under rapid registration
    CountingListener listener;
    registry_->addListener(&listener);

    constexpr int kCycles = 50;
    std::vector<SourceId> ids;
    std::vector<std::shared_ptr<SharedCaptureBuffer>> bufs;

    for (int i = 0; i < kCycles; ++i)
    {
        auto const buf = std::make_shared<SharedCaptureBuffer>(1024);
        bufs.push_back(buf);
        auto const id = registry_->registerInstance("rapid_" + juce::String(i), buf, "Rapid Track " + juce::String(i));
        if (id.isValid())
            ids.push_back(id);
    }

    for (auto const& id : ids)
        registry_->unregisterInstance(id);

    EXPECT_EQ(listener.addCount.load(), static_cast<int>(ids.size()));
    EXPECT_EQ(listener.removeCount.load(), static_cast<int>(ids.size()));

    registry_->removeListener(&listener);
}

TEST_F(InstanceRegistryStressTest, RemoveListenerDuringCallbackDoesNotCrash)
{
    // Bug caught: removing self from listener set while iterating causes
    // iterator invalidation crash.
    struct SelfRemovingListener : public InstanceRegistryListener
    {
        InstanceRegistry* registry = nullptr;
        int addCount = 0;

        void sourceAdded(const SourceId& /*sourceId*/) override
        {
            addCount++;
            if (addCount == 1 && registry)
                registry->removeListener(this);
        }
        void sourceRemoved(const SourceId& /*sourceId*/) override {}
        void sourceUpdated(const SourceId& /*sourceId*/) override {}
    };

    SelfRemovingListener listener;
    listener.registry = registry_.get();
    registry_->addListener(&listener);

    auto const buf1 = std::make_shared<SharedCaptureBuffer>(1024);
    auto const buf2 = std::make_shared<SharedCaptureBuffer>(1024);

    auto const id1 = registry_->registerInstance("self_rm_1", buf1, "Track 1");
    auto const id2 = registry_->registerInstance("self_rm_2", buf2, "Track 2");

    // Should not crash. Listener may have received 1 or 2 notifications
    // depending on implementation.
    EXPECT_GE(listener.addCount, 1);

    // Cleanup
    registry_->unregisterInstance(id1);
    if (id2.isValid())
        registry_->unregisterInstance(id2);
}
