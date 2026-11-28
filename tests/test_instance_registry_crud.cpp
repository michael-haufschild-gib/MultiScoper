/*
    MultiScoper - Instance Registry CRUD Tests
    Tests for register, unregister, lookup, and update operations
*/

#include "core/InstanceRegistry.h"
#include "core/SharedCaptureBuffer.h"
#include "core/SourceActivity.h"

#include <juce_events/juce_events.h>

#include <gtest/gtest.h>

using namespace multiscoper;

class InstanceRegistryCrudTest : public ::testing::Test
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

// === Basic Registration Tests ===

TEST_F(InstanceRegistryCrudTest, RegisterInstance)
{
    auto const buffer = std::make_shared<SharedCaptureBuffer>();
    auto const sourceId = getRegistry().registerInstance("track_1", buffer, "Track 1", 2, 44100.0);

    EXPECT_TRUE(sourceId.isValid());
    EXPECT_EQ(getRegistry().getSourceCount(), 1);
}

TEST_F(InstanceRegistryCrudTest, GetSourceInfo)
{
    auto const buffer = std::make_shared<SharedCaptureBuffer>();
    auto const sourceId = getRegistry().registerInstance("track_1", buffer, "My Track", 2, 48000.0);

    auto sourceInfo = getRegistry().getSource(sourceId);

    ASSERT_TRUE(sourceInfo.has_value());
    EXPECT_EQ(sourceInfo->name, "My Track");
    EXPECT_EQ(sourceInfo->channelCount, 2);
    EXPECT_EQ(sourceInfo->sampleRate, 48000.0);
}

TEST_F(InstanceRegistryCrudTest, GetCaptureBuffer)
{
    auto const buffer = std::make_shared<SharedCaptureBuffer>();
    auto const sourceId = getRegistry().registerInstance("track_1", buffer, "Track 1");

    auto const retrievedBuffer = getRegistry().getCaptureBuffer(sourceId);

    EXPECT_EQ(retrievedBuffer, buffer);
}

// === Unregistration Tests ===

TEST_F(InstanceRegistryCrudTest, UnregisterInstance)
{
    auto const buffer = std::make_shared<SharedCaptureBuffer>();
    auto const sourceId = getRegistry().registerInstance("track_1", buffer, "Track 1");

    EXPECT_EQ(getRegistry().getSourceCount(), 1);

    getRegistry().unregisterInstance(sourceId);

    EXPECT_EQ(getRegistry().getSourceCount(), 0);
    EXPECT_FALSE(getRegistry().getSource(sourceId).has_value());
}

TEST_F(InstanceRegistryCrudTest, UnregisterNonExistentSource)
{
    auto const fakeId = SourceId::generate();
    size_t const countBefore = getRegistry().getSourceCount();

    // Should not crash or throw
    getRegistry().unregisterInstance(fakeId);

    EXPECT_EQ(getRegistry().getSourceCount(), countBefore);
}

// === Update Tests ===

TEST_F(InstanceRegistryCrudTest, UpdateSource)
{
    auto const buffer = std::make_shared<SharedCaptureBuffer>();
    auto const sourceId = getRegistry().registerInstance("track_1", buffer, "Track 1", 2, 44100.0);

    getRegistry().updateSource(sourceId, "Renamed Track", 1, 96000.0);

    auto sourceInfo = getRegistry().getSource(sourceId);

    ASSERT_TRUE(sourceInfo.has_value());
    EXPECT_EQ(sourceInfo->name, "Renamed Track");
    EXPECT_EQ(sourceInfo->channelCount, 1);
    EXPECT_EQ(sourceInfo->sampleRate, 96000.0);
}

TEST_F(InstanceRegistryCrudTest, UpdateNonExistentSource)
{
    auto const fakeId = SourceId::generate();

    // Should not crash
    getRegistry().updateSource(fakeId, "Fake Name", 2, 44100.0);

    // Source still shouldn't exist
    EXPECT_FALSE(getRegistry().getSource(fakeId).has_value());
}

// === Lookup Tests ===

TEST_F(InstanceRegistryCrudTest, GetNonExistentSource)
{
    auto const fakeId = SourceId::generate();

    auto const sourceInfo = getRegistry().getSource(fakeId);
    EXPECT_FALSE(sourceInfo.has_value());
}

TEST_F(InstanceRegistryCrudTest, GetBufferNonExistentSource)
{
    auto const fakeId = SourceId::generate();

    auto const buffer = getRegistry().getCaptureBuffer(fakeId);
    EXPECT_EQ(buffer, nullptr);
}

TEST_F(InstanceRegistryCrudTest, GetAllSources)
{
    auto const buffer1 = std::make_shared<SharedCaptureBuffer>();
    auto const buffer2 = std::make_shared<SharedCaptureBuffer>();
    auto const buffer3 = std::make_shared<SharedCaptureBuffer>();

    (void) getRegistry().registerInstance("track_1", buffer1, "Track 1");
    (void) getRegistry().registerInstance("track_2", buffer2, "Track 2");
    (void) getRegistry().registerInstance("track_3", buffer3, "Track 3");

    auto const sources = getRegistry().getAllSources();

    EXPECT_EQ(sources.size(), 3);
}

TEST_F(InstanceRegistryCrudTest, GetAllSourcesReturnsCopies)
{
    auto const buffer = std::make_shared<SharedCaptureBuffer>();
    (void) getRegistry().registerInstance("track_copy", buffer, "Original Name");

    auto sources = getRegistry().getAllSources();
    ASSERT_EQ(sources.size(), 1);

    // Modifying the copy shouldn't affect the registry
    sources[0].name = "Modified Name";

    auto freshSources = getRegistry().getAllSources();
    EXPECT_EQ(freshSources[0].name, "Original Name");
}

// === Different Tracks Tests ===

TEST_F(InstanceRegistryCrudTest, DifferentTracksGetDifferentIds)
{
    auto const buffer1 = std::make_shared<SharedCaptureBuffer>();
    auto const buffer2 = std::make_shared<SharedCaptureBuffer>();

    auto const sourceId1 = getRegistry().registerInstance("track_1", buffer1, "Track 1");
    auto const sourceId2 = getRegistry().registerInstance("track_2", buffer2, "Track 2");

    EXPECT_NE(sourceId1, sourceId2);
    EXPECT_EQ(getRegistry().getSourceCount(), 2);
}

// === Maximum Sources Limit Tests ===

TEST_F(InstanceRegistryCrudTest, MaxSourcesLimit)
{
    std::vector<std::shared_ptr<SharedCaptureBuffer>> buffers;
    std::vector<SourceId> sourceIds;

    // Register 64 sources
    for (int i = 0; i < 64; ++i)
    {
        auto const buffer = std::make_shared<SharedCaptureBuffer>();
        buffers.push_back(buffer);
        auto const sourceId =
            getRegistry().registerInstance("track_" + juce::String(i), buffer, "Track " + juce::String(i));
        sourceIds.push_back(sourceId);
    }

    EXPECT_EQ(getRegistry().getSourceCount(), 64);

    // 65th should fail
    auto const buffer65 = std::make_shared<SharedCaptureBuffer>();
    auto const sourceId65 = getRegistry().registerInstance("track_65", buffer65, "Track 65");

    EXPECT_FALSE(sourceId65.isValid());
    EXPECT_EQ(getRegistry().getSourceCount(), 64);
}

// === Re-registration Tests ===

TEST_F(InstanceRegistryCrudTest, ReRegisterAfterUnregister)
{
    auto const buffer1 = std::make_shared<SharedCaptureBuffer>();

    auto const sourceId1 = getRegistry().registerInstance("track_reuse", buffer1, "First Registration");
    EXPECT_TRUE(sourceId1.isValid());

    getRegistry().unregisterInstance(sourceId1);
    EXPECT_EQ(getRegistry().getSourceCount(), 0);

    auto const buffer2 = std::make_shared<SharedCaptureBuffer>();
    auto const sourceId2 = getRegistry().registerInstance("track_reuse", buffer2, "Second Registration");

    // Should get a new (different) source ID since the old one was unregistered
    EXPECT_TRUE(sourceId2.isValid());
    EXPECT_EQ(getRegistry().getSourceCount(), 1);
}

// === Activity ===

TEST_F(InstanceRegistryCrudTest, ARegisteredSourceIsIdleUntilItsTrackWritesAudio)
{
    // Bug caught: SourceInfo::active was set at registration and never cleared, so every source read "active"
    auto const buffer = std::make_shared<SharedCaptureBuffer>();
    auto const sourceId = getRegistry().registerInstance("track_active", buffer, "Active Track");

    auto const registered = getRegistry().getSource(sourceId);
    ASSERT_TRUE(registered.has_value());
    EXPECT_EQ(measureSourceActivity(*registered), SourceActivity::Idle);

    constexpr int kTenthOfASecond = 4410; // CaptureFrameMetadata defaults to 44.1 kHz
    juce::AudioBuffer<float> tone(2, kTenthOfASecond);
    for (int channel = 0; channel < tone.getNumChannels(); ++channel)
        juce::FloatVectorOperations::fill(tone.getWritePointer(channel), 0.5f, kTenthOfASecond);
    buffer->write(tone, CaptureFrameMetadata{});

    auto const playing = getRegistry().getSource(sourceId);
    ASSERT_TRUE(playing.has_value());
    EXPECT_EQ(measureSourceActivity(*playing), SourceActivity::Signal);
}
