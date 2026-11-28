/*
    MultiScoper - Trace band

    Software drawing of a time-domain trace. A trace is a function of x, so the stroke a
    round pen leaves along it is, in each device-pixel column, the y-range the trace
    crosses there, widened by the pen (a disc dilation over the neighbouring columns).
    TraceBand keeps those per-column ranges and builds a stroke of any width as one
    simple polygon: two vertices per column however many samples the trace has, and no
    overlapping pieces, so a translucent fill covers every pixel once.

    Stroking the sample polyline itself (two samples per pixel, a zig-zag) made JUCE
    outlines of thousands of overlapping pieces that took CoreGraphics seconds a frame
    to fill, blocking the message thread.
*/

#pragma once

#include <juce_graphics/juce_graphics.h>

#include <cstdint>
#include <limits>
#include <vector>

namespace multiscoper
{

class TraceBand
{
public:
    /**
     * The trace of samples spread evenly across [boundsX, boundsX + boundsWidth], sample s
     * drawn at centerY - s * amplitude. pixelScale is device pixels per logical pixel
     * (Graphics' physical pixel scale factor): columns are one device pixel wide.
     */
    TraceBand(const std::vector<float>& samples, float centerY, float amplitude, float boundsX, float boundsWidth,
              float pixelScale);

    /// The trace as a round pen width wide draws it: fill this path to stroke the trace.
    [[nodiscard]] juce::Path stroke(float width) const;

    /// What a pen outerWidth wide covers and one innerWidth wide does not: the two lines
    /// running alongside the trace. Uses even-odd filling; innerWidth < outerWidth.
    [[nodiscard]] juce::Path ring(float innerWidth, float outerWidth) const;

    /// Device-pixel columns the trace spans (0 when there is nothing to draw).
    [[nodiscard]] int getNumColumns() const noexcept { return static_cast<int>(columns_.size()); }

private:
    /// The stroke's upper and lower edge in each column for a pen of this radius.
    void penEdges(float radius, std::vector<float>& top, std::vector<float>& bottom) const;
    /// Add the closed outline between top and bottom edges to path.
    void addOutline(juce::Path& path, const std::vector<float>& top, const std::vector<float>& bottom) const;

    /// The trace's extent in one column; a slot says which of the column's left edge, centre
    /// and right edge (0, 1, 2) the extreme is nearest.
    struct Column
    {
        float topY = std::numeric_limits<float>::max();       // Highest point (smallest y)
        float bottomY = std::numeric_limits<float>::lowest(); // Lowest point
        std::uint8_t topSlot = 1;
        std::uint8_t bottomSlot = 1;
    };

    float boundsX_ = 0.0f;
    float boundsWidth_ = 0.0f;
    float columnWidth_ = 1.0f;
    std::vector<Column> columns_;
    std::vector<float> edgeY_; // Where the trace crosses each column edge (columns + 1)
};

} // namespace multiscoper
