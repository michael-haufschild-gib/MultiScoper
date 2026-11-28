/*
    MultiScoper - Trace band implementation
*/

#include "rendering/TraceBand.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>

namespace multiscoper
{

TraceBand::TraceBand(const std::vector<float>& samples, float centerY, float amplitude, float boundsX,
                     float boundsWidth, float pixelScale)
    : boundsX_(boundsX)
    , boundsWidth_(boundsWidth)
{
    if (samples.size() < 2 || !(boundsWidth > 0.0f) || !(pixelScale > 0.0f))
        return;

    auto const columns = std::max(1, static_cast<int>(std::ceil(boundsWidth * pixelScale)));
    columnWidth_ = boundsWidth / static_cast<float>(columns);
    columns_.assign(static_cast<size_t>(columns), Column{});
    edgeY_.assign(static_cast<size_t>(columns) + 1, 0.0f);

    auto const yAt = [&](size_t i) { return centerY - (samples[i] * amplitude); };
    auto const columnOf = [&](float x) { return std::clamp(static_cast<int>(x / columnWidth_), 0, columns - 1); };
    // Which of the column's left edge, centre and right edge (0, 1, 2) a point is nearest
    auto const slotOf = [&](float x, float columnLeft) {
        return static_cast<std::uint8_t>(std::clamp(std::lround((x - columnLeft) * 2.0f / columnWidth_), 0L, 2L));
    };
    float const step = boundsWidth / static_cast<float>(samples.size() - 1);
    edgeY_.front() = yAt(0);
    edgeY_.back() = yAt(samples.size() - 1);

    // Each segment extends the range of every column it crosses by the y it has there
    for (size_t i = 0; i + 1 < samples.size(); ++i)
    {
        float const xa = static_cast<float>(i) * step;
        float const xb = xa + step;
        float const ya = yAt(i);
        float const slope = (yAt(i + 1) - ya) / step;
        for (int c = columnOf(xa), last = columnOf(xb); c <= last; ++c)
        {
            float const columnLeft = static_cast<float>(c) * columnWidth_;
            auto& column = columns_[static_cast<size_t>(c)];
            for (float const x : {std::max(xa, columnLeft), std::min(xb, columnLeft + columnWidth_)})
            {
                float const y = ya + (slope * (x - xa));
                if (y < column.topY)
                {
                    column.topY = y;
                    column.topSlot = slotOf(x, columnLeft);
                }
                if (y > column.bottomY)
                {
                    column.bottomY = y;
                    column.bottomSlot = slotOf(x, columnLeft);
                }
            }
            if (xa <= columnLeft && c > 0) // The segment crosses this column's left edge
                edgeY_[static_cast<size_t>(c)] = ya + (slope * (columnLeft - xa));
        }
    }
}

void TraceBand::penEdges(float radius, std::vector<float>& top, std::vector<float>& bottom) const
{
    auto const columns = static_cast<int>(columns_.size());
    top.resize(columns_.size());
    bottom.resize(columns_.size());

    // How far up and down the pen reaches at a point h half-columns from its centre; a point
    // beyond its radius adds nothing, except the column's own (the pen covers the trace itself)
    int const reach = static_cast<int>(radius / columnWidth_) + 1;
    std::vector<float> rise(static_cast<size_t>((2 * reach) + 2));
    for (size_t h = 0; h < rise.size(); ++h)
    {
        float const dx = static_cast<float>(h) * columnWidth_ * 0.5f;
        if (dx <= radius)
            rise[h] = std::sqrt((radius * radius) - (dx * dx));
        else
            rise[h] = h <= 1 ? 0.0f : -std::numeric_limits<float>::infinity();
    }

    // The pen centred on any point of the trace within its radius reaches this column. Each
    // column's highest and lowest point, and the trace where it crosses each column edge,
    // stand in for the trace's points.
    for (int c = 0; c < columns; ++c)
    {
        float upper = std::numeric_limits<float>::infinity();
        float lower = -std::numeric_limits<float>::infinity();
        int const first = std::max(0, c - reach);
        int const last = std::min(columns - 1, c + reach);
        for (int k = first; k <= last + 1; ++k)
        {
            int const toLeftEdge = (2 * (k - c)) - 1; // Half-columns from this centre to k's left edge
            float const edgeRise = rise[static_cast<size_t>(std::abs(toLeftEdge))];
            float const edge = edgeY_[static_cast<size_t>(k)];
            upper = std::min(upper, edge - edgeRise);
            lower = std::max(lower, edge + edgeRise);
            if (k > last)
                break; // Only the right edge of the last column
            auto const& column = columns_[static_cast<size_t>(k)];
            upper = std::min(upper, column.topY - rise[static_cast<size_t>(std::abs(toLeftEdge + column.topSlot))]);
            lower =
                std::max(lower, column.bottomY + rise[static_cast<size_t>(std::abs(toLeftEdge + column.bottomSlot))]);
        }
        top[static_cast<size_t>(c)] = upper;
        bottom[static_cast<size_t>(c)] = lower;
    }
}

void TraceBand::addOutline(juce::Path& path, const std::vector<float>& top, const std::vector<float>& bottom) const
{
    auto const columns = top.size();
    auto const centreX = [&](size_t c) { return boundsX_ + ((static_cast<float>(c) + 0.5f) * columnWidth_); };
    float const right = boundsX_ + boundsWidth_;

    path.startNewSubPath(boundsX_, top.front());
    for (size_t c = 0; c < columns; ++c)
        path.lineTo(centreX(c), top[c]);
    path.lineTo(right, top.back());
    path.lineTo(right, bottom.back());
    for (size_t c = columns; c-- > 0;)
        path.lineTo(centreX(c), bottom[c]);
    path.lineTo(boundsX_, bottom.front());
    path.closeSubPath();
}

juce::Path TraceBand::stroke(float width) const
{
    juce::Path path;
    if (columns_.empty() || !(width > 0.0f))
        return path;
    std::vector<float> top;
    std::vector<float> bottom;
    penEdges(width * 0.5f, top, bottom);
    path.preallocateSpace(static_cast<int>((top.size() * 2 + 4) * 3));
    addOutline(path, top, bottom);
    return path;
}

juce::Path TraceBand::ring(float innerWidth, float outerWidth) const
{
    juce::Path path;
    if (columns_.empty() || !(outerWidth > innerWidth) || !(innerWidth > 0.0f))
        return path;
    std::vector<float> top;
    std::vector<float> bottom;
    penEdges(outerWidth * 0.5f, top, bottom);
    addOutline(path, top, bottom);
    penEdges(innerWidth * 0.5f, top, bottom);
    addOutline(path, top, bottom);
    path.setUsingNonZeroWinding(false);
    return path;
}

} // namespace multiscoper
