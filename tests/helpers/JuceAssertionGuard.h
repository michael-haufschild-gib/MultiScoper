/*
    MultiScoper - JUCE assertion guard for unit tests

    MultiScoperTests builds with JUCE_LOG_ASSERTIONS=1, so every failed jassert is
    reported through juce::Logger. JuceAssertionGuard (installed by test_main.cpp)
    turns each report into a GoogleTest failure of the running test: a violated
    precondition can no longer pass silently. Tests that feed invalid input on
    purpose wrap the call in expectJuceAssertion(), which also fails the test when
    the expected assertion does not fire.
*/

#pragma once

#include <juce_core/juce_core.h>

#include <atomic>
#include <gtest/gtest.h>
#include <utility>

#if !JUCE_LOG_ASSERTIONS
    #error "MultiScoperTests must build with JUCE_LOG_ASSERTIONS=1 (cmake/Tests.cmake)"
#endif

namespace multiscoper::test
{

class JuceAssertionGuard final : public juce::Logger
{
public:
    static JuceAssertionGuard& instance()
    {
        static JuceAssertionGuard guard;
        return guard;
    }

    void beginExpected() noexcept { expectedScopes_.fetch_add(1); }
    void endExpected() noexcept { expectedScopes_.fetch_sub(1); }
    [[nodiscard]] int expectedAssertionCount() const noexcept { return expectedHits_.load(); }

private:
    JuceAssertionGuard() = default;

    void logMessage(const juce::String& message) override
    {
        if (!message.startsWith("JUCE Assertion failure in "))
        {
            juce::Logger::outputDebugString(message);
            return;
        }

        if (expectedScopes_.load() > 0)
        {
            expectedHits_.fetch_add(1);
            return;
        }

        ADD_FAILURE() << message.toStdString() << " (wrap deliberate precondition violations in expectJuceAssertion)";
    }

    std::atomic<int> expectedScopes_{0};
    std::atomic<int> expectedHits_{0};
};

/** While alive, JUCE assertions are expected; at least one must fire before it ends. */
class ScopedExpectedJuceAssertion
{
public:
    ScopedExpectedJuceAssertion() : hitsBefore_(JuceAssertionGuard::instance().expectedAssertionCount())
    {
        JuceAssertionGuard::instance().beginExpected();
    }

    ~ScopedExpectedJuceAssertion()
    {
        auto& guard = JuceAssertionGuard::instance();
        guard.endExpected();
        EXPECT_GT(guard.expectedAssertionCount(), hitsBefore_)
            << "Expected a JUCE assertion (violated precondition) in this scope, but none fired";
    }

    ScopedExpectedJuceAssertion(const ScopedExpectedJuceAssertion&) = delete;
    ScopedExpectedJuceAssertion& operator=(const ScopedExpectedJuceAssertion&) = delete;

private:
    int hitsBefore_;
};

/** Runs fn, which must trip a JUCE assertion, and returns its result. */
template <typename Fn>
decltype(auto) expectJuceAssertion(Fn&& fn)
{
    ScopedExpectedJuceAssertion const scope;
    return std::forward<Fn>(fn)();
}

} // namespace multiscoper::test
