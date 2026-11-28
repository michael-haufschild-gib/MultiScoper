/*
    MultiScoper - Plugin Editor Layout
    Handles component positioning and layout calculations
*/

#pragma once

#include "ui/layout/PaneComponent.h"
#include "ui/layout/PaneContainerComponent.h"
#include "ui/layout/SidebarComponent.h"
#include "ui/panels/StatusBarComponent.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace multiscoper
{

class IAudioDataProvider;

class PluginEditorLayout
{
public:
    PluginEditorLayout(juce::Component& editor, juce::Viewport& viewport, PaneContainerComponent& content,
                       SidebarComponent& sidebar, StatusBarComponent& statusBar, IAudioDataProvider& dataProvider);

    void resized();
    /// Recompute and apply column-based pane positioning for the current window size.
    void updateLayout(const std::vector<std::unique_ptr<PaneComponent>>& paneComponents);

    /// Height the status bar takes from the bottom of the window while it shows.
    static constexpr int STATUS_BAR_HEIGHT = 24;

private:
    juce::Component& editor_;
    juce::Viewport& viewport_;
    PaneContainerComponent& content_;
    SidebarComponent& sidebar_;
    StatusBarComponent& statusBar_;
    IAudioDataProvider& dataProvider_;

    static constexpr int MIN_CONTENT_WIDTH = 400;
    static constexpr int MIN_CONTENT_HEIGHT = 300;
    static constexpr int MIN_PANE_HEIGHT = 200;
};

} // namespace multiscoper
