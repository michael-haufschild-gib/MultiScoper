/*
    MultiScoper - Waveform Component: readouts
    What the trace shows at a point: displayed peaks and the crosshair's level and sample readouts.
*/

#include "ui/panels/TriggerIndicator.h"
#include "ui/panels/WaveformComponent.h"

#include "rendering/WaveformLanes.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace multiscoper
{

WaveformComponent::DisplayedPeaks WaveformComponent::getDisplayedPeaks() const
{
    // The display buffers are peak-preserving decimations of the processed channels
    const auto peakOf = [](const std::vector<float>& samples) {
        float peak = 0.0f;
        for (const float s : samples)
            peak = std::max(peak, std::abs(s));
        return peak;
    };
    DisplayedPeaks peaks;
    if (presenter_ == nullptr)
        return peaks;
    peaks.primary = peakOf(presenter_->getDisplayBuffer1());
    if (presenter_->isStereo())
        peaks.secondary = peakOf(presenter_->getDisplayBuffer2());
    return peaks;
}

namespace
{
/// A stereo view's lanes are L and R; a single-lane view has no lane name.
juce::String laneName(int laneCount, int lane)
{
    if (laneCount < 2)
        return {};
    return lane == 0 ? "L" : "R";
}
} // namespace

std::optional<WaveformComponent::TraceLevel> WaveformComponent::traceLevelAt(float localY) const
{
    if (presenter_ == nullptr || getHeight() <= 0)
        return std::nullopt;
    const auto mode = presenter_->getProcessingMode();
    if (mode == ProcessingMode::Goniometer)
        return std::nullopt;

    // FullStereo always draws two lanes (a mono source duplicates left), every other
    // time-domain mode one; deciding by mode keeps the readout on the grid's lanes
    // before the first frame arrives.
    const auto lanes = waveformLanes(0.0f, static_cast<float>(getHeight()), mode == ProcessingMode::FullStereo);
    const int lane = laneIndexAt(lanes, localY);
    return TraceLevel{.lane = laneName(lanes.count, lane),
                      .value = laneYToSample(lanes.at(lane), localY, presenter_->getSignalScale())};
}

std::optional<std::vector<WaveformComponent::TraceSample>> WaveformComponent::traceSamplesAt(float across) const
{
    if (presenter_ == nullptr || getHeight() <= 0 || presenter_->getProcessingMode() == ProcessingMode::Goniometer)
        return std::nullopt;

    std::vector<TraceSample> samples;
    const std::array<const std::vector<float>*, 2> buffers{&presenter_->getDisplayBuffer1(),
                                                           &presenter_->getDisplayBuffer2()};
    if (buffers[0]->empty())
        return samples;

    // The lanes, scale and column mapping the trace is drawn with
    const auto lanes = waveformLanes(0.0f, static_cast<float>(getHeight()), presenter_->isStereo());
    const float scale = presenter_->getEffectiveScale();
    const float gain = presenter_->getGainLinear();
    for (int lane = 0; lane < lanes.count; ++lane)
    {
        const auto& buffer = *buffers[static_cast<size_t>(lane)];
        if (buffer.empty())
            continue;
        const auto column = static_cast<size_t>(
            juce::roundToInt(juce::jlimit(0.0f, 1.0f, across) * static_cast<float>(buffer.size() - 1)));
        const float drawn = buffer[column];
        samples.push_back({.channel = lanes.count > 1 ? laneName(lanes.count, lane) : juce::String("Amp"),
                           .value = gain > 0.0f ? drawn / gain : 0.0f,
                           .y = drawnLaneY(lanes.at(lane), drawn, scale)});
    }
    return samples;
}

bool WaveformComponent::drawsTriggerIndicator() const
{
    return getTrigger().enabled && presenter_ != nullptr && presenter_->hasData() &&
           presenter_->getProcessingMode() != ProcessingMode::Goniometer && getWidth() > 100 && getHeight() > 60;
}

TriggerIndicatorLayout WaveformComponent::triggerIndicatorLayout() const
{
    return layoutTriggerIndicator(getLocalBounds().toFloat(), getTrigger().level, presenter_->getSignalScale(),
                                  presenter_->isStereo());
}

std::optional<int> WaveformComponent::triggerLineLaneAt(float localY, float tolerance) const
{
    if (!drawsTriggerIndicator())
        return std::nullopt;
    const auto layout = triggerIndicatorLayout();
    for (int lane = 0; lane < layout.lanes; ++lane)
        if (std::abs(layout.levelY[static_cast<size_t>(lane)] - localY) <= tolerance)
            return lane;
    return std::nullopt;
}

float WaveformComponent::triggerLevelAt(int lane, float localY) const
{
    if (presenter_ == nullptr || getHeight() <= 0)
        return getTrigger().level;
    const auto lanes = waveformLanes(0.0f, static_cast<float>(getHeight()), presenter_->isStereo());
    const auto& area = lanes.at(std::clamp(lane, 0, lanes.count - 1));
    return std::clamp(laneYToSample(area, localY, presenter_->getSignalScale()), -1.0f, 1.0f);
}

} // namespace multiscoper
