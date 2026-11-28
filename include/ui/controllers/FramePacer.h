/*
    MultiScoper - Frame pacer

    Software rendering paints on the message thread, which every plugin instance in the
    process and the host's own UI share. If painting a frame takes longer than the refresh
    interval and the next starts at once, the thread does nothing but paint: clicks, host
    calls and plugin messages wait behind frame after frame. One pacer per process (owned
    by PluginFactory) keeps the thread free for as long as the views painted before any of
    them starts the next frame, so painting never takes more than about half of it, however
    many editors are open. Frames cheaper than the refresh interval are never held back.
*/

#pragma once

namespace multiscoper
{

class FramePacer
{
public:
    /// A view's paint() took paintMs (message thread).
    void painted(double paintMs) noexcept { windowPaintMs_ += paintMs; }

    /// Whether a view may start a frame at nowMs. Views are held while the thread has not
    /// yet been free as long as the frames they last started took to paint; the first to
    /// start after that opens a new window, and every view that starts before any of those
    /// frames paints joins it, so all views update together.
    [[nodiscard]] bool tryStartFrame(double nowMs) noexcept
    {
        if (windowPaintMs_ > 0.0)
        {
            if (nowMs < windowStartMs_ + (2.0 * windowPaintMs_))
                return false;
            windowPaintMs_ = 0.0;
            windowOpen_ = false;
        }
        if (!windowOpen_)
        {
            windowStartMs_ = nowMs;
            windowOpen_ = true;
        }
        return true;
    }

private:
    double windowStartMs_ = 0.0;
    double windowPaintMs_ = 0.0; // Painted since the window opened
    bool windowOpen_ = false;
};

} // namespace multiscoper
