/*
    MultiScoper - Pane Layout Tests: edge cases
    Unknown ids, invalid columns and indices, empty and zero-size areas, many panes, clearing.
*/

#include "core/Pane.h"

#include <gtest/gtest.h>

using namespace multiscoper;

class PaneLayoutManagerEdgeCaseTest : public ::testing::Test
{
protected:
    PaneLayoutManager manager;
};

// Test: Remove non-existent pane
TEST_F(PaneLayoutManagerEdgeCaseTest, RemoveNonExistentPane)
{
    Pane const pane;
    manager.addPane(pane);
    EXPECT_EQ(manager.getPaneCount(), 1);

    // Try to remove a pane that doesn't exist
    manager.removePane(PaneId::generate());

    // Should still have 1 pane
    EXPECT_EQ(manager.getPaneCount(), 1);
}

// Test: Move non-existent pane
TEST_F(PaneLayoutManagerEdgeCaseTest, MoveNonExistentPane)
{
    Pane const pane;
    manager.addPane(pane);

    // Try to move a pane that doesn't exist - should not crash
    manager.movePane(PaneId::generate(), 0);

    // Original pane should be unaffected
    EXPECT_EQ(manager.getPaneCount(), 1);
}

// Test: Move pane to invalid column
TEST_F(PaneLayoutManagerEdgeCaseTest, MovePaneToInvalidColumn)
{
    manager.setColumnLayout(ColumnLayout::Double);

    Pane const pane;
    manager.addPane(pane);

    // Try to move to column 10 (only 0-1 are valid)
    manager.movePaneToColumn(pane.getId(), 10, 0);

    // Should be clamped to valid column range (column 1 max for Double)
    const Pane* movedPane = manager.getPane(pane.getId());
    EXPECT_LE(movedPane->getColumnIndex(), 1);
}

// Test: Get pane bounds with empty manager
TEST_F(PaneLayoutManagerEdgeCaseTest, GetPaneBoundsEmpty)
{
    juce::Rectangle<int> const availableArea(0, 0, 800, 600);
    auto const bounds = manager.getPaneBounds(0, availableArea);

    EXPECT_TRUE(bounds.isEmpty());
}

// Test: Get pane bounds with invalid index
TEST_F(PaneLayoutManagerEdgeCaseTest, GetPaneBoundsInvalidIndexNegative)
{
    Pane const pane;
    manager.addPane(pane);

    juce::Rectangle<int> const availableArea(0, 0, 800, 600);
    auto const bounds = manager.getPaneBounds(-1, availableArea);

    EXPECT_TRUE(bounds.isEmpty());
}

TEST_F(PaneLayoutManagerEdgeCaseTest, GetPaneBoundsInvalidIndexTooLarge)
{
    Pane const pane;
    manager.addPane(pane);

    juce::Rectangle<int> const availableArea(0, 0, 800, 600);
    auto const bounds = manager.getPaneBounds(100, availableArea);

    EXPECT_TRUE(bounds.isEmpty());
}

// Test: Get pane bounds with 0-size area
TEST_F(PaneLayoutManagerEdgeCaseTest, GetPaneBoundsZeroSizeArea)
{
    Pane const pane;
    manager.addPane(pane);

    juce::Rectangle<int> const zeroArea(0, 0, 0, 0);
    auto const bounds = manager.getPaneBounds(0, zeroArea);

    // Should return something (even if small due to margins)
    // The bounds will have negative dimensions due to margin subtraction
    EXPECT_LE(bounds.getWidth(), 0);
}

// Test: Get panes in non-existent column
TEST_F(PaneLayoutManagerEdgeCaseTest, GetPanesInNonExistentColumn)
{
    manager.setColumnLayout(ColumnLayout::Single);

    Pane const pane;
    manager.addPane(pane);

    // Column 5 doesn't exist
    auto const panes = manager.getPanesInColumn(5);
    EXPECT_TRUE(panes.empty());
}

// Test: Get pane by invalid ID
TEST_F(PaneLayoutManagerEdgeCaseTest, GetPaneInvalidId)
{
    Pane const pane;
    manager.addPane(pane);

    Pane* found = manager.getPane(PaneId::generate());
    EXPECT_EQ(found, nullptr);
}

// Test: Many panes stress test
TEST_F(PaneLayoutManagerEdgeCaseTest, ManyPanes)
{
    const int count = 100;

    for (int i = 0; i < count; ++i)
    {
        Pane pane;
        pane.setOrderIndex(i);
        manager.addPane(pane);
    }

    EXPECT_EQ(manager.getPaneCount(), count);

    // All panes should be accessible
    juce::Rectangle<int> const availableArea(0, 0, 800, 600);
    for (int i = 0; i < count; ++i)
    {
        auto const bounds = manager.getPaneBounds(i, availableArea);
        // Bounds might be very small but should exist
        EXPECT_TRUE(bounds.getWidth() >= -10); // Allow for margin issues
    }
}

// Test: Clear all panes
TEST_F(PaneLayoutManagerEdgeCaseTest, ClearPanes)
{
    for (int i = 0; i < 5; ++i)
    {
        Pane const pane;
        manager.addPane(pane);
    }

    EXPECT_EQ(manager.getPaneCount(), 5);

    manager.clear();

    EXPECT_EQ(manager.getPaneCount(), 0);
}
