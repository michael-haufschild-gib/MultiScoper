/*
    MultiScoper - Pane Action Bar
    Container for action buttons in the pane header
*/

#pragma once

#include "ui/components/MultiScoperButton.h"
#include "ui/components/TestId.h"
#include "ui/theme/IThemeService.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdint>
#include <functional>
#include <memory>

namespace multiscoper
{

/**
 * Action identifiers for pane header actions
 */
enum class PaneAction : std::uint8_t
{
    ToggleStats,      // Toggle statistics overlay
    ToggleHold,       // Toggle hold/pause display
    Screenshot,       // Capture screenshot (future)
    ReorderWaveforms, // Reorder waveforms (future)
};

/**
 * Container for action buttons in the pane header.
 *
 * Features:
 * - Horizontal layout of icon buttons
 * - Toggle state support for actions like stats
 * - Tooltips for each action
 * - Extensible - easy to add new actions
 */
class PaneActionBar
    : public juce::Component
    , public TestIdSupport
{
public:
    explicit PaneActionBar(IThemeService& themeService);
    ~PaneActionBar() override = default;

    // Component overrides
    void resized() override;

    // Callback for action triggered
    // bool parameter is toggle state (true if toggled on)
    std::function<void(PaneAction action, bool toggleState)> onActionTriggered;

    /// Query whether the button for the given action is in its toggled-on state.
    bool isActionToggled(PaneAction action) const;

    /// Programmatically set the toggled state of an action button.
    void setActionToggled(PaneAction action, bool toggled);

    /// Enable or disable the button for the given action.
    void setActionEnabled(PaneAction action, bool enabled);

    // Get preferred width (sum of all button widths + spacing)
    int getPreferredWidth() const;

private:
    void setupButtons();

    IThemeService& themeService_;

    // Action buttons
    std::unique_ptr<MultiScoperButton> statsButton_;
    std::unique_ptr<MultiScoperButton> holdButton_;

    // Layout constants
    static constexpr int BUTTON_SIZE = 20;
    static constexpr int BUTTON_SPACING = 4;

    // TestIdSupport
    MULTISCOPER_TESTABLE();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PaneActionBar)
};

} // namespace multiscoper
