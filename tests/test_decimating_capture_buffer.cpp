/*
    MultiScoper - Decimating Capture Buffer Unit Tests
    Tests for decimation, anti-aliasing filter, and memory management
*/

#include "core/DecimatingCaptureBuffer.h"

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <numeric>

using namespace multiscoper;

//==============================================================================
// Decimation Filter Tests
//==============================================================================

class DecimationFilterTest : public ::testing::Test
{
protected:
    DecimationFilter filter;
};

TEST_F(DecimationFilterTest, DefaultConfigurationIsPassthrough)
{
    // Default filter (ratio 1) should pass signal through unchanged
    filter.configure(1, 44100.0);

    float const testSignal = 0.5f;
    float const output = filter.processSample(testSignal);

    // With ratio 1 and single coefficient, output should equal input
    EXPECT_FLOAT_EQ(output, testSignal);
}

TEST_F(DecimationFilterTest, IsActiveReturnsFalseForRatioOne)
{
    filter.configure(1, 44100.0);
    EXPECT_FALSE(filter.isActive());
}

TEST_F(DecimationFilterTest, IsActiveReturnsTrueForHigherRatios)
{
    filter.configure(2, 44100.0);
    EXPECT_TRUE(filter.isActive());
    EXPECT_EQ(filter.getDecimationRatio(), 2);

    filter.configure(8, 44100.0);
    EXPECT_TRUE(filter.isActive());
    EXPECT_EQ(filter.getDecimationRatio(), 8);
}

TEST_F(DecimationFilterTest, GetDecimationRatioReturnsConfiguredValue)
{
    filter.configure(4, 44100.0);
    EXPECT_EQ(filter.getDecimationRatio(), 4);

    filter.configure(16, 44100.0);
    EXPECT_EQ(filter.getDecimationRatio(), 16);
}

TEST_F(DecimationFilterTest, ResetClearsFilterState)
{
    filter.configure(4, 44100.0);

    // Process some samples to build up state
    for (int i = 0; i < 100; ++i)
        filter.processSample(1.0f);

    filter.reset();

    // After reset, processing DC should converge back to DC
    float dcOutput = 0.0f;
    for (int i = 0; i < 50; ++i)
        dcOutput = filter.processSample(0.0f);

    EXPECT_NEAR(dcOutput, 0.0f, 0.01f);
}

TEST_F(DecimationFilterTest, FilterAttenuatesHighFrequencies)
{
    // 4x decimation at 44100 Hz uses JUCE Kaiser window design
    filter.configure(4, 44100.0);

    // Generate high-frequency signal (near Nyquist of target rate)
    // At 4x decimation from 44100 -> 11025, Nyquist is 5512.5 Hz
    // Test with signal at 0.4 of source Nyquist = ~8820 Hz
    // This should be heavily attenuated

    float highFreqEnergy = 0.0f;
    float lowFreqEnergy = 0.0f;

    // High frequency test (alternating +1/-1 = Nyquist)
    filter.reset();
    for (int i = 0; i < 1000; ++i)
    {
        float const input = (i % 2 == 0) ? 1.0f : -1.0f;
        float const output = filter.processSample(input);
        highFreqEnergy += output * output;
    }

    // Low frequency test (DC signal = 1.0)
    filter.reset();
    for (int i = 0; i < 1000; ++i)
    {
        float const output = filter.processSample(1.0f);
        if (i > 50) // Skip initial transient
            lowFreqEnergy += output * output;
    }

    // High frequency should be significantly attenuated
    EXPECT_LT(highFreqEnergy, lowFreqEnergy * 0.1f);
}

// A scope reads levels off the captured trace, so the anti-aliasing filter must not
// change them: a 0.6 DC level read 0.622 (+0.3 dB) because the Kaiser-designed taps
// were used as designed, without normalising them to unity gain at DC.
TEST_F(DecimationFilterTest, PassesDcAtExactlyUnityGainForEveryRatioAndRate)
{
    for (const double rate : {44100.0, 48000.0, 88200.0, 96000.0, 192000.0})
    {
        for (const int ratio : {2, 3, 4, 8})
        {
            filter.configure(ratio, rate);
            float settled = 0.0f;
            for (int i = 0; i < 4000; ++i)
                settled = filter.processSample(0.6f);
            EXPECT_NEAR(settled, 0.6f, 1.0e-4f) << "ratio " << ratio << " at " << rate << " Hz";
        }
    }
}

TEST_F(DecimationFilterTest, KeepsTheLevelOfATonWellInsideThePassband)
{
    // 1 kHz is far below the 12 kHz output Nyquist of 2x decimation at 48 kHz
    filter.configure(2, 48000.0);
    constexpr double kHz = 1000.0;
    float peak = 0.0f;
    for (int i = 0; i < 9600; ++i)
    {
        const auto input = static_cast<float>(0.5 * std::sin(2.0 * std::numbers::pi * kHz * i / 48000.0));
        const float output = filter.processSample(input);
        if (i >= 4800) // past the filter's settling
            peak = std::max(peak, std::abs(output));
    }
    EXPECT_NEAR(peak, 0.5f, 0.5f * 0.0116f) << "within 0.1 dB";
}

// The decimator filters only the samples it keeps. Bug this catches: a delay line that
// loses or reorders inputs when it wraps, which shows only after more inputs than taps.
TEST_F(DecimationFilterTest, FiltersEveryInputLikeADirectConvolution)
{
    filter.configure(4, 48000.0);
    auto const tapCount = filter.getFilterOrder() + 1;

    // The impulse response is the filter's taps
    std::vector<float> taps;
    taps.push_back(filter.processSample(1.0f));
    for (size_t k = 1; k < tapCount; ++k)
        taps.push_back(filter.processSample(0.0f));
    filter.reset();

    juce::Random random(7);
    std::vector<float> input(tapCount * 5);
    for (auto& x : input)
        x = (random.nextFloat() * 2.0f) - 1.0f;

    for (size_t n = 0; n < input.size(); ++n)
    {
        double expected = 0.0;
        for (size_t k = 0; k < tapCount && k <= n; ++k)
            expected += static_cast<double>(taps[k]) * static_cast<double>(input[n - k]);
        ASSERT_NEAR(filter.processSample(input[n]), expected, 1e-5) << "input " << n << " of " << tapCount << " taps";
    }
}

TEST_F(DecimationFilterTest, KeepingEveryNthOutputMatchesFilteringEverySample)
{
    DecimationFilter fullRate;
    fullRate.configure(4, 48000.0);
    filter.configure(4, 48000.0);

    juce::Random random(11);
    for (int n = 1; n <= 4000; ++n)
    {
        float const x = (random.nextFloat() * 2.0f) - 1.0f;
        float const everySample = fullRate.processSample(x);
        filter.push(x);
        if (n % 4 == 0)
        {
            ASSERT_FLOAT_EQ(filter.output(), everySample) << "sample " << n;
        }
    }
}

TEST_F(DecimationFilterTest, GetFilterOrderReturnsPositiveForActiveFilter)
{
    filter.configure(4, 44100.0);
    EXPECT_GT(filter.getFilterOrder(), 0u);
}

TEST_F(DecimationFilterTest, GetMemoryUsageBytesReturnsPositive)
{
    filter.configure(4, 44100.0);
    EXPECT_GT(filter.getMemoryUsageBytes(), 0u);
}

//==============================================================================
// DecimatingCaptureBuffer Construction Tests
//==============================================================================

class DecimatingCaptureBufferConstructionTest : public ::testing::Test
{
protected:
    void SetUp() override {}
};

TEST_F(DecimatingCaptureBufferConstructionTest, DefaultConstructorUsesStandardQuality)
{
    DecimatingCaptureBuffer const buffer;

    EXPECT_EQ(buffer.getConfig().qualityPreset, QualityPreset::Standard);
    EXPECT_EQ(buffer.getCaptureRate(), CaptureRate::STANDARD);
}

TEST_F(DecimatingCaptureBufferConstructionTest, ConstructorWithConfigAppliesSettings)
{
    CaptureQualityConfig config;
    config.qualityPreset = QualityPreset::Eco;
    config.bufferDuration = BufferDuration::Short;

    DecimatingCaptureBuffer const buffer(config, 44100);

    EXPECT_EQ(buffer.getConfig().qualityPreset, QualityPreset::Eco);
    EXPECT_EQ(buffer.getCaptureRate(), CaptureRate::ECO);
    EXPECT_EQ(buffer.getSourceRate(), 44100);
}

TEST_F(DecimatingCaptureBufferConstructionTest, ConfigureChangesSettings)
{
    DecimatingCaptureBuffer buffer;

    CaptureQualityConfig newConfig;
    newConfig.qualityPreset = QualityPreset::High;
    newConfig.bufferDuration = BufferDuration::Long;

    // Use 88200 (exact 2x multiple of 44100) so integer decimation
    // yields exactly CaptureRate::HIGH after sourceRate / ratio
    buffer.configure(newConfig, 88200);

    EXPECT_EQ(buffer.getConfig().qualityPreset, QualityPreset::High);
    EXPECT_EQ(buffer.getCaptureRate(), CaptureRate::HIGH);
    EXPECT_EQ(buffer.getSourceRate(), 88200);
}

//==============================================================================
// Decimation Ratio Tests
//==============================================================================

class DecimatingBufferRatioTest : public ::testing::Test
{
protected:
    CaptureQualityConfig config;
};

TEST_F(DecimatingBufferRatioTest, EcoPresetAt44kHzGives4xDecimation)
{
    config.qualityPreset = QualityPreset::Eco;
    DecimatingCaptureBuffer const buffer(config, 44100);

    // 44100 / 11025 = 4
    EXPECT_EQ(buffer.getDecimationRatio(), 4);
}

TEST_F(DecimatingBufferRatioTest, StandardPresetAt44kHzGives2xDecimation)
{
    config.qualityPreset = QualityPreset::Standard;
    DecimatingCaptureBuffer const buffer(config, 44100);

    // 44100 / 22050 = 2
    EXPECT_EQ(buffer.getDecimationRatio(), 2);
}

TEST_F(DecimatingBufferRatioTest, HighPresetAt44kHzGivesNoDecimation)
{
    config.qualityPreset = QualityPreset::High;
    DecimatingCaptureBuffer const buffer(config, 44100);

    // 44100 / 44100 = 1
    EXPECT_EQ(buffer.getDecimationRatio(), 1);
}

TEST_F(DecimatingBufferRatioTest, UltraPresetGivesNoDecimation)
{
    config.qualityPreset = QualityPreset::Ultra;
    DecimatingCaptureBuffer const buffer(config, 192000);

    EXPECT_EQ(buffer.getDecimationRatio(), 1);
    EXPECT_EQ(buffer.getCaptureRate(), 192000);
}

TEST_F(DecimatingBufferRatioTest, EcoPresetAt192kHzGivesHighDecimation)
{
    config.qualityPreset = QualityPreset::Eco;
    DecimatingCaptureBuffer const buffer(config, 192000);

    // 192000 / 11025 ≈ 17
    EXPECT_EQ(buffer.getDecimationRatio(), 17);
}

//==============================================================================
// Write and Read Tests
//==============================================================================

class DecimatingBufferWriteReadTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        config.qualityPreset = QualityPreset::Standard;
        config.bufferDuration = BufferDuration::Medium;
        buffer = std::make_unique<DecimatingCaptureBuffer>(config, 44100);
    }

    CaptureQualityConfig config;
    std::unique_ptr<DecimatingCaptureBuffer> buffer;

    // Helper to create test audio buffer
    juce::AudioBuffer<float> createTestBuffer(int numSamples, int numChannels = 2, float frequency = 440.0f,
                                              float sampleRate = 44100.0f)
    {
        juce::AudioBuffer<float> audioBuffer(numChannels, numSamples);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* data = audioBuffer.getWritePointer(ch);
            for (int i = 0; i < numSamples; ++i)
            {
                float const t = static_cast<float>(i) / sampleRate;
                data[i] = std::sin(2.0f * juce::MathConstants<float>::pi * frequency * t);
            }
        }

        return audioBuffer;
    }
};

TEST_F(DecimatingBufferWriteReadTest, WriteIncreasesAvailableSamples)
{
    auto const audioBuffer = createTestBuffer(1024);
    CaptureFrameMetadata meta;
    meta.sampleRate = 44100.0;

    size_t const before = buffer->getAvailableSamples();
    buffer->write(audioBuffer, meta);
    size_t const after = buffer->getAvailableSamples();

    // With 2x decimation, 1024 samples becomes 512
    EXPECT_GT(after, before);
    EXPECT_NEAR(static_cast<double>(after - before), 512.0, 10.0);
}

TEST_F(DecimatingBufferWriteReadTest, ReadReturnsWrittenSamples)
{
    auto const audioBuffer = createTestBuffer(2048);
    CaptureFrameMetadata meta;
    meta.sampleRate = 44100.0;

    buffer->write(audioBuffer, meta);

    std::vector<float> output(1024);
    int const samplesRead = buffer->readBlocking(output.data(), 1024, 0);

    EXPECT_GT(samplesRead, 0);
}

TEST_F(DecimatingBufferWriteReadTest, DCSignalPreservedAfterDecimation)
{
    // Write DC signal (all 1.0)
    juce::AudioBuffer<float> dcBuffer(2, 4096);
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* data = dcBuffer.getWritePointer(ch);
        std::fill(data, data + 4096, 1.0f);
    }

    CaptureFrameMetadata meta;
    meta.sampleRate = 44100.0;
    buffer->write(dcBuffer, meta);

    // Read back
    std::vector<float> output(1024);
    int const samplesRead = buffer->readBlocking(output.data(), 1024, 0);

    // DC should be preserved (allow for filter warmup)
    float avgOutput = 0.0f;
    int validSamples = 0;
    for (int i = 100; i < samplesRead; ++i) // Skip initial transient
    {
        avgOutput += output[static_cast<size_t>(i)];
        validSamples++;
    }
    if (validSamples > 0)
        avgOutput /= static_cast<float>(validSamples);

    EXPECT_NEAR(avgOutput, 1.0f, 0.05f);
}

TEST_F(DecimatingBufferWriteReadTest, NoDecimationWithUltraPreset)
{
    config.qualityPreset = QualityPreset::Ultra;
    buffer = std::make_unique<DecimatingCaptureBuffer>(config, 44100);

    auto const audioBuffer = createTestBuffer(1024);
    CaptureFrameMetadata meta;
    meta.sampleRate = 44100.0;

    buffer->write(audioBuffer, meta);

    // No decimation, so all samples should be available
    EXPECT_GE(buffer->getAvailableSamples(), 1024u);
}

TEST_F(DecimatingBufferWriteReadTest, NoDecimationNormalizesMetadataSampleRateToCaptureRate)
{
    config.qualityPreset = QualityPreset::High; // 44.1kHz capture, no decimation at 44.1kHz source
    buffer = std::make_unique<DecimatingCaptureBuffer>(config, 44100);

    auto const audioBuffer = createTestBuffer(256);
    CaptureFrameMetadata meta;
    meta.sampleRate = 12345.0; // Deliberately mismatched upstream metadata
    meta.numChannels = 2;

    buffer->write(audioBuffer, meta);
    auto const latest = buffer->getLatestMetadata();

    EXPECT_DOUBLE_EQ(latest.sampleRate, static_cast<double>(buffer->getCaptureRate()));
    EXPECT_EQ(latest.numSamples, 256);
}

TEST_F(DecimatingBufferWriteReadTest, DecimationNormalizesMetadataSampleRateAndTimestampToCaptureDomain)
{
    config.qualityPreset = QualityPreset::Standard;
    buffer = std::make_unique<DecimatingCaptureBuffer>(config, 48000);

    auto const audioBuffer = createTestBuffer(480, 2, 440.0f, 48000.0f);
    CaptureFrameMetadata meta;
    meta.sampleRate = 48000.0;
    meta.numChannels = 2;
    meta.timestamp = 48000; // 1 second in source-rate timeline

    buffer->write(audioBuffer, meta);
    auto const latest = buffer->getLatestMetadata();

    EXPECT_EQ(buffer->getDecimationRatio(), 2);
    EXPECT_EQ(buffer->getCaptureRate(), 24000);
    EXPECT_DOUBLE_EQ(latest.sampleRate, 24000.0);
    EXPECT_EQ(latest.timestamp, 24000);
    EXPECT_EQ(latest.numSamples, 240);
}

// Anti-aliasing and decimation accuracy tests in test_decimating_capture_buffer_edge.cpp
