/*
    MultiScoper Test Harness - Audio Generator Implementation
*/

#include "TestAudioGenerator.h"

#include <cmath>

namespace multiscoper::test
{

namespace
{

/// Gain of the right channel relative to the left, which always carries the tone.
float rightChannelGain(StereoImage image)
{
    switch (image)
    {
        case StereoImage::AntiPhase:
            return -1.0f;
        case StereoImage::LeftOnly:
            return 0.0f;
        case StereoImage::Mono:
            break;
    }
    return 1.0f;
}

} // namespace

TestAudioGenerator::TestAudioGenerator() : rng_(std::random_device{}()) {}

void TestAudioGenerator::prepare(double sampleRate)
{
    // Guard against invalid sample rate
    const double sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    sampleRate_.store(sr, std::memory_order_relaxed);
    phaseIncrement_.store(frequency_.load() / sr, std::memory_order_relaxed);
    reset();
}

void TestAudioGenerator::generateBlock(juce::AudioBuffer<float>& buffer)
{
    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    const float amp = amplitude_.load();
    const Waveform wf = waveform_.load();
    const int burst = burstSamples_.load();
    const StereoImage image = stereoImage_.load();
    const float rightGain = rightChannelGain(image);
    const bool tonal = wf != Waveform::Noise && wf != Waveform::Silence;

    // Update phase increment in case frequency changed (sampleRate_ validated in prepare()).
    // Snapshot the atomic into a local so the per-sample loop below doesn't reload.
    if (restartPending_.exchange(false, std::memory_order_acq_rel))
    {
        phase_ = 0.0;
        burstCounter_ = 0;
    }

    const double sr = sampleRate_.load(std::memory_order_relaxed);
    double phaseInc = phaseIncrement_.load(std::memory_order_relaxed);
    if (sr > 0.0)
    {
        phaseInc = frequency_.load() / sr;
        phaseIncrement_.store(phaseInc, std::memory_order_relaxed);
    }

    for (int sample = 0; sample < numSamples; ++sample)
    {
        const float value = nextGatedSample(amp, burst);

        // Left carries the tone; the right channel follows the stereo image
        for (int ch = 0; ch < numChannels; ++ch)
            buffer.setSample(ch, sample, ch == 1 ? value * rightGain : value);

        // Advance phase (for tonal waveforms) using the snapshotted
        // phaseInc — avoids per-sample atomic loads.
        if (tonal)
            advancePhase(phaseInc);
    }
}

float TestAudioGenerator::nextGatedSample(float amplitude, int burstLength)
{
    // A burst sounds for burstLength samples after each restart, then stays silent
    bool const sounding = burstLength <= 0 || burstCounter_ < burstLength;
    generating_.store(sounding);
    if (!sounding)
        return 0.0f;
    if (burstLength > 0)
        ++burstCounter_;
    return generateSample() * amplitude;
}

void TestAudioGenerator::advancePhase(double increment)
{
    phase_ += increment;
    if (phase_ >= 1.0)
        phase_ -= 1.0;
}

float TestAudioGenerator::generateSample()
{
    const Waveform wf = waveform_.load();

    switch (wf)
    {
        case Waveform::Sine:
            return static_cast<float>(std::sin(phase_ * 2.0 * juce::MathConstants<double>::pi));

        case Waveform::Square:
            return phase_ < 0.5 ? 1.0f : -1.0f;

        case Waveform::Saw:
            return static_cast<float>(2.0 * phase_ - 1.0);

        case Waveform::Triangle:
        {
            if (phase_ < 0.25)
                return static_cast<float>(4.0 * phase_);
            if (phase_ < 0.75)
                return static_cast<float>(2.0 - 4.0 * phase_);
            return static_cast<float>(4.0 * phase_ - 4.0);
        }

        case Waveform::Noise:
            return noiseDist_(rng_);

        case Waveform::Dc:
            return 1.0f;

        case Waveform::Silence:
        default:
            return 0.0f;
    }
}

void TestAudioGenerator::setWaveform(Waveform type) { waveform_.store(type); }

void TestAudioGenerator::setFrequency(float hz)
{
    // Allow LFO rates (sub-audio frequencies) for test visualization
    frequency_.store(juce::jlimit(0.01f, 20000.0f, hz));
    // Guard against division by zero if prepare() wasn't called
    const double sr = sampleRate_.load(std::memory_order_relaxed);
    if (sr > 0.0)
        phaseIncrement_.store(frequency_.load() / sr, std::memory_order_relaxed);
}

void TestAudioGenerator::setAmplitude(float gain) { amplitude_.store(juce::jlimit(0.0f, 1.0f, gain)); }

void TestAudioGenerator::setBurstSamples(int samples)
{
    burstSamples_.store(std::max(0, samples));
    // A new burst (or leaving burst mode) starts sounding at the next block.
    restartPending_.store(true, std::memory_order_release);
    generating_.store(true);
}

void TestAudioGenerator::reset()
{
    restartPending_.store(true, std::memory_order_release);
    generating_.store(true);
}

juce::String TestAudioGenerator::waveformToString(Waveform wf)
{
    switch (wf)
    {
        case Waveform::Sine:
            return "sine";
        case Waveform::Square:
            return "square";
        case Waveform::Saw:
            return "saw";
        case Waveform::Triangle:
            return "triangle";
        case Waveform::Noise:
            return "noise";
        case Waveform::Silence:
            return "silence";
        case Waveform::Dc:
            return "dc";
        default:
            return "unknown";
    }
}

std::optional<Waveform> TestAudioGenerator::stringToWaveform(const juce::String& str)
{
    for (auto const wf : {Waveform::Sine, Waveform::Square, Waveform::Saw, Waveform::Triangle, Waveform::Noise,
                          Waveform::Silence, Waveform::Dc})
        if (str.equalsIgnoreCase(waveformToString(wf)))
            return wf;
    return std::nullopt;
}

std::optional<StereoImage> TestAudioGenerator::stringToStereoImage(const juce::String& str)
{
    auto const lower = str.toLowerCase();
    if (lower == "mono")
        return StereoImage::Mono;
    if (lower == "antiphase")
        return StereoImage::AntiPhase;
    if (lower == "leftonly")
        return StereoImage::LeftOnly;
    return std::nullopt;
}

} // namespace multiscoper::test
