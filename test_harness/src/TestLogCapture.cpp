/*
    MultiScoper Test Harness - Log Capture Implementation
*/

#include "TestLogCapture.h"

namespace multiscoper::test
{

TestLogCapture::TestLogCapture() : startTimeMs_(juce::Time::getMillisecondCounter()) {}

TestLogCapture& TestLogCapture::getInstance()
{
    static TestLogCapture instance;
    return instance;
}

void TestLogCapture::logMessage(const juce::String& message)
{
    LogEntry entry;
    entry.timestampMs = static_cast<int64_t>(juce::Time::getMillisecondCounter()) - startTimeMs_;
    entry.message = message.toStdString();

    // Also print to stderr for debugging
    fprintf(stderr, "[%lld] %s\n", static_cast<long long>(entry.timestampMs), entry.message.c_str());

    // juce::logAssertion's wording; JUCE_LOG_ASSERTIONS routes it here
    const bool isAssertion = message.startsWith("JUCE Assertion failure in ");

    std::scoped_lock const lock(mutex_);
    if (isAssertion)
    {
        assertions_.push_back({.sequence = ++assertionCount_, .message = entry.message});
        while (assertions_.size() > MAX_ASSERTIONS)
            assertions_.pop_front();
    }
    entries_.push_back(std::move(entry));
    while (entries_.size() > MAX_ENTRIES)
        entries_.pop_front();
}

int64_t TestLogCapture::getAssertionCount() const
{
    std::scoped_lock const lock(mutex_);
    return assertionCount_;
}

std::vector<AssertionRecord> TestLogCapture::getAssertionsAfter(int64_t sequence) const
{
    std::scoped_lock const lock(mutex_);
    std::vector<AssertionRecord> result;
    for (const auto& record : assertions_)
    {
        if (record.sequence > sequence)
            result.push_back(record);
    }
    return result;
}

std::vector<LogEntry> TestLogCapture::getRecentLogs(size_t maxEntries) const
{
    std::scoped_lock const lock(mutex_);
    size_t const count = std::min(maxEntries, entries_.size());
    auto const start = entries_.end() - static_cast<std::ptrdiff_t>(count);
    return {start, entries_.end()};
}

void TestLogCapture::clear()
{
    std::scoped_lock const lock(mutex_);
    entries_.clear();
}

} // namespace multiscoper::test
