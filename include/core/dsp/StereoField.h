/*
    MultiScoper - Stereo field (goniometer) math

    Goniometer orientation, as on studio vectorscopes: a mono signal (L == R) is a
    vertical line, a left-only signal leans to the upper left, a right-only signal
    to the upper right, and an out-of-phase signal (R == -L) lies flat.
*/

#pragma once

#include <cstddef>
#include <span>
#include <vector>

namespace multiscoper
{

/// One stereo sample pair in goniometer orientation. Full-scale mono reaches mid = 1.
struct StereoFieldPoint
{
    float side = 0.0f; // Positive toward the right channel
    float mid = 0.0f;  // Positive up
};

[[nodiscard]] constexpr StereoFieldPoint toStereoField(float left, float right) noexcept
{
    return {.side = (right - left) * 0.5f, .mid = (left + right) * 0.5f};
}

/**
 * Reduces paired samples to at most maxPairs while keeping every output pair a real
 * input pair (both channels from the same sample index), so the XY trace keeps its
 * shape. Each bucket keeps the pair farthest from the centre, so transients and the
 * extent of the stereo image survive. Inputs at or below maxPairs are copied as is.
 * Uses the shorter channel's length.
 */
void decimateStereoPairs(std::span<const float> left, std::span<const float> right, std::size_t maxPairs,
                         std::vector<float>& outLeft, std::vector<float>& outRight);

} // namespace multiscoper
