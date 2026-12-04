/*
    MultiScoper - Thread progress helpers for concurrency tests
    A concurrency test lets threads race, then asserts that each made progress and that nothing tore.
    How far threads get in a fixed time depends on the machine: under coverage instrumentation or on a
    loaded CI runner they can spend a whole window starting up. These helpers run on until the progress
    the test asserts is made, and give up at a deadline so a real stall fails the test instead of hanging it.
*/

#pragma once

#include <chrono>
#include <thread>

namespace multiscoper::test
{

/// The longest a concurrency test waits for its threads' progress; the test's own assertions then
/// report what fell short.
inline constexpr std::chrono::seconds kProgressDeadline{10};

/// A span in which the threads under test race: at least the soak (the overlap in which a race shows,
/// however fast the machine), then on until the asserted progress is made, at most kProgressDeadline.
class RaceWindow
{
public:
    explicit RaceWindow(std::chrono::milliseconds soak = {})
        : soakEnd_(std::chrono::steady_clock::now() + soak)
        , deadline_(soakEnd_ + kProgressDeadline)
    {
    }

    /// Whether the race goes on: the soak has not passed, or @p progressed() does not hold yet, and the
    /// deadline has not passed.
    template <typename Progressed>
    [[nodiscard]] bool isOpen(const Progressed& progressed) const
    {
        auto const now = std::chrono::steady_clock::now();
        return now < deadline_ && (now < soakEnd_ || !progressed());
    }

private:
    std::chrono::steady_clock::time_point soakEnd_;
    std::chrono::steady_clock::time_point deadline_;
};

/// Lets the threads under test run for @p soak and on until @p progressed() holds (see RaceWindow).
template <typename Progressed>
void letThreadsRun(std::chrono::milliseconds soak, const Progressed& progressed)
{
    RaceWindow const window(soak);
    while (window.isOpen(progressed))
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

/// Calls @p step at least @p minCalls times, and on until @p othersRan() holds, so the calls overlap the
/// other threads however late the scheduler starts them (a fixed call count can finish before a thread's
/// first write on Windows). Stops at kProgressDeadline regardless. Returns the number of calls.
template <typename Ready, typename Step>
int repeatAlongside(int minCalls, const Ready& othersRan, const Step& step)
{
    RaceWindow const window;
    int calls = 0;
    while (window.isOpen([&] { return calls >= minCalls && othersRan(); }))
    {
        step();
        ++calls;
    }
    return calls;
}

} // namespace multiscoper::test
