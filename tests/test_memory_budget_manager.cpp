/*
    MultiScoper - Memory Budget Manager Unit Tests
    Tests for buffer tracking, memory calculations, and auto-quality adjustment
*/

#include "core/DecimatingCaptureBuffer.h"
#include "core/MemoryBudgetManager.h"

#include <gtest/gtest.h>

using namespace multiscoper;

//==============================================================================
// Test Listener
//==============================================================================

class MockMemoryBudgetListener : public MemoryBudgetManager::Listener
{
public:
    void memoryUsageChanged(const MemoryUsageSnapshot& snapshot) override
    {
        lastSnapshot = snapshot;
        memoryUsageChangedCount++;
    }

    void bufferCountChanged(int newCount) override
    {
        lastBufferCount = newCount;
        bufferCountChangedCount++;
    }

    void effectiveQualityChanged(QualityPreset newQuality) override
    {
        lastEffectiveQuality = newQuality;
        effectiveQualityChangedCount++;
    }

    void reset()
    {
        memoryUsageChangedCount = 0;
        bufferCountChangedCount = 0;
        effectiveQualityChangedCount = 0;
    }

    MemoryUsageSnapshot lastSnapshot;
    int lastBufferCount = 0;
    QualityPreset lastEffectiveQuality = QualityPreset::Standard;

    int memoryUsageChangedCount = 0;
    int bufferCountChangedCount = 0;
    int effectiveQualityChangedCount = 0;
};

//==============================================================================
// Base Test Fixture - creates its own MemoryBudgetManager instance
//==============================================================================

class MemoryBudgetManagerTestBase : public ::testing::Test
{
protected:
    std::unique_ptr<MemoryBudgetManager> manager_;

    void SetUp() override { manager_ = std::make_unique<MemoryBudgetManager>(); }

    void TearDown() override { manager_.reset(); }

    MemoryBudgetManager& manager() { return *manager_; }

    std::shared_ptr<DecimatingCaptureBuffer> createBuffer(QualityPreset preset = QualityPreset::Standard)
    {
        CaptureQualityConfig config;
        config.qualityPreset = preset;
        config.bufferDuration = BufferDuration::Medium;
        return std::make_shared<DecimatingCaptureBuffer>(config, 44100);
    }
};

//==============================================================================
// Construction Tests
//==============================================================================

class MemoryBudgetManagerConstructionTest : public MemoryBudgetManagerTestBase
{
};

TEST_F(MemoryBudgetManagerConstructionTest, DefaultConfigIsStandard)
{
    EXPECT_EQ(manager().getGlobalConfig().qualityPreset, QualityPreset::Standard);
}

TEST_F(MemoryBudgetManagerConstructionTest, DefaultSourceRateIs44100) { EXPECT_EQ(manager().getSourceRate(), 44100); }

TEST_F(MemoryBudgetManagerConstructionTest, InitialBufferCountIsZero) { EXPECT_EQ(manager().getBufferCount(), 0); }

TEST_F(MemoryBudgetManagerConstructionTest, InitialMemoryUsageIsZero)
{
    EXPECT_EQ(manager().getTotalMemoryUsage(), 0u);
}

//==============================================================================
// Buffer Registration Tests
//==============================================================================

class MemoryBudgetBufferRegistrationTest : public MemoryBudgetManagerTestBase
{
};

TEST_F(MemoryBudgetBufferRegistrationTest, RegisterBufferIncreasesCount)
{
    auto const buffer = createBuffer();
    manager().registerBuffer("buffer1", buffer);

    EXPECT_EQ(manager().getBufferCount(), 1);
}

TEST_F(MemoryBudgetBufferRegistrationTest, RegisterMultipleBuffers)
{
    auto const buffer1 = createBuffer();
    auto const buffer2 = createBuffer();
    auto const buffer3 = createBuffer();

    manager().registerBuffer("buffer1", buffer1);
    manager().registerBuffer("buffer2", buffer2);
    manager().registerBuffer("buffer3", buffer3);

    EXPECT_EQ(manager().getBufferCount(), 3);
}

// Bug caught: each registration (an instance loading) reconfigured every
// registered buffer, emptying the other instances' scopes, though the quality
// they were given had not changed.
TEST_F(MemoryBudgetBufferRegistrationTest, InstancesComingAndGoingKeepWhatTheOthersCaptured)
{
    CaptureQualityConfig config;
    config.qualityPreset = QualityPreset::Standard;
    config.bufferDuration = BufferDuration::Medium;
    config.memoryBudget.totalBudgetBytes = size_t{512} * 1024 * 1024; // room for Standard at any count here
    manager().setGlobalConfig(config, 44100);

    auto const running = std::make_shared<DecimatingCaptureBuffer>(config, 44100);
    manager().registerBuffer("running", running);
    juce::AudioBuffer<float> audio(2, 4096);
    for (int ch = 0; ch < 2; ++ch)
        juce::FloatVectorOperations::fill(audio.getWritePointer(ch), 0.25f, audio.getNumSamples());
    running->write(audio, CaptureFrameMetadata{});
    size_t const captured = running->getAvailableSamples();
    ASSERT_GT(captured, 0u);

    for (int i = 0; i < 3; ++i)
    {
        auto const loaded = std::make_shared<DecimatingCaptureBuffer>(config, 44100);
        manager().registerBuffer("loaded", loaded);
        manager().unregisterBuffer("loaded");
    }

    EXPECT_EQ(running->getAvailableSamples(), captured);
    EXPECT_EQ(manager().getEffectiveQuality("running"), QualityPreset::Standard);
}

TEST_F(MemoryBudgetBufferRegistrationTest, UnregisterBufferDecreasesCount)
{
    auto const buffer = createBuffer();
    manager().registerBuffer("buffer1", buffer);
    EXPECT_EQ(manager().getBufferCount(), 1);

    manager().unregisterBuffer("buffer1");
    EXPECT_EQ(manager().getBufferCount(), 0);
}

TEST_F(MemoryBudgetBufferRegistrationTest, UnregisterNonExistentBufferIsNoOp)
{
    manager().unregisterBuffer("nonexistent");
    EXPECT_EQ(manager().getBufferCount(), 0);
}

TEST_F(MemoryBudgetBufferRegistrationTest, IsBufferRegisteredReturnsTrueForRegistered)
{
    auto const buffer = createBuffer();
    manager().registerBuffer("buffer1", buffer);

    EXPECT_TRUE(manager().isBufferRegistered("buffer1"));
    EXPECT_FALSE(manager().isBufferRegistered("buffer2"));
}

TEST_F(MemoryBudgetBufferRegistrationTest, RegisterEmptyIdIsIgnored)
{
    auto const buffer = createBuffer();
    manager().registerBuffer("", buffer);

    EXPECT_EQ(manager().getBufferCount(), 0);
}

TEST_F(MemoryBudgetBufferRegistrationTest, RegisterNullBufferIsIgnored)
{
    manager().registerBuffer("buffer1", nullptr);

    EXPECT_EQ(manager().getBufferCount(), 0);
}

//==============================================================================
// Memory Tracking Tests
//==============================================================================

class MemoryBudgetTrackingTest : public MemoryBudgetManagerTestBase
{
};

TEST_F(MemoryBudgetTrackingTest, TotalMemoryUsageIncludesAllBuffers)
{
    auto const buffer1 = createBuffer(QualityPreset::Standard);
    auto const buffer2 = createBuffer(QualityPreset::Standard);

    manager().registerBuffer("buffer1", buffer1);
    manager().registerBuffer("buffer2", buffer2);

    size_t const totalUsage = manager().getTotalMemoryUsage();
    size_t const expectedUsage = buffer1->getMemoryUsageBytes() + buffer2->getMemoryUsageBytes();

    EXPECT_EQ(totalUsage, expectedUsage);
}

TEST_F(MemoryBudgetTrackingTest, GetBufferMemoryUsageReturnsCorrectValue)
{
    auto const buffer = createBuffer(QualityPreset::Standard);

    manager().registerBuffer("buffer1", buffer);

    // After registration, auto-quality adjustment may reconfigure the buffer.
    // The tracked usage must match the buffer's actual current size.
    EXPECT_EQ(manager().getBufferMemoryUsage("buffer1"), buffer->getMemoryUsageBytes());
}

TEST_F(MemoryBudgetTrackingTest, GetBufferMemoryUsageReturnsZeroForUnknownId)
{
    EXPECT_EQ(manager().getBufferMemoryUsage("unknown"), 0u);
}

TEST_F(MemoryBudgetTrackingTest, MemoryUsageStringFormatsCorrectly)
{
    auto const buffer = createBuffer(QualityPreset::Standard);
    manager().registerBuffer("buffer1", buffer);

    juce::String const usageStr = manager().getTotalMemoryUsageString();

    // Should contain KB or MB
    EXPECT_TRUE(usageStr.contains("KB") || usageStr.contains("MB"));
}

TEST_F(MemoryBudgetTrackingTest, UsagePercentCalculatedCorrectly)
{
    auto const buffer = createBuffer(QualityPreset::Standard);
    manager().registerBuffer("buffer1", buffer);

    float const percent = manager().getUsagePercent();

    EXPECT_GT(percent, 0.0f);
    EXPECT_LT(percent, 100.0f); // Single buffer shouldn't exceed budget
}

//==============================================================================
// Memory Snapshot Tests
//==============================================================================

class MemoryBudgetSnapshotTest : public MemoryBudgetManagerTestBase
{
};

TEST_F(MemoryBudgetSnapshotTest, SnapshotContainsCorrectBufferCount)
{
    auto const buffer1 = createBuffer();
    auto const buffer2 = createBuffer();

    manager().registerBuffer("buffer1", buffer1);
    manager().registerBuffer("buffer2", buffer2);

    auto const snapshot = manager().getMemorySnapshot();

    EXPECT_EQ(snapshot.numBuffers, 2);
}

TEST_F(MemoryBudgetSnapshotTest, SnapshotContainsPerBufferUsage)
{
    auto const buffer = createBuffer();
    manager().registerBuffer("buffer1", buffer);

    auto snapshot = manager().getMemorySnapshot();

    EXPECT_EQ(snapshot.perBufferUsage.size(), 1u);
    EXPECT_EQ(snapshot.perBufferUsage[0].id, "buffer1");
    EXPECT_GT(snapshot.perBufferUsage[0].memoryBytes, 0u);
}

TEST_F(MemoryBudgetSnapshotTest, SnapshotCalculatesUsagePercent)
{
    auto const buffer = createBuffer();
    manager().registerBuffer("buffer1", buffer);

    auto const snapshot = manager().getMemorySnapshot();

    EXPECT_GT(snapshot.usagePercent, 0.0f);
}

TEST_F(MemoryBudgetSnapshotTest, SnapshotDetectsOverBudget)
{
    // Create many buffers to potentially exceed budget
    CaptureQualityConfig smallBudgetConfig;
    smallBudgetConfig.memoryBudget.totalBudgetBytes = 1024; // Very small budget (1KB)
    manager().setGlobalConfig(smallBudgetConfig, 44100);

    auto const buffer = createBuffer();
    manager().registerBuffer("buffer1", buffer);

    auto const snapshot = manager().getMemorySnapshot();

    EXPECT_TRUE(snapshot.isOverBudget);
}

TEST_F(MemoryBudgetSnapshotTest, SnapshotEffectiveQualityUsesGlobalWhenAutoAdjustDisabled)
{
    CaptureQualityConfig config;
    config.qualityPreset = QualityPreset::Eco;
    config.autoAdjustQuality = false;
    manager().setGlobalConfig(config, 44100);

    auto const buffer = createBuffer(QualityPreset::High);
    manager().registerBuffer("buffer1", buffer);

    auto const snapshot = manager().getMemorySnapshot();

    EXPECT_EQ(snapshot.effectiveQuality, QualityPreset::Eco);
}

TEST_F(MemoryBudgetSnapshotTest, SnapshotEffectiveQualityUsesRecommendedWhenAutoAdjustEnabled)
{
    CaptureQualityConfig config;
    config.qualityPreset = QualityPreset::High;
    config.autoAdjustQuality = true;
    config.memoryBudget.totalBudgetBytes = 1024; // Force downshift from High.
    manager().setGlobalConfig(config, 44100);

    auto const buffer = createBuffer(QualityPreset::High);
    manager().registerBuffer("buffer1", buffer);

    auto const snapshot = manager().getMemorySnapshot();

    EXPECT_EQ(snapshot.effectiveQuality, manager().getRecommendedQuality());
}
