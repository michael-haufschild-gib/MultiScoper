/*
    MultiScoper - Coordinator Lifecycle Tests
    Tests for coordinator construction, destruction, and registration
*/

#include "ui/layout/LayoutCoordinator.h"
#include "ui/layout/SourceCoordinator.h"
#include "ui/theme/ThemeCoordinator.h"

#include "MultiScoperTestFixtures.h"

#include <atomic>
#include <gtest/gtest.h>

using namespace multiscoper;
using namespace multiscoper::test;

// =============================================================================
// SourceCoordinator Lifecycle Tests
// =============================================================================

TEST(SourceCoordinatorLifecycleTests, RegistrationOnConstruction)
{
    MockInstanceRegistry mockRegistry;
    std::atomic<int> callbackCount{0};

    EXPECT_EQ(mockRegistry.getListenerCount(), 0);

    {
        SourceCoordinator const coordinator(mockRegistry, [&callbackCount] { ++callbackCount; });
        EXPECT_EQ(mockRegistry.getListenerCount(), 1);
    }

    // After destruction
    EXPECT_EQ(mockRegistry.getListenerCount(), 0);
}

TEST(SourceCoordinatorLifecycleTests, NoCopyConstruction)
{
    EXPECT_FALSE(std::is_copy_constructible_v<SourceCoordinator>);
    EXPECT_FALSE(std::is_copy_assignable_v<SourceCoordinator>);
}

// =============================================================================
// ThemeCoordinator Lifecycle Tests
// =============================================================================

TEST(ThemeCoordinatorLifecycleTests, RegistrationOnConstruction)
{
    MockThemeService mockThemeService;
    std::atomic<int> callbackCount{0};
    ColorTheme lastReceivedTheme;

    EXPECT_EQ(mockThemeService.getListenerCount(), 0);

    {
        ThemeCoordinator const coordinator(mockThemeService,
                                           [&callbackCount, &lastReceivedTheme](const ColorTheme& theme) {
                                               ++callbackCount;
                                               lastReceivedTheme = theme;
                                           });
        EXPECT_EQ(mockThemeService.getListenerCount(), 1);
    }

    // After destruction
    EXPECT_EQ(mockThemeService.getListenerCount(), 0);
}

TEST(ThemeCoordinatorLifecycleTests, NoCopyConstruction)
{
    EXPECT_FALSE(std::is_copy_constructible_v<ThemeCoordinator>);
    EXPECT_FALSE(std::is_copy_assignable_v<ThemeCoordinator>);
}

// =============================================================================
// LayoutCoordinator Lifecycle Tests
// =============================================================================

TEST(LayoutCoordinatorLifecycleTests, RegistrationAndCallback)
{
    WindowLayout layout;
    std::atomic<int> callbackCount{0};

    {
        LayoutCoordinator const coordinator(layout, [&callbackCount] { ++callbackCount; });

        // Trigger a layout change
        layout.setSidebarWidth(layout.getSidebarWidth() + 50);

        EXPECT_EQ(callbackCount, 1);
    }
}

TEST(LayoutCoordinatorLifecycleTests, NoCopyConstruction)
{
    EXPECT_FALSE(std::is_copy_constructible_v<LayoutCoordinator>);
    EXPECT_FALSE(std::is_copy_assignable_v<LayoutCoordinator>);
}