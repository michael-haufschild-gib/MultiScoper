/*
    MultiScoper - SeqLock test payloads
    Payloads whose fields must stay mutually consistent, so a torn read is detectable.
*/

#pragma once

#include <juce_core/juce_core.h>

#include <cstdint>

namespace multiscoper::test
{

// ============================================================================
// Test payload: fields that must stay mutually consistent
// ============================================================================

struct CorrelatedPayload
{
    int64_t a = 0;
    int64_t b = 0;
    int64_t c = 0;
    double d = 0.0;
    // Invariant: a == b == c, d == static_cast<double>(a)

    /// Every field from the same write: d is exactly a's value, so a torn read cannot match.
    [[nodiscard]] bool isConsistent() const
    {
        return a == b && b == c && juce::exactlyEqual(static_cast<double>(a), d);
    }
};

// Larger payload to stress memcpy atomicity
struct LargePayload
{
    int64_t values[32] = {};
    // Invariant: all elements are equal
};

} // namespace multiscoper::test
