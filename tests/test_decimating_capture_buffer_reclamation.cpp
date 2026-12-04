/*
    MultiScoper - DecimatingCaptureBuffer reconfigure: what it keeps and what it frees

    A reconfigure that keeps the layout keeps the captured audio; one that changes it
    frees the replaced buffer as soon as no write or snapshot read is using it
    (grace-period reclamation, ADR-018).
*/

#include "core/DecimatingCaptureBuffer.h"

#include "helpers/ConcurrentCapture.h"

#include <atomic>
#include <cmath>
#include <gtest/gtest.h>
#include <memory>
#include <span>
#include <thread>
#include <vector>

using namespace multiscoper;

// Bug caught: replaced buffers were kept for 2 s and then until the next
// reconfigure, so a burst of reconfigures (instances loading) held hundreds of MB.
TEST(DecimatingBufferReclamationTest, ReconfigureFreesTheReplacedBufferWhenNothingIsUsingIt)
{
    CaptureQualityConfig largeConfig;
    largeConfig.qualityPreset = QualityPreset::Ultra;
    largeConfig.bufferDuration = BufferDuration::VeryLong;

    CaptureQualityConfig smallConfig;
    smallConfig.qualityPreset = QualityPreset::Eco;
    smallConfig.bufferDuration = BufferDuration::Short;

    DecimatingCaptureBuffer buffer(largeConfig, 44100);
    const DecimatingCaptureBuffer smallOnlyBuffer(smallConfig, 44100);
    ASSERT_GT(buffer.getMemoryUsageBytes(), smallOnlyBuffer.getMemoryUsageBytes());
    std::weak_ptr<SharedCaptureBuffer> const replaced = buffer.getInternalBuffer();

    buffer.configure(smallConfig, 44100);

    EXPECT_TRUE(replaced.expired()) << "no write or read was using it";
    EXPECT_EQ(buffer.getMemoryUsageBytes(), smallOnlyBuffer.getMemoryUsageBytes());
}

// Bug caught: every instance a host loaded reconfigured every other instance's
// buffer with unchanged settings, emptying what their scopes showed.
TEST(DecimatingBufferReclamationTest, ReconfigureThatKeepsTheLayoutKeepsTheCapturedAudio)
{
    CaptureQualityConfig config;
    config.qualityPreset = QualityPreset::Standard;
    config.bufferDuration = BufferDuration::Medium;
    DecimatingCaptureBuffer buffer(config, 48000);

    juce::AudioBuffer<float> audio(2, 4096);
    for (int ch = 0; ch < 2; ++ch)
        juce::FloatVectorOperations::fill(audio.getWritePointer(ch), 0.5f, audio.getNumSamples());
    buffer.write(audio, CaptureFrameMetadata{});
    size_t const captured = buffer.getAvailableSamples();
    ASSERT_GT(captured, 0u);
    auto const storage = buffer.getInternalBuffer();

    buffer.configure(config, 48000);
    CaptureQualityConfig budgetOnly = config; // budget settings do not size the buffer
    budgetOnly.autoAdjustQuality = !config.autoAdjustQuality;
    budgetOnly.memoryBudget.totalBudgetBytes *= 2;
    buffer.configure(budgetOnly, 48000);

    EXPECT_EQ(buffer.getInternalBuffer(), storage);
    EXPECT_EQ(buffer.getAvailableSamples(), captured);
    EXPECT_EQ(buffer.getConfig(), budgetOnly) << "the new settings still apply";

    buffer.configure(budgetOnly, 96000);
    EXPECT_NE(buffer.getInternalBuffer(), storage) << "a new rate is a new layout";
    EXPECT_EQ(buffer.getAvailableSamples(), 0u);
    EXPECT_EQ(buffer.getSourceRate(), 96000);
    EXPECT_EQ(buffer.getCaptureRate() * buffer.getDecimationRatio(), 96000);
}

// Bug caught: a replaced buffer freed while the audio thread (or a lock-free
// snapshot reader) still writes or reads through it; and, the other way, replaced
// buffers piling up while audio flows.
TEST(DecimatingBufferReclamationTest, ReconfiguringWhileAudioFlowsKeepsNothingOnceItStops)
{
    auto buffer = std::make_shared<DecimatingCaptureBuffer>();

    std::atomic<bool> running{true};
    std::atomic<int> writeCount{0};
    std::atomic<int> snapshotCount{0};
    std::atomic<int> badSamples{0};

    std::thread audioThread([&] {
        juce::AudioBuffer<float> audioBuf(2, 256);
        for (int ch = 0; ch < 2; ++ch)
            juce::FloatVectorOperations::fill(audioBuf.getWritePointer(ch), 0.3f, audioBuf.getNumSamples());

        CaptureFrameMetadata const meta{};
        while (running.load(std::memory_order_relaxed))
        {
            buffer->write(audioBuf, meta);
            writeCount.fetch_add(1, std::memory_order_relaxed);
        }
    });
    std::thread snapshotReader([&] {
        std::vector<float> samples(512);
        while (running.load(std::memory_order_relaxed))
        {
            if (auto const read = buffer->readSnapshot(std::span<float>(samples), 0))
                for (int i = 0; i < *read; ++i)
                    if (!std::isfinite(samples[static_cast<size_t>(i)]) ||
                        std::abs(samples[static_cast<size_t>(i)]) > 1.0f)
                        badSamples.fetch_add(1, std::memory_order_relaxed);
            snapshotCount.fetch_add(1, std::memory_order_relaxed);
        }
    });

    // At least 30 reconfigures, and on until audio and snapshots have run through them.
    constexpr int kMinEach = 50;
    CaptureQualityConfig cfg;
    int i = 0;
    test::repeatAlongside(
        30,
        [&] {
            return writeCount.load(std::memory_order_relaxed) > kMinEach &&
                   snapshotCount.load(std::memory_order_relaxed) > kMinEach;
        },
        [&] {
            cfg.qualityPreset = (i % 2 == 0) ? QualityPreset::Eco : QualityPreset::Ultra;
            cfg.bufferDuration = (i % 3 == 0) ? BufferDuration::Short : BufferDuration::Long;
            buffer->configure(cfg, (i % 2 == 0) ? 44100 : 96000);
            ++i;
        },
        test::inMilliseconds(10'000));

    running.store(false, std::memory_order_relaxed);
    audioThread.join();
    snapshotReader.join();

    EXPECT_GT(writeCount.load(), kMinEach);
    EXPECT_GT(snapshotCount.load(), kMinEach);
    EXPECT_EQ(badSamples.load(), 0);

    // Whatever a stalled access left behind goes with the next reconfigure
    cfg.qualityPreset = QualityPreset::Standard;
    cfg.bufferDuration = BufferDuration::Medium;
    buffer->configure(cfg, 48000);
    EXPECT_EQ(buffer->getMemoryUsageBytes(), DecimatingCaptureBuffer(cfg, 48000).getMemoryUsageBytes())
        << "only the current buffer is held";
}
