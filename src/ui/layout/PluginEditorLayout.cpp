/*
    MultiScoper - Plugin Editor Layout Implementation
*/

#include "ui/layout/PluginEditorLayout.h"

#include "core/MultiScoperState.h"
#include "core/interfaces/IAudioDataProvider.h"

namespace multiscoper
{

PluginEditorLayout::PluginEditorLayout(juce::Component& editor, juce::Viewport& viewport,
                                       PaneContainerComponent& content, SidebarComponent& sidebar,
                                       StatusBarComponent& statusBar, IAudioDataProvider& dataProvider)
    : editor_(editor)
    , viewport_(viewport)
    , content_(content)
    , sidebar_(sidebar)
    , statusBar_(statusBar)
    , dataProvider_(dataProvider)
{
}

void PluginEditorLayout::resized()
{
    auto bounds = editor_.getLocalBounds();

    // Status bar, unless the user hid it
    if (statusBar_.isVisible())
        statusBar_.setBounds(bounds.removeFromBottom(STATUS_BAR_HEIGHT));

    // Sidebar on right
    int const sidebarWidth = sidebar_.getEffectiveWidth();
    auto const sidebarBounds = bounds.removeFromRight(sidebarWidth);
    sidebar_.setBounds(sidebarBounds);

    // Main content area (left of sidebar)
    viewport_.setBounds(bounds);
}

void PluginEditorLayout::updateLayout(const std::vector<std::unique_ptr<PaneComponent>>& paneComponents)
{
    auto const& layoutManager = dataProvider_.getState().getLayoutManager();

    // Use viewport's own bounds - this is the space available for content
    // Note: getViewArea() returns the visible portion of CONTENT, not viewport size
    auto availableArea = viewport_.getLocalBounds();

    // Ensure minimum dimensions to prevent zero-size components
    int const availableWidth = std::max(MIN_CONTENT_WIDTH, availableArea.getWidth());
    int const availableHeight = std::max(MIN_CONTENT_HEIGHT, availableArea.getHeight());
    availableArea = juce::Rectangle<int>(0, 0, availableWidth, availableHeight);

    // Calculate content size based on number of panes
    int const numPanes = static_cast<int>(paneComponents.size());
    if (numPanes == 0)
    {
        content_.setSize(availableArea.getWidth(), availableArea.getHeight());
        return;
    }

    int const numCols = layoutManager.getColumnCount();
    content_.setColumnCount(numCols);

    // Use the densest column to size content height so panes don't collapse when
    // users intentionally stack many panes in one column.
    int maxRowsInColumn = 1;
    for (int col = 0; col < numCols; ++col)
    {
        maxRowsInColumn = std::max(maxRowsInColumn, layoutManager.getPaneCountInColumn(col));
    }

    int const paneHeight = std::max(MIN_PANE_HEIGHT, availableArea.getHeight() / maxRowsInColumn);
    content_.setSize(availableArea.getWidth(), paneHeight * maxRowsInColumn);

    // Position panes
    for (int i = 0; i < numPanes; ++i)
    {
        auto const bounds =
            layoutManager.getPaneBounds(i, juce::Rectangle<int>(0, 0, content_.getWidth(), content_.getHeight()));
        paneComponents[static_cast<size_t>(i)]->setBounds(bounds);
    }
}

} // namespace multiscoper
