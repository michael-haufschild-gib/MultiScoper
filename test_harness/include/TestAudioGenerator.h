/*
    MultiScoper Test Harness - Audio Generator
    Generates test waveforms for simulating DAW audio
*/

#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <optional>
#include <random>

namespace multiscoper::test
{

enum class Waveform
{
    Sine,
    Square,
    Saw,
    Triangle,
    Noise,
    Silence,
    Dc // A constant level at the amplitude: reads the same at every sample the scope draws
};

/// How the right channel relates to the left (the generator's tone is always on the left).
enum class StereoImage
{
    Mono,      // R = L
    AntiPhase, // R = -L (polarity flip: cancels in mono)
    LeftOnly   // R = silence
};

/**
 * Generates test audio waveforms for E2E testing.
 * Thread-safe for real-time audio callback use.
 */
class TestAudioGenerator
{
public:
    TestAudioGenerator();
    ~TestAudioGenerator() = default;

    /**
     * Prepare the generator for a given sample rate
     */
    void prepare(double sampleRate);

    /**
     * Generate audio into the provided buffer
     */
    void generateBlock(juce::AudioBuffer<float>& buffer);

    /**
     * Set the waveform type
     */
    void setWaveform(Waveform type);
    Waveform getWaveform() const { return waveform_.load(); }

    /**
     * Set frequency in Hz (for tonal waveforms)
     */
    void setFrequency(float hz);
    float getFrequency() const { return frequency_.load(); }

    /**
     * Set amplitude (0.0 to 1.0)
     */
    void setAmplitude(float gain);
    float getAmplitude() const { return amplitude_.load(); }

    void setStereoImage(StereoImage image) { stereoImage_.store(image); }
    StereoImage getStereoImage() const { return stereoImage_.load(); }
    /// "mono" | "antiphase" | "leftonly"; nothing for any other name.
    static std::optional<StereoImage> stringToStereoImage(const juce::String& str);

    /**
     * Enable burst mode - generate for N samples then silence
     * Set to 0 to disable burst mode (continuous generation)
     */
    void setBurstSamples(int samples);

    /**
     * Reset phase and burst counter
     */
    void reset();

    /**
     * Check if currently generating (not in post-burst silence)
     */
    bool isGenerating() const { return generating_.load(); }

    /**
     * Convert waveform enum to string
     */
    static juce::String waveformToString(Waveform wf);

    /**
     * Convert a waveform name (as waveformToString gives it, any case) to the enum;
     * nothing for an unknown name, so a typo is an error rather than silence.
     */
    static std::optional<Waveform> stringToWaveform(const juce::String& str);

private:
    float generateSample();
    /// The next sample at @p amplitude, or silence once a burst of @p burstLength samples has played (0 = no burst).
    float nextGatedSample(float amplitude, int burstLength);
    /// Moves the phase on by @p increment cycles, wrapping into [0, 1).
    void advancePhase(double increment);

    std::atomic<Waveform> waveform_{Waveform::Sine};
    std::atomic<float> frequency_{440.0f};
    std::atomic<float> amplitude_{0.8f};
    std::atomic<StereoImage> stereoImage_{StereoImage::Mono};
    std::atomic<int> burstSamples_{0};
    std::atomic<bool> generating_{true};

    // sampleRate_ and phaseIncrement_ are read on the audio thread by
    // generateBlock and written on the message thread by prepare() /
    // setFrequency(). Plain doubles would be a data race per the C++
    // memory model (even though aligned 64-bit loads/stores are atomic
    // on x86 and ARM64 in practice). Use std::atomic<double> to match
    // the header's documented "thread-safe for real-time audio" contract.
    std::atomic<double> sampleRate_{44100.0};
    std::atomic<double> phaseIncrement_{0.0};

    // phase_ and burstCounter_ belong to the audio thread. reset() and
    // setBurstSamples() (message thread) only raise restartPending_; the
    // next generateBlock() applies it, so the two never race.
    std::atomic<bool> restartPending_{false};
    double phase_ = 0.0;
    int burstCounter_ = 0;

    // For noise generation
    std::mt19937 rng_;
    std::uniform_real_distribution<float> noiseDist_{-1.0f, 1.0f};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TestAudioGenerator)
};

} // namespace multiscoper::test
