/*
    MultiScoper - Animation Settings
    System-aware animation preferences including reduced motion support
*/

#pragma once

#include <juce_core/juce_core.h>

#include <atomic>

#if JUCE_WINDOWS
    #include <windows.h>
#endif

namespace multiscoper
{

/**
 * Animation settings that respect system accessibility preferences
 *
 * Provides utilities for:
 * - Detecting system "reduced motion" setting
 * - Adjusting animation durations based on preferences
 * - Respecting user's motion sensitivity
 */
class AnimationSettings
{
public:
    /**
     * Check if the user prefers reduced motion: the override when one is set, else
     * the system setting as last read by updateFromSystem() (the editor reads it
     * when it opens), else the app preference.
     *
     * @return true if animations should be minimized or disabled
     */
    static bool prefersReducedMotion()
    {
        if (overrideReducedMotion_.load())
            return forceReducedMotion_.load();
        return appPrefersReducedMotion_.load();
    }

    /**
     * Get animation duration adjusted for reduced motion preference
     *
     * @param normalDuration Duration in milliseconds for normal motion
     * @return 0 if reduced motion, otherwise normalDuration
     */
    static int getAnimationDuration(int normalDuration) { return prefersReducedMotion() ? 0 : normalDuration; }

    /**
     * Get animation duration as float seconds
     *
     * @param normalDurationMs Duration in milliseconds
     * @return Duration in seconds, 0 if reduced motion
     */
    static float getAnimationDurationSeconds(int normalDurationMs)
    {
        return prefersReducedMotion() ? 0.0f : (static_cast<float>(normalDurationMs) / 1000.0f);
    }

    /**
     * Check if spring animations should be used
     *
     * @return false if reduced motion is preferred
     */
    static bool shouldUseSpringAnimations() { return !prefersReducedMotion(); }

    /**
     * Get a scale factor for animation intensity
     *
     * @return 0.0 for reduced motion, 1.0 for normal motion
     */
    static float getAnimationIntensity() { return prefersReducedMotion() ? 0.0f : 1.0f; }

    /**
     * Override system setting (for testing or app preferences)
     *
     * @param override true to use app setting instead of system
     * @param reduceMotion The value to use when override is true
     */
    static void setOverride(bool override, bool reduceMotion = true)
    {
        overrideReducedMotion_.store(override);
        forceReducedMotion_.store(reduceMotion);
    }

    /**
     * Clear any override, return to system setting
     */
    static void clearOverride() { overrideReducedMotion_.store(false); }

    /**
     * Set app-level preference (for platforms without system support)
     */
    static void setAppPreference(bool reduceMotion) { appPrefersReducedMotion_.store(reduceMotion); }

    /**
     * Read the system's reduce-motion setting into the app preference.
     *
     * Platform support:
     * - macOS: NSWorkspace accessibilityDisplayShouldReduceMotion
     * - Windows: SPI_GETCLIENTAREAANIMATION
     * - Linux: no desktop-independent setting; the app preference is left as it is
     */
#if JUCE_MAC
    /// Update animation preference from system accessibility settings (macOS .mm).
    static void updateFromSystem();
#else
    static void updateFromSystem()
    {
    #if JUCE_WINDOWS
        // Windows: Check if client area animations are disabled
        BOOL animationsEnabled = TRUE;
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animationsEnabled, 0);
        appPrefersReducedMotion_.store(!animationsEnabled);
    #endif
    }
#endif

private:
    static inline std::atomic<bool> overrideReducedMotion_{false};
    static inline std::atomic<bool> forceReducedMotion_{false};
    static inline std::atomic<bool> appPrefersReducedMotion_{false};
};

/**
 * RAII helper for temporarily disabling animations
 * Useful during batch operations or initial layout
 */
class ScopedReducedMotion
{
public:
    ScopedReducedMotion() { AnimationSettings::setOverride(true, true); }

    ~ScopedReducedMotion() { AnimationSettings::clearOverride(); }

    // Non-copyable
    ScopedReducedMotion(const ScopedReducedMotion&) = delete;
    ScopedReducedMotion& operator=(const ScopedReducedMotion&) = delete;
};

} // namespace multiscoper
