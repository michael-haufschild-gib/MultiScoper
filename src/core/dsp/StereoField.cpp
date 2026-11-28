/*
    MultiScoper - Stereo field (goniometer) math
*/

#include "core/dsp/StereoField.h"

#include <algorithm>

namespace multiscoper
{

void decimateStereoPairs(std::span<const float> left, std::span<const float> right, std::size_t maxPairs,
                         std::vector<float>& outLeft, std::vector<float>& outRight)
{
    const std::size_t count = std::min(left.size(), right.size());
    if (count == 0 || maxPairs == 0)
    {
        outLeft.clear();
        outRight.clear();
        return;
    }

    if (count <= maxPairs)
    {
        outLeft.assign(left.begin(), left.begin() + static_cast<std::ptrdiff_t>(count));
        outRight.assign(right.begin(), right.begin() + static_cast<std::ptrdiff_t>(count));
        return;
    }

    outLeft.resize(maxPairs);
    outRight.resize(maxPairs);
    for (std::size_t bucket = 0; bucket < maxPairs; ++bucket)
    {
        const std::size_t begin = bucket * count / maxPairs;
        const std::size_t end = std::max(begin + 1, (bucket + 1) * count / maxPairs);

        std::size_t best = begin;
        float bestEnergy = -1.0f;
        for (std::size_t i = begin; i < end; ++i)
        {
            const float energy = (left[i] * left[i]) + (right[i] * right[i]);
            if (energy > bestEnergy)
            {
                bestEnergy = energy;
                best = i;
            }
        }
        outLeft[bucket] = left[best];
        outRight[bucket] = right[best];
    }
}

} // namespace multiscoper
