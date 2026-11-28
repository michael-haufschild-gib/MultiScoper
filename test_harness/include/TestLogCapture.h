/*
    MultiScoper Test Harness - Log Capture
    Thread-safe ring buffer that captures juce::Logger output for diagnostic snapshots.
*/

#pragma once

#include <juce_core/juce_core.h>

#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace multiscoper::test
{

struct LogEntry
{
    int64_t timestampMs = 0;
    std::string message;
};

/** A failed JUCE assertion; sequence numbers start at 1 and never repeat. */
struct AssertionRecord
{
    int64_t sequence = 0;
    std::string message;
};

/**
 * Logger that captures messages into a thread-safe ring buffer.
 * Install via juce::Logger::setCurrentLogger().
 * Retrieve recent entries for diagnostic snapshots.
 */
class TestLogCapture : public juce::Logger
{
public:
    static constexpr size_t MAX_ENTRIES = 2000;
    static constexpr size_t MAX_ASSERTIONS = 500;

    TestLogCapture();

    /** Get the last N log entries (most recent last). */
    std::vector<LogEntry> getRecentLogs(size_t maxEntries = MAX_ENTRIES) const;

    /** Clear all captured logs (assertion records are kept: they are numbered for the whole run). */
    void clear();

    /** Failed JUCE assertions so far (the harness builds with JUCE_LOG_ASSERTIONS=1). */
    int64_t getAssertionCount() const;

    /** Assertions numbered above `sequence`, oldest first (the newest MAX_ASSERTIONS are kept). */
    std::vector<AssertionRecord> getAssertionsAfter(int64_t sequence) const;

    /** Get singleton (created on first call). */
    static TestLogCapture& getInstance();

protected:
    void logMessage(const juce::String& message) override;

private:
    mutable std::mutex mutex_;
    std::deque<LogEntry> entries_;
    std::deque<AssertionRecord> assertions_;
    int64_t assertionCount_ = 0;
    int64_t startTimeMs_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TestLogCapture)
};

} // namespace multiscoper::test
