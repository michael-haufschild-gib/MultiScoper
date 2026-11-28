/*
    MultiScoper - Source identity
    Names one audio source (a track's MultiScoper instance) across every instance in the process.
*/

#pragma once

#include <juce_core/juce_core.h>

#include <cstddef>
#include <cstdint>

namespace multiscoper
{

/**
 * Unique identifier for an audio source
 */
struct SourceId
{
    juce::String id;

    bool operator==(const SourceId& other) const = default;
    bool operator<(const SourceId& other) const { return id < other.id; }

    /// Generate a unique source identifier.
    [[nodiscard]] static SourceId generate();
    static SourceId invalid() { return SourceId{""}; }
    static SourceId noSource() { return SourceId{"NO_SOURCE"}; }
    [[nodiscard]] bool isValid() const { return id.isNotEmpty() && id != "NO_SOURCE"; }
    [[nodiscard]] bool isNoSource() const { return id == "NO_SOURCE"; }
};

/**
 * Hash function for SourceId
 */
struct SourceIdHash
{
    std::size_t operator()(const SourceId& sid) const
    {
        return static_cast<std::size_t>(static_cast<uint32_t>(sid.id.hashCode()));
    }
};

} // namespace multiscoper
