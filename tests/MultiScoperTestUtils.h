/*
    MultiScoper - Test Utilities

    Message queue pumping helper for tests that rely on async JUCE callbacks.
    (Test-server handlers use a separate, templated runOnMessageThread in
    include/tools/test_server/TestServerHandlerBase.h.)
*/

#pragma once

#include <juce_events/juce_events.h>

namespace multiscoper::test
{

#if !JUCE_MODAL_LOOPS_PERMITTED
    #error \
        "MultiScoperTests must build with JUCE_MODAL_LOOPS_PERMITTED=1 (cmake/Tests.cmake) so tests can pump the message loop"
#endif

/**
 * Runs the JUCE message loop for maxWaitMs so that timers and callAsync() work
 * started by the code under test is delivered before the test asserts.
 *
 * Unit tests run on the message thread, so this dispatches messages itself.
 * Called from any other thread it only sleeps, leaving the message thread free.
 */
inline void pumpMessageQueue(int maxWaitMs = 100)
{
    auto* messageManager = juce::MessageManager::getInstanceWithoutCreating();
    if (messageManager != nullptr && messageManager->isThisTheMessageThread())
        messageManager->runDispatchLoopUntil(maxWaitMs);
    else
        juce::Thread::sleep(maxWaitMs);
}

} // namespace multiscoper::test
