/*
    MultiScoper - Waveform Presenter Implementation
*/

#include "ui/panels/WaveformPresenter.h"

#include "core/SharedCaptureBuffer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace multiscoper
{

WaveformPresenter::WaveformPresenter() {}

void WaveformPresenter::setCaptureBuffer(std::shared_ptr<IAudioBuffer> buffer) { captureBuffer_ = std::move(buffer); }

void WaveformPresenter::setFrozenSource(std::shared_ptr<IAudioBuffer> frozen) { frozenSource_ = std::move(frozen); }

void WaveformPresenter::setProcessingMode(ProcessingMode mode) { processingMode_ = mode; }

void WaveformPresenter::setDisplaySamples(int samples) { displaySamples_ = std::max(64, samples); }

void WaveformPresenter::setGainDb(float dB)
{
    dB = juce::jlimit(-60.0f, 24.0f, dB);
    gainLinear_ = std::pow(10.0f, dB / 20.0f);
}

void WaveformPresenter::setAutoScale(bool enabled) { autoScale_ = enabled; }

void WaveformPresenter::setDisplayWidth(int width) { decimator_.setDisplayWidth(width); }

void WaveformPresenter::requestRestartAtTimestamp(int64_t timelineSampleTimestamp)
{
    restartTimelineSample_ = timelineSampleTimestamp;
}

void WaveformPresenter::setTrigger(const DisplayTriggerSettings& settings)
{
    trigger_ = settings;
    if (!trigger_.enabled)
        frameTriggered_ = false;
}

std::pair<int, bool> WaveformPresenter::resolveRequestedSamples()
{
    if (!restartTimelineSample_.has_value())
        return {displaySamples_, false};

    const auto metadata = source()->getLatestMetadata();
    if (*restartTimelineSample_ <= 0)
    {
        *restartTimelineSample_ = metadata.timestamp + static_cast<int64_t>(juce::jmax(0, metadata.numSamples));
    }

    const int64_t frameEndSample = metadata.timestamp + static_cast<int64_t>(juce::jmax(0, metadata.numSamples));
    const int64_t availableSinceRestart = frameEndSample - *restartTimelineSample_;

    if (availableSinceRestart <= 0)
        return {0, false};

    if (availableSinceRestart < static_cast<int64_t>(displaySamples_))
        return {juce::jlimit(1, displaySamples_, static_cast<int>(availableSinceRestart)), true};

    restartTimelineSample_.reset();
    return {displaySamples_, false};
}

WaveformPresenter::ReadResult WaveformPresenter::readAndPadSamples(int requestedSamples, bool padTrailingSilence)
{
    // Triggered frames read more than one display window, so size for whichever is larger.
    const auto scratchSize = static_cast<size_t>(std::max(displaySamples_, requestedSamples));
    if (scratchBufferLeft_.size() != scratchSize)
        scratchBufferLeft_.resize(scratchSize);

    if (scratchBufferRight_.size() != scratchSize)
        scratchBufferRight_.resize(scratchSize);

    // Use the multi-channel read to guarantee cross-channel epoch consistency.
    // The per-channel read() validates epochs independently, which can yield
    // L/R data from different write epochs under concurrent audio writes.
    // stereoScratch_ is a member so we avoid a per-call allocation; grow it
    // only when requestedSamples exceeds the current capacity (the buffer
    // never shrinks).
    if (stereoScratch_.getNumSamples() < requestedSamples)
        stereoScratch_.setSize(2, requestedSamples, /*keepExistingContent=*/false,
                               /*clearExtraSpace=*/false, /*avoidReallocating=*/false);

    // UI/message-thread path: use blocking variant for cross-channel consistency.
    int samplesRead = source()->readBlocking(stereoScratch_, requestedSamples);

    if (samplesRead <= 0)
        return {};

    // Copy from the epoch-consistent stereoScratch_ into our scratch buffers
    std::memcpy(scratchBufferLeft_.data(), stereoScratch_.getReadPointer(0),
                static_cast<size_t>(samplesRead) * sizeof(float));

    // A mono source writes only channel 0; channel 1 then holds silence, or audio left
    // over from an earlier stereo layout. Leave it unread so mono views treat the
    // source as mono (Side = 0, Mid = L, Stereo/Goniometer duplicate L).
    const bool sourceIsStereo = source()->getLatestMetadata().numChannels > 1;
    int samplesReadRight = 0;
    if (sourceIsStereo && stereoScratch_.getNumChannels() > 1)
    {
        std::memcpy(scratchBufferRight_.data(), stereoScratch_.getReadPointer(1),
                    static_cast<size_t>(samplesRead) * sizeof(float));
        samplesReadRight = samplesRead;
    }

    if (padTrailingSilence && samplesRead < displaySamples_)
    {
        std::fill(scratchBufferLeft_.begin() + samplesRead, scratchBufferLeft_.begin() + displaySamples_, 0.0f);
        std::fill(scratchBufferRight_.begin() + samplesRead, scratchBufferRight_.begin() + displaySamples_, 0.0f);
        samplesRead = displaySamples_;
    }

    // Apply gain
    if (std::abs(gainLinear_ - 1.0f) > 1e-6f)
    {
        for (int i = 0; i < samplesRead; ++i)
        {
            scratchBufferLeft_[static_cast<size_t>(i)] *= gainLinear_;
            scratchBufferRight_[static_cast<size_t>(i)] *= gainLinear_;
        }
    }

    return {.samplesRead = samplesRead, .rightChannelRead = samplesReadRight};
}

void WaveformPresenter::processSamples(int samplesRead, int samplesReadRight)
{
    std::span<const float> const leftSpan(scratchBufferLeft_.data(), static_cast<size_t>(samplesRead));
    std::span<const float> rightSpan;
    if (samplesReadRight > 0)
        rightSpan = std::span<const float>(scratchBufferRight_.data(), static_cast<size_t>(samplesRead));

    signalProcessor_.process(leftSpan, rightSpan, processingMode_, processedSignal_);
}

int WaveformPresenter::resolveTriggeredReadSize() const
{
    const int search = juce::jlimit(kMinTriggerSearchSamples, kMaxTriggerSearchSamples, displaySamples_);
    const auto capacity = static_cast<int64_t>(source()->getCapacity());
    const auto wanted = static_cast<int64_t>(displaySamples_) + search + 1;
    return static_cast<int>(std::min(wanted, capacity));
}

bool WaveformPresenter::alignWindowToTrigger()
{
    const auto total = static_cast<size_t>(processedSignal_.numSamples);
    const auto window = static_cast<size_t>(displaySamples_);
    if (total <= window)
        return false;

    std::span<const float> const channel1(processedSignal_.channel1.data(), total);
    std::span<const float> channel2;
    if (processedSignal_.isStereo)
        channel2 = std::span<const float>(processedSignal_.channel2.data(), total);

    // Trigger source is channel 1 (left), like CH1 on a bench scope. Stereo views fall
    // back to channel 2 so a silent left side does not leave the right side free-running;
    // a mono mix would cancel on anti-phase material instead.
    // The level is a signal level: these samples carry the display gain, so the level
    // and hysteresis carry it too (gain zooms the view, it does not move the trigger).
    auto trigger = trigger_;
    trigger.level *= gainLinear_;
    trigger.hysteresis *= gainLinear_;
    auto point = findLatestTrigger(channel1, displaySamples_, trigger);
    if (!point.has_value() && !channel2.empty())
        point = findLatestTrigger(channel2, displaySamples_, trigger);
    if (!point.has_value())
        return false;

    windowChannel1_.resize(window);
    copyFromTrigger(channel1, *point, windowChannel1_);

    if (!channel2.empty())
    {
        windowChannel2_.resize(window);
        copyFromTrigger(channel2, *point, windowChannel2_);
    }
    return true;
}

void WaveformPresenter::decimateAndMeasure(std::span<const float> channel1, std::span<const float> channel2)
{
    if (processingMode_ == ProcessingMode::Goniometer && !channel2.empty())
    {
        measureStereoField(channel1, channel2);
        return;
    }

    correlation_.reset();
    decimator_.process(channel1, displayBuffer1_);

    if (!channel2.empty())
        decimator_.process(channel2, displayBuffer2_);
    else
        displayBuffer2_.clear();

    currentPeak_ = SignalProcessor::calculatePeak(channel1);
    currentRMS_ = SignalProcessor::calculateRMS(channel1);
}

void WaveformPresenter::measureStereoField(std::span<const float> left, std::span<const float> right)
{
    decimateStereoPairs(left, right, static_cast<size_t>(decimator_.getTargetSampleCount()), displayBuffer1_,
                        displayBuffer2_);

    currentPeak_ = std::max(SignalProcessor::calculatePeak(left), SignalProcessor::calculatePeak(right));
    currentRMS_ = SignalProcessor::calculateRMS(left);

    constexpr float kSilencePeak = 1.0e-4f;
    if (currentPeak_ > kSilencePeak)
        correlation_ = SignalProcessor::calculateCorrelation(left, right);
    else
        correlation_.reset();
}

void WaveformPresenter::updateAutoScale()
{
    float targetScale = 1.0f;

    if (autoScale_ && currentPeak_ > 0.001f)
    {
        constexpr float targetFill = 0.9f;
        float const autoScaleFactor = targetFill / currentPeak_;
        targetScale = juce::jlimit(0.5f, 10.0f, autoScaleFactor);
    }

    if (!autoScale_)
    {
        effectiveScale_ = targetScale;
    }
    else
    {
        if (targetScale < effectiveScale_)
            effectiveScale_ += (targetScale - effectiveScale_) * 0.2f;
        else
            effectiveScale_ += (targetScale - effectiveScale_) * 0.02f;

        if (std::abs(targetScale - effectiveScale_) < 0.001f)
            effectiveScale_ = targetScale;
    }
}

void WaveformPresenter::process()
{
    processFrame();
    noteFrameShown();
}

void WaveformPresenter::noteFrameShown()
{
    auto& shown = shownFrame_;
    bool const repeat = shown.channel1 == displayBuffer1_ && shown.channel2 == displayBuffer2_ &&
                        juce::exactlyEqual(shown.effectiveScale, effectiveScale_) &&
                        juce::exactlyEqual(shown.gainLinear, gainLinear_) &&
                        shown.stereo == processedSignal_.isStereo && shown.triggered == frameTriggered_ &&
                        shown.correlation == correlation_ && shown.mode == processingMode_;
    if (repeat)
        return;

    shown.channel1 = displayBuffer1_; // copy-assignment reuses the capacity of the last frame
    shown.channel2 = displayBuffer2_;
    shown.effectiveScale = effectiveScale_;
    shown.gainLinear = gainLinear_;
    shown.stereo = processedSignal_.isStereo;
    shown.triggered = frameTriggered_;
    shown.correlation = correlation_;
    shown.mode = processingMode_;
    ++frameRevision_;
}

void WaveformPresenter::processFrame()
{
    auto const clearDisplayState = [this] {
        displayBuffer1_.clear();
        displayBuffer2_.clear();
        currentPeak_ = 0.0f;
        currentRMS_ = 0.0f;
        correlation_.reset();
    };

    if (source() == nullptr)
    {
        clearDisplayState();
        return;
    }

    auto [requestedSamples, padTrailingSilence] = resolveRequestedSamples();
    if (requestedSamples <= 0)
    {
        clearDisplayState();
        return;
    }

    // A restart window (play / MIDI note) owns the frame; edge triggering applies otherwise.
    const bool useTrigger = trigger_.enabled && !restartTimelineSample_.has_value();
    if (useTrigger)
        requestedSamples = std::max(requestedSamples, resolveTriggeredReadSize());

    auto const readResult = readAndPadSamples(requestedSamples, padTrailingSilence);
    if (readResult.samplesRead <= 0)
    {
        clearDisplayState();
        return;
    }

    processSamples(readResult.samplesRead, readResult.rightChannelRead);

    frameTriggered_ = useTrigger && alignWindowToTrigger();
    if (frameTriggered_)
    {
        std::span<const float> const channel2 =
            processedSignal_.isStereo ? std::span<const float>(windowChannel2_) : std::span<const float>();
        decimateAndMeasure(windowChannel1_, channel2);
    }
    else
    {
        // Untriggered: the newest displaySamples_ samples (or everything read, if fewer).
        const int total = processedSignal_.numSamples;
        const int shown = std::min(total, displaySamples_);
        const auto offset = static_cast<size_t>(total - shown);
        std::span<const float> const channel1(processedSignal_.channel1.data() + offset, static_cast<size_t>(shown));
        std::span<const float> channel2;
        if (processedSignal_.isStereo)
            channel2 = std::span<const float>(processedSignal_.channel2.data() + offset, static_cast<size_t>(shown));
        decimateAndMeasure(channel1, channel2);
    }
    updateAutoScale();
}

} // namespace multiscoper
