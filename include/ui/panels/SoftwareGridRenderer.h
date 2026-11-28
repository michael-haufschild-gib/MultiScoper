/*
    MultiScoper - Software Grid Renderer
    Handles CPU-based grid rendering for waveform visualization
    Extracted from WaveformComponent to reduce complexity
*/

#pragma once

#include "core/Oscillator.h"
#include "core/dsp/TimingConfig.h"
#include "ui/theme/IThemeService.h"

#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace multiscoper
{

/// Amplitude axis text for a sample value: "0", or signed with at most two decimals and
/// no trailing zeros ("+1", "-0.5", "+0.71").
[[nodiscard]] juce::String amplitudeAxisLabel(float value);

/**
 * Handles CPU-based (JUCE Graphics) grid rendering for waveform displays
 * Supports both TIME and MELODIC timing modes
 * This is the software fallback for grid rendering, distinct from the GPU GridRenderer
 */
class SoftwareGridRenderer
{
public:
    explicit SoftwareGridRenderer(IThemeService& themeService);

    /**
     * Enable/disable grid rendering
     */
    void setShowGrid(bool show);

    /**
     * Check if grid is visible
     */
    bool isGridVisible() const { return showGrid_; }

    /**
     * Set the grid configuration
     */
    void setGridConfig(const GridConfiguration& config);

    /**
     * Get the current grid configuration
     */
    const GridConfiguration& getGridConfig() const { return gridConfig_; }

    /**
     * Render the grid lines
     * @param g Graphics context to draw with
     * @param bounds Drawing area
     * @param processingMode Current processing mode (determines stereo vs mono layout)
     */
    void render(juce::Graphics& g, juce::Rectangle<int> bounds, ProcessingMode processingMode);

    /**
     * Render grid labels (time/beat axis and amplitude axis)
     * @param g Graphics context to draw with
     * @param bounds Drawing area
     * @param processingMode Current processing mode (determines stereo vs mono layout)
     * @param verticalScale The trace's effective scale (gain x auto-scale): a lane's edges
     *                      read +-1/verticalScale, as the trace maps them (WaveformLanes)
     */
    void renderLabels(juce::Graphics& g, juce::Rectangle<int> bounds, ProcessingMode processingMode,
                      float verticalScale);

private:
    /**
     * Draw grid for a single channel area
     */
    void drawChannelGrid(juce::Graphics& g, juce::Rectangle<int> area);

    /// Stereo-field grid and its M / L / R / S labels (Goniometer mode).
    void drawGoniometerGrid(juce::Graphics& g, juce::Rectangle<int> bounds) const;
    void drawGoniometerLabels(juce::Graphics& g, juce::Rectangle<int> bounds) const;

    /**
     * Draw amplitude labels for a channel area
     */
    void drawAmplitudeLabels(juce::Graphics& g, juce::Rectangle<int> area, bool showChannelLabel,
                             const juce::String& channelLabel, float verticalScale);

    /**
     * Resolved grid division parameters from a NoteInterval.
     */
    struct GridDivisions
    {
        int count = 4;
        bool barBased = false;
    };

    /**
     * Resolve NoteInterval into division count and bar-based flag.
     */
    static GridDivisions resolveGridDivisions(NoteInterval interval, int beatsPerBar);

    /**
     * Draw time-based vertical grid lines
     */
    void drawTimeVerticalLines(juce::Graphics& g, juce::Rectangle<int> area) const;

    /**
     * Draw melodic vertical grid lines
     */
    void drawMelodicVerticalLines(juce::Graphics& g, juce::Rectangle<int> area) const;

    /**
     * Draw time-axis labels for TIME mode
     */
    void drawTimeAxisLabels(juce::Graphics& g, juce::Rectangle<int> bounds, int leftMargin) const;

    /**
     * Draw beat/bar-axis labels for MELODIC mode
     */
    void drawMelodicAxisLabels(juce::Graphics& g, juce::Rectangle<int> bounds, int leftMargin) const;

    /**
     * Format time value for display
     */
    static juce::String formatTimeLabel(float ms);

    /**
     * Calculate nice grid step size for time-based mode
     */
    static float calculateGridStepSize(float totalDuration, int targetDivisions);

    IThemeService& themeService_;
    bool showGrid_ = true;
    GridConfiguration gridConfig_;
};

} // namespace multiscoper
