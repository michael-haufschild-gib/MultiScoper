/*
    MultiScoper - Test Server Handler Base Class
    Base class for all test server endpoint handlers
*/

#pragma once

#include <juce_core/juce_core.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <httplib.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <utility>

namespace multiscoper
{

class MultiScoperPluginEditor;

/**
 * Base class for test server handlers.
 * Provides common functionality for running operations on the message thread
 * and building JSON responses.
 */
class TestServerHandlerBase
{
public:
    explicit TestServerHandlerBase(MultiScoperPluginEditor& editor) : editor_(editor) {}

    virtual ~TestServerHandlerBase() = default;

protected:
    /**
     * Execute a function on the JUCE message thread and wait for completion.
     * Handles both void and non-void return types.
     * Uses shared_ptr for signal/result so a timeout doesn't cause use-after-free.
     */
    template <typename Func>
    // NOLINTNEXTLINE(readability-function-cognitive-complexity)
    auto runOnMessageThread(Func&& func) -> decltype(func())
    {
        if (juce::MessageManager::getInstance()->isThisTheMessageThread())
        {
            return func();
        }

        using ReturnType = decltype(func());

        if constexpr (std::is_void_v<ReturnType>)
        {
            auto const done = std::make_shared<juce::WaitableEvent>();
            // NOLINTNEXTLINE(bugprone-exception-escape)
            juce::MessageManager::callAsync([f = std::forward<Func>(func), done]() mutable {
                try
                {
                    f();
                }
                catch (const std::exception& e)
                {
                    DBG("TestServerHandlerBase: exception in message thread: " << e.what());
                }
                catch (...)
                {
                    DBG("TestServerHandlerBase: unknown exception in message thread");
                }
                done->signal();
            });
            if (!done->wait(MESSAGE_THREAD_TIMEOUT_MS))
            {
                DBG("TestServerHandlerBase: message thread operation timed out");
            }
        }
        else
        {
            static_assert(std::is_same_v<ReturnType, nlohmann::json>,
                          "runOnMessageThread with non-void return only supports nlohmann::json");
            auto const result = std::make_shared<ReturnType>();
            auto const done = std::make_shared<juce::WaitableEvent>();
            // NOLINTNEXTLINE(bugprone-exception-escape)
            juce::MessageManager::callAsync([f = std::forward<Func>(func), result, done]() mutable {
                try
                {
                    *result = f();
                }
                catch (const std::exception& e)
                {
                    (*result)["error"] = e.what();
                }
                catch (...)
                {
                    (*result)["error"] = "Unknown exception in message thread";
                }
                done->signal();
            });
            if (!done->wait(MESSAGE_THREAD_TIMEOUT_MS))
            {
                ReturnType error;
                error["error"] = "Message thread timeout";
                return error;
            }
            return *result;
        }
    }

    /**
     * Create a success JSON response.
     */
    nlohmann::json jsonSuccess() const
    {
        nlohmann::json response;
        response["status"] = "ok";
        return response;
    }

    /**
     * Create an error JSON response.
     */
    nlohmann::json jsonError(const std::string& message) const
    {
        nlohmann::json response;
        response["error"] = message;
        return response;
    }

    /**
     * Send a JSON response to the client.
     */
    void sendJson(httplib::Response& res, const nlohmann::json& json, int statusCode = 200) const
    {
        res.status = statusCode;
        res.set_content(json.dump(), "application/json");
    }

    /**
     * Summarize test results into a response: totalTests, passed, failed, allPassed.
     */
    static void countTestResults(const nlohmann::json& tests, nlohmann::json& response)
    {
        int passedCount = 0;
        for (const auto& test : tests)
        {
            if (test["passed"].get<bool>())
                passedCount++;
        }
        response["tests"] = tests;
        response["totalTests"] = static_cast<int>(tests.size());
        response["passed"] = passedCount;
        response["failed"] = static_cast<int>(tests.size()) - passedCount;
        response["allPassed"] = std::cmp_equal(passedCount, tests.size());
    }

    MultiScoperPluginEditor& editor_;

    static constexpr int MESSAGE_THREAD_TIMEOUT_MS = 10000;
};

} // namespace multiscoper
