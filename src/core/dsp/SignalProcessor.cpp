/*
    MultiScoper - Signal Processor Implementation
*/

#include "core/dsp/SignalProcessor.h"

#include <algorithm>
#include <cmath>
#include <utility>

// Cross-compiler restrict qualifier. MSVC does not recognize GCC/Clang's
// double-underscore spelling; this TU-scoped macro resolves to the correct
// keyword per compiler (kept local since no other TU currently needs it).
#ifdef _MSC_VER
    #define MULTISCOPER_RESTRICT __restrict
#elif defined(__GNUC__) || defined(__clang__)
    #define MULTISCOPER_RESTRICT __restrict__
#else
    #define MULTISCOPER_RESTRICT
#endif

namespace multiscoper
{
namespace
{
void resetOutput(ProcessedSignal& output)
{
    output.channel1.clear();
    output.channel2.clear();
    output.numSamples = 0;
    output.isStereo = false;
}
} // namespace

void SignalProcessor::process(std::span<const float> leftChannel, std::span<const float> rightChannel,
                              ProcessingMode mode, ProcessedSignal& output) const
{
    // Validate input
    if (leftChannel.empty())
    {
        resetOutput(output);
        return;
    }

    // If right channel is provided, ensure size matches left
    // If mismatch, use minimum size (or treat as mono if right is empty)

    switch (mode)
    {
        case ProcessingMode::FullStereo:
        case ProcessingMode::Goniometer: // Plotted as L/R pairs; a mono source duplicates left
            processFullStereo(leftChannel, rightChannel, output);
            break;

        case ProcessingMode::Mono:
            processMono(leftChannel, rightChannel, output);
            break;

        case ProcessingMode::Mid:
            processMid(leftChannel, rightChannel, output);
            break;

        case ProcessingMode::Side:
            processSide(leftChannel, rightChannel, output);
            break;

        case ProcessingMode::Left:
            processLeft(leftChannel, output);
            break;

        case ProcessingMode::Right:
            if (rightChannel.empty())
                processLeft(leftChannel, output);
            else
                processRight(rightChannel, output);
            break;

        default:
            // Unknown processing mode - fallback to mono for safety
            jassertfalse; // Catch in debug builds
            processMono(leftChannel, rightChannel, output);
            break;
    }
}

void SignalProcessor::process(const juce::AudioBuffer<float>& input, ProcessingMode mode, ProcessedSignal& output) const
{
    // Handle empty buffer case
    if (input.getNumChannels() == 0 || input.getNumSamples() == 0)
    {
        resetOutput(output);
        return;
    }

    // Construct spans from buffer
    std::span<const float> const left(input.getReadPointer(0), static_cast<size_t>(input.getNumSamples()));
    std::span<const float> right;

    if (input.getNumChannels() > 1)
    {
        right = std::span<const float>(input.getReadPointer(1), static_cast<size_t>(input.getNumSamples()));
    }

    process(left, right, mode, output);
}

void SignalProcessor::processFullStereo(std::span<const float> left, std::span<const float> right,
                                        ProcessedSignal& output) const
{
    int const numSamples = static_cast<int>(left.size());
    output.resize(numSamples, true);

    std::ranges::copy(left, output.channel1.begin());

    if (!right.empty())
    {
        // Ensure right has enough samples, copy available
        size_t const copyCount = std::min(right.size(), static_cast<size_t>(numSamples));
        std::copy(right.begin(), right.begin() + static_cast<std::ptrdiff_t>(copyCount), output.channel2.begin());

        // Fill remaining with silence if right is shorter (unlikely in normal usage)
        if (std::cmp_less(copyCount, numSamples))
        {
            std::fill(output.channel2.begin() + static_cast<std::ptrdiff_t>(copyCount), output.channel2.end(), 0.0f);
        }
    }
    else
    {
        // Mono source: duplicate left to right
        std::ranges::copy(left, output.channel2.begin());
    }
}

void SignalProcessor::processMono(std::span<const float> left, std::span<const float> right,
                                  ProcessedSignal& output) const
{
    int const numSamples = static_cast<int>(left.size());
    output.resize(numSamples, false);

    float* MULTISCOPER_RESTRICT out = output.channel1.data();
    const float* MULTISCOPER_RESTRICT lp = left.data();
    auto const n = static_cast<size_t>(numSamples);

    // Hoist loop-invariant branch outside the loop so the body has no data
    // dependencies that block SIMD auto-vectorization.  Measured: the inner
    // branch + bounds check kept Mono/Mid/Side ~3.6× slower than FullStereo
    // (see logs/perf/baseline_20260417.json).
    if (right.size() >= n)
    {
        const float* MULTISCOPER_RESTRICT rp = right.data();
        for (size_t i = 0; i < n; ++i)
            out[i] = (lp[i] + rp[i]) * 0.5f;
    }
    else if (!right.empty())
    {
        // Uncommon: right is shorter than left.  Straight portion, then mono-fold tail.
        const size_t common = right.size();
        const float* MULTISCOPER_RESTRICT rp = right.data();
        for (size_t i = 0; i < common; ++i)
            out[i] = (lp[i] + rp[i]) * 0.5f;
        for (size_t i = common; i < n; ++i)
            out[i] = lp[i]; // mono-fold: mean of (l, l) = l
    }
    else
    {
        // No right channel: duplicate-mix collapses to identity on left.
        for (size_t i = 0; i < n; ++i)
            out[i] = lp[i];
    }
}

void SignalProcessor::processMid(std::span<const float> left, std::span<const float> right,
                                 ProcessedSignal& output) const
{
    // Mid = (L+R)/2 - identical to mono
    processMono(left, right, output);
}

void SignalProcessor::processSide(std::span<const float> left, std::span<const float> right,
                                  ProcessedSignal& output) const
{
    int const numSamples = static_cast<int>(left.size());
    output.resize(numSamples, false);

    float* MULTISCOPER_RESTRICT out = output.channel1.data();
    const float* MULTISCOPER_RESTRICT lp = left.data();
    auto const n = static_cast<size_t>(numSamples);

    // See processMono for rationale on hoisting the branch.
    if (right.size() >= n)
    {
        const float* MULTISCOPER_RESTRICT rp = right.data();
        for (size_t i = 0; i < n; ++i)
            out[i] = (lp[i] - rp[i]) * 0.5f;
    }
    else if (!right.empty())
    {
        const size_t common = right.size();
        const float* MULTISCOPER_RESTRICT rp = right.data();
        for (size_t i = 0; i < common; ++i)
            out[i] = (lp[i] - rp[i]) * 0.5f;
        for (size_t i = common; i < n; ++i)
            out[i] = 0.0f; // side of duplicate-mono is 0
    }
    else
    {
        // No right channel: side of (l, l) = 0
        std::fill_n(out, n, 0.0f);
    }
}

void SignalProcessor::processLeft(std::span<const float> left, ProcessedSignal& output) const
{
    int const numSamples = static_cast<int>(left.size());
    output.resize(numSamples, false);
    std::ranges::copy(left, output.channel1.begin());
}

void SignalProcessor::processRight(std::span<const float> right, ProcessedSignal& output) const
{
    if (right.empty())
    {
        resetOutput(output);
        return;
    }

    int const numSamples = static_cast<int>(right.size());
    output.resize(numSamples, false);
    std::ranges::copy(right, output.channel1.begin());
}

float SignalProcessor::calculateCorrelation(std::span<const float> leftChannel, std::span<const float> rightChannel)
{
    if (leftChannel.empty() || rightChannel.empty())
        return 0.0f;

    size_t const numSamples = std::min(leftChannel.size(), rightChannel.size());
    if (numSamples < 2)
        return 0.0f;

    double sumL = 0.0;
    double sumR = 0.0;
    double sumLR = 0.0;
    double sumL2 = 0.0;
    double sumR2 = 0.0;

    for (size_t i = 0; i < numSamples; ++i)
    {
        double const l = leftChannel[i];
        double const r = rightChannel[i];

        sumL += l;
        sumR += r;
        sumLR += l * r;
        sumL2 += l * l;
        sumR2 += r * r;
    }

    auto const n = static_cast<double>(numSamples);
    double const numerator = (n * sumLR) - (sumL * sumR);

    // Calculate the argument for sqrt, checking for negative values due to floating point errors
    double const sqrtArg = ((n * sumL2) - (sumL * sumL)) * ((n * sumR2) - (sumR * sumR));
    if (sqrtArg <= 0.0)
        return 0.0f;

    double const denominator = std::sqrt(sqrtArg);

    // Check for very small denominator or NaN
    if (!std::isfinite(denominator) || denominator < 1e-10)
        return 0.0f;

    return static_cast<float>(numerator / denominator);
}

float SignalProcessor::calculatePeak(std::span<const float> samples)
{
    if (samples.empty())
        return 0.0f;

    float peak = 0.0f;
    for (float const sample : samples)
    {
        float const absVal = std::abs(sample);
        if (absVal > peak) // NOLINT(readability-use-std-min-max) — NaN-safe: std::max propagates NaN
            peak = absVal;
    }
    return peak;
}

float SignalProcessor::calculateRMS(std::span<const float> samples)
{
    if (samples.empty())
        return 0.0f;

    // NaN-safe accumulation: a single NaN sample would poison sumSquares
    // via NaN*NaN=NaN → sqrt(NaN)=NaN, producing "nan" in the UI's RMS
    // label. Peak already filters NaN via absVal > peak (always false).
    // Match that contract here so mixed-thread capture buffers, malformed
    // test injections, and denormals-flushed-to-NaN paths all produce a
    // finite RMS without leaking NaN into the UI or auto-scale logic.
    double sumSquares = 0.0;
    for (float const sample : samples)
    {
        float const s = std::isfinite(sample) ? sample : 0.0f;
        sumSquares += static_cast<double>(s) * static_cast<double>(s);
    }
    return static_cast<float>(std::sqrt(sumSquares / static_cast<double>(samples.size())));
}

void SignalProcessor::upsample(std::span<const float> input, std::span<float> output)
{
    if (input.empty())
    {
        std::ranges::fill(output, 0.0f);
        return;
    }
    if (input.size() == 1)
    {
        std::ranges::fill(output, input[0]);
        return;
    }
    if (output.size() == 1)
    {
        output[0] = input[input.size() / 2];
        return;
    }

    double const scale = static_cast<double>(input.size() - 1) / static_cast<double>(output.size() - 1);
    for (size_t i = 0; i < output.size(); ++i)
    {
        double const pos = static_cast<double>(i) * scale;
        auto const idx0 = static_cast<size_t>(pos);
        size_t const idx1 = std::min(idx0 + 1, input.size() - 1);
        auto const frac = static_cast<float>(pos - static_cast<double>(idx0));
        output[i] = (input[idx0] * (1.0f - frac)) + (input[idx1] * frac);
    }
}

void SignalProcessor::decimate(std::span<const float> input, std::span<float> output, bool preservePeaks)
{
    if (input.empty() || output.empty())
        return;

    if (input.size() <= output.size())
    {
        upsample(input, output);
        return;
    }

    float const samplesPerOutput = static_cast<float>(input.size()) / static_cast<float>(output.size());

    for (size_t i = 0; i < output.size(); ++i)
    {
        auto const startIdx = static_cast<size_t>(static_cast<float>(i) * samplesPerOutput);
        size_t const endIdx = std::min(static_cast<size_t>(static_cast<float>(i + 1) * samplesPerOutput), input.size());

        if (preservePeaks)
        {
            float maxVal = 0.0f;
            float maxSample = 0.0f;
            for (size_t j = startIdx; j < endIdx; ++j)
            {
                float const absVal = std::abs(input[j]);
                if (absVal > maxVal)
                {
                    maxVal = absVal;
                    maxSample = input[j];
                }
            }
            output[i] = maxSample;
        }
        else
        {
            double sum = 0.0;
            size_t const count = endIdx - startIdx;
            for (size_t j = startIdx; j < endIdx; ++j)
                sum += static_cast<double>(input[j]);
            output[i] = count > 0 ? static_cast<float>(sum / static_cast<double>(count)) : 0.0f;
        }
    }
}

// AdaptiveDecimator implementation

void AdaptiveDecimator::setDisplayWidth(int widthPixels)
{
    displayWidth_ = std::max(1, widthPixels);
    targetSamples_ = displayWidth_ * 2; // 2 samples per pixel for good visual quality
}

void AdaptiveDecimator::process(std::span<const float> input, std::vector<float>& output) const
{
    output.resize(static_cast<size_t>(targetSamples_));
    // Wrap output vector in span
    std::span<float> const outSpan(output.data(), output.size());
    SignalProcessor::decimate(input, outSpan, true);
}

void AdaptiveDecimator::processWithEnvelope(std::span<const float> input, std::vector<float>& minEnvelope,
                                            std::vector<float>& maxEnvelope) const
{
    minEnvelope.resize(static_cast<size_t>(displayWidth_));
    maxEnvelope.resize(static_cast<size_t>(displayWidth_));

    if (input.empty())
    {
        std::ranges::fill(minEnvelope, 0.0f);
        std::ranges::fill(maxEnvelope, 0.0f);
        return;
    }

    size_t const inputLength = input.size();
    float const samplesPerPixel = static_cast<float>(inputLength) / static_cast<float>(displayWidth_);

    for (int i = 0; i < displayWidth_; ++i)
    {
        auto const startIdx = static_cast<size_t>(static_cast<float>(i) * samplesPerPixel);
        auto endIdx = static_cast<size_t>(static_cast<float>(i + 1) * samplesPerPixel);
        endIdx = std::min(endIdx, inputLength);

        if (startIdx >= endIdx) // Should not happen if calculation is correct
        {
            minEnvelope[static_cast<size_t>(i)] = 0.0f;
            maxEnvelope[static_cast<size_t>(i)] = 0.0f;
            continue;
        }

        float minVal = input[startIdx];
        float maxVal = input[startIdx];

        for (size_t j = startIdx + 1; j < endIdx; ++j)
        {
            minVal = std::min(minVal, input[j]);
            maxVal = std::max(maxVal, input[j]);
        }

        minEnvelope[static_cast<size_t>(i)] = minVal;
        maxEnvelope[static_cast<size_t>(i)] = maxVal;
    }
}

} // namespace multiscoper
