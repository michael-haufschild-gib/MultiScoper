/*
    MultiScoper - Pane Layout Tests
*/

#include "core/Pane.h"

#include <gtest/gtest.h>

using namespace multiscoper;

class PaneLayoutManagerTest : public ::testing::Test
{
protected:
    PaneLayoutManager manager;

    void SetUp() override {}
};

// Test: Add and remove panes
TEST_F(PaneLayoutManagerTest, AddRemovePanes)
{
    EXPECT_EQ(manager.getPaneCount(), 0);

    Pane pane1;
    pane1.setOrderIndex(0);
    manager.addPane(pane1);
    EXPECT_EQ(manager.getPaneCount(), 1);

    Pane pane2;
    pane2.setOrderIndex(1);
    manager.addPane(pane2);
    EXPECT_EQ(manager.getPaneCount(), 2);

    manager.removePane(pane1.getId());
    EXPECT_EQ(manager.getPaneCount(), 1);
}

// Test: Column layout
TEST_F(PaneLayoutManagerTest, ColumnLayout)
{
    EXPECT_EQ(manager.getColumnLayout(), ColumnLayout::Single);
    EXPECT_EQ(manager.getColumnCount(), 1);

    manager.setColumnLayout(ColumnLayout::Double);
    EXPECT_EQ(manager.getColumnLayout(), ColumnLayout::Double);
    EXPECT_EQ(manager.getColumnCount(), 2);

    manager.setColumnLayout(ColumnLayout::Triple);
    EXPECT_EQ(manager.getColumnLayout(), ColumnLayout::Triple);
    EXPECT_EQ(manager.getColumnCount(), 3);
}

// Test: Pane column assignment (row-major)
TEST_F(PaneLayoutManagerTest, PaneColumnAssignment)
{
    manager.setColumnLayout(ColumnLayout::Triple);

    // Row-major: 0->col0, 1->col1, 2->col2, 3->col0, etc.
    EXPECT_EQ(manager.getColumnForPane(0), 0);
    EXPECT_EQ(manager.getColumnForPane(1), 1);
    EXPECT_EQ(manager.getColumnForPane(2), 2);
    EXPECT_EQ(manager.getColumnForPane(3), 0);
    EXPECT_EQ(manager.getColumnForPane(4), 1);
    EXPECT_EQ(manager.getColumnForPane(5), 2);
}

// Test: Pane bounds calculation
TEST_F(PaneLayoutManagerTest, PaneBoundsCalculation)
{
    manager.setColumnLayout(ColumnLayout::Double);

    for (int i = 0; i < 4; ++i)
    {
        Pane pane;
        pane.setOrderIndex(i);
        manager.addPane(pane);
    }

    juce::Rectangle<int> const availableArea(0, 0, 800, 600);

    // 4 panes in 2 columns = 2 rows
    auto const bounds0 = manager.getPaneBounds(0, availableArea);
    auto const bounds1 = manager.getPaneBounds(1, availableArea);
    auto const bounds2 = manager.getPaneBounds(2, availableArea);
    auto const bounds3 = manager.getPaneBounds(3, availableArea);

    // First row: panes 0 and 1
    EXPECT_LT(bounds0.getX(), bounds1.getX());
    EXPECT_EQ(bounds0.getY(), bounds1.getY());

    // Second row: panes 2 and 3
    EXPECT_LT(bounds2.getX(), bounds3.getX());
    EXPECT_EQ(bounds2.getY(), bounds3.getY());

    // Row separation
    EXPECT_GT(bounds2.getY(), bounds0.getY());
}

// Test: Move pane
TEST_F(PaneLayoutManagerTest, MovePane)
{
    Pane pane0;
    Pane pane1;
    Pane pane2;
    pane0.setOrderIndex(0);
    pane0.setName("A");
    pane1.setOrderIndex(1);
    pane1.setName("B");
    pane2.setOrderIndex(2);
    pane2.setName("C");

    manager.addPane(pane0);
    manager.addPane(pane1);
    manager.addPane(pane2);

    // Move first pane to end
    manager.movePane(pane0.getId(), 2);

    const auto& panes = manager.getPanes();
    EXPECT_EQ(panes[0].getName(), "B");
    EXPECT_EQ(panes[1].getName(), "C");
    EXPECT_EQ(panes[2].getName(), "A");
}

// Test: Single column pane width - should use full available width
TEST_F(PaneLayoutManagerTest, SingleColumnPaneWidth)
{
    manager.setColumnLayout(ColumnLayout::Single);

    Pane pane;
    pane.setOrderIndex(0);
    manager.addPane(pane);

    juce::Rectangle<int> const availableArea(0, 0, 900, 600);
    auto const bounds = manager.getPaneBounds(0, availableArea);

    // In single column, pane width should be close to full width (minus 2*margin=4)
    const int margin = 2;
    int const expectedWidth = availableArea.getWidth() - 2 * margin;
    EXPECT_EQ(bounds.getWidth(), expectedWidth);
    EXPECT_EQ(bounds.getX(), margin);
}

// Test: Double column pane width - each pane should be half width
TEST_F(PaneLayoutManagerTest, DoubleColumnPaneWidth)
{
    manager.setColumnLayout(ColumnLayout::Double);

    // Add 2 panes (one per column after redistribution)
    Pane pane0;
    Pane pane1;
    pane0.setOrderIndex(0);
    pane1.setOrderIndex(1);
    manager.addPane(pane0);
    manager.addPane(pane1);

    juce::Rectangle<int> const availableArea(0, 0, 900, 600);
    auto const bounds0 = manager.getPaneBounds(0, availableArea);
    auto const bounds1 = manager.getPaneBounds(1, availableArea);

    // In double column, each pane width should be half (minus margins)
    const int margin = 2;
    int const columnWidth = availableArea.getWidth() / 2;
    int const expectedPaneWidth = columnWidth - 2 * margin;

    EXPECT_EQ(bounds0.getWidth(), expectedPaneWidth);
    EXPECT_EQ(bounds1.getWidth(), expectedPaneWidth);

    // First pane in first column, second pane in second column
    EXPECT_EQ(bounds0.getX(), margin);
    EXPECT_EQ(bounds1.getX(), columnWidth + margin);
}

// Test: Triple column pane width - each pane should be one-third width
TEST_F(PaneLayoutManagerTest, TripleColumnPaneWidth)
{
    manager.setColumnLayout(ColumnLayout::Triple);

    // Add 3 panes (one per column after redistribution)
    Pane pane0;
    Pane pane1;
    Pane pane2;
    pane0.setOrderIndex(0);
    pane1.setOrderIndex(1);
    pane2.setOrderIndex(2);
    manager.addPane(pane0);
    manager.addPane(pane1);
    manager.addPane(pane2);

    juce::Rectangle<int> const availableArea(0, 0, 900, 600);
    auto const bounds0 = manager.getPaneBounds(0, availableArea);
    auto const bounds1 = manager.getPaneBounds(1, availableArea);
    auto const bounds2 = manager.getPaneBounds(2, availableArea);

    // In triple column, each pane width should be one-third (minus margins)
    const int margin = 2;
    int const columnWidth = availableArea.getWidth() / 3; // 300 pixels each
    int const expectedPaneWidth = columnWidth - 2 * margin;

    EXPECT_EQ(bounds0.getWidth(), expectedPaneWidth);
    EXPECT_EQ(bounds1.getWidth(), expectedPaneWidth);
    EXPECT_EQ(bounds2.getWidth(), expectedPaneWidth);

    // Each pane should start at correct column position
    EXPECT_EQ(bounds0.getX(), margin);
    EXPECT_EQ(bounds1.getX(), columnWidth + margin);
    EXPECT_EQ(bounds2.getX(), 2 * columnWidth + margin);
}

// Test: Move pane between columns
TEST_F(PaneLayoutManagerTest, MovePaneBetweenColumns)
{
    manager.setColumnLayout(ColumnLayout::Double);

    Pane pane0;
    Pane pane1;
    pane0.setOrderIndex(0);
    pane0.setName("A");
    pane1.setOrderIndex(1);
    pane1.setName("B");
    manager.addPane(pane0);
    manager.addPane(pane1);

    // Initially pane0 should be in column 0, pane1 in column 1
    auto const* p0 = manager.getPane(pane0.getId());
    auto const* p1 = manager.getPane(pane1.getId());
    EXPECT_EQ(p0->getColumnIndex(), 0);
    EXPECT_EQ(p1->getColumnIndex(), 1);

    // Move pane0 to column 1
    manager.movePaneToColumn(pane0.getId(), 1, 0);

    // Now pane0 should be in column 1
    EXPECT_EQ(p0->getColumnIndex(), 1);
}

// Test: Redistribute panes when column layout changes
TEST_F(PaneLayoutManagerTest, RedistributePanesOnLayoutChange)
{
    // Start with 4 panes in single column
    manager.setColumnLayout(ColumnLayout::Single);

    for (int i = 0; i < 4; ++i)
    {
        Pane pane;
        pane.setOrderIndex(i);
        manager.addPane(pane);
    }

    // All panes should be in column 0
    for (const auto& pane : manager.getPanes())
    {
        EXPECT_EQ(pane.getColumnIndex(), 0);
    }

    // Change to double column
    manager.setColumnLayout(ColumnLayout::Double);

    // Panes should be redistributed round-robin: 0,2 in col0, 1,3 in col1
    const auto& panes = manager.getPanes();
    EXPECT_EQ(panes[0].getColumnIndex(), 0);
    EXPECT_EQ(panes[1].getColumnIndex(), 1);
    EXPECT_EQ(panes[2].getColumnIndex(), 0);
    EXPECT_EQ(panes[3].getColumnIndex(), 1);

    // Change to triple column
    manager.setColumnLayout(ColumnLayout::Triple);

    // Panes should be redistributed: 0,3 in col0, 1 in col1, 2 in col2
    EXPECT_EQ(panes[0].getColumnIndex(), 0);
    EXPECT_EQ(panes[1].getColumnIndex(), 1);
    EXPECT_EQ(panes[2].getColumnIndex(), 2);
    EXPECT_EQ(panes[3].getColumnIndex(), 0);
}

// Test: Pane count per column
TEST_F(PaneLayoutManagerTest, PaneCountPerColumn)
{
    manager.setColumnLayout(ColumnLayout::Triple);

    // Add 5 panes
    for (int i = 0; i < 5; ++i)
    {
        Pane pane;
        pane.setOrderIndex(i);
        manager.addPane(pane);
    }

    // Distribution: col0=2, col1=2, col2=1 (round-robin: 0->col0, 1->col1, 2->col2, 3->col0, 4->col1)
    EXPECT_EQ(manager.getPaneCountInColumn(0), 2);
    EXPECT_EQ(manager.getPaneCountInColumn(1), 2);
    EXPECT_EQ(manager.getPaneCountInColumn(2), 1);
}

// Test: Get panes in specific column
TEST_F(PaneLayoutManagerTest, GetPanesInColumn)
{
    manager.setColumnLayout(ColumnLayout::Double);

    Pane pane0;
    Pane pane1;
    Pane pane2;
    Pane pane3;
    pane0.setOrderIndex(0);
    pane0.setName("A");
    pane1.setOrderIndex(1);
    pane1.setName("B");
    pane2.setOrderIndex(2);
    pane2.setName("C");
    pane3.setOrderIndex(3);
    pane3.setName("D");

    manager.addPane(pane0);
    manager.addPane(pane1);
    manager.addPane(pane2);
    manager.addPane(pane3);

    // Column 0: A, C (indices 0, 2)
    // Column 1: B, D (indices 1, 3)
    auto col0Panes = manager.getPanesInColumn(0);
    auto col1Panes = manager.getPanesInColumn(1);

    ASSERT_EQ(col0Panes.size(), 2);
    ASSERT_EQ(col1Panes.size(), 2);

    EXPECT_EQ(col0Panes[0]->getName(), "A");
    EXPECT_EQ(col0Panes[1]->getName(), "C");
    EXPECT_EQ(col1Panes[0]->getName(), "B");
    EXPECT_EQ(col1Panes[1]->getName(), "D");
}

// Test: Pane height distribution within a column
TEST_F(PaneLayoutManagerTest, PaneHeightDistribution)
{
    manager.setColumnLayout(ColumnLayout::Single);

    // Add 2 panes with equal height ratio
    Pane pane0;
    Pane pane1;
    pane0.setOrderIndex(0);
    pane0.setHeightRatio(0.5f);
    pane1.setOrderIndex(1);
    pane1.setHeightRatio(0.5f);
    manager.addPane(pane0);
    manager.addPane(pane1);

    juce::Rectangle<int> const availableArea(0, 0, 800, 600);
    auto const bounds0 = manager.getPaneBounds(0, availableArea);
    auto const bounds1 = manager.getPaneBounds(1, availableArea);

    // Each pane should get approximately half the height
    // Note: there are margins, so heights won't be exactly 300
    EXPECT_GT(bounds0.getHeight(), 250);
    EXPECT_GT(bounds1.getHeight(), 250);

    // Pane1 should be below pane0
    EXPECT_GT(bounds1.getY(), bounds0.getY());
}
