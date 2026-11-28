/*
    MultiScoper - Sidebar Component Tests
*/

#include "core/InstanceRegistry.h"
#include "core/MemoryBudgetManager.h"
#include "core/ServiceContext.h"
#include "ui/layout/SidebarComponent.h"
#include "ui/layout/WindowLayout.h"

#include "MultiScoperTestFixtures.h"
#include "plugin/PluginProcessor.h"
#include "rendering/PresetManager.h"
#include "rendering/ShaderRegistry.h"

#include <gtest/gtest.h>

using namespace multiscoper;

class SidebarComponentTest : public ::testing::Test
{
protected:
    std::unique_ptr<InstanceRegistry> registry_;
    std::unique_ptr<ThemeManager> themeManager_;
    std::unique_ptr<ShaderRegistry> shaderRegistry_;
    std::unique_ptr<PresetManager> presetManager_;
    FramePacer framePacer_;
    std::unique_ptr<MemoryBudgetManager> memoryBudgetManager_;
    std::unique_ptr<MultiScoperPluginProcessor> processor_;
    std::unique_ptr<SidebarComponent> sidebar_;

    void SetUp() override
    {
        registry_ = std::make_unique<InstanceRegistry>();
        themeManager_ = std::make_unique<ThemeManager>();
        shaderRegistry_ = std::make_unique<ShaderRegistry>();
        presetManager_ = std::make_unique<PresetManager>();
        memoryBudgetManager_ = std::make_unique<MemoryBudgetManager>();

        processor_ = multiscoper::test::makeProcessor(*registry_, *themeManager_, *shaderRegistry_, *presetManager_,
                                                      *memoryBudgetManager_);

        ServiceContext context{.instanceRegistry = *registry_,
                               .themeService = *themeManager_,
                               .shaderRegistry = *shaderRegistry_,
                               .presetManager = *presetManager_,
                               .framePacer = framePacer_};
        sidebar_ = std::make_unique<SidebarComponent>(context);
    }

    SidebarResizeHandle* findResizeHandle() const
    {
        for (int i = 0; i < sidebar_->getNumChildComponents(); ++i)
        {
            if (auto* handle = dynamic_cast<SidebarResizeHandle*>(sidebar_->getChildComponent(i)))
                return handle;
        }

        return nullptr;
    }
};

TEST_F(SidebarComponentTest, ResizeDragUsesGestureStartWidthForEachUpdate)
{
    sidebar_->setSidebarWidth(300);

    auto* resizeHandle = findResizeHandle();
    ASSERT_NE(resizeHandle, nullptr);
    ASSERT_TRUE(static_cast<bool>(resizeHandle->onResizeStart));
    ASSERT_TRUE(static_cast<bool>(resizeHandle->onResizeDrag));

    resizeHandle->onResizeStart();

    resizeHandle->onResizeDrag(-10); // Drag left by 10px -> width +10
    EXPECT_EQ(sidebar_->getSidebarWidth(), 310);
    // Bug caught: the drag changed the stored width but not the one the layout reads,
    // so the sidebar on screen stayed put while the mouse moved
    EXPECT_EQ(sidebar_->getEffectiveWidth(), 310) << "the sidebar follows the mouse";

    resizeHandle->onResizeDrag(-20); // Drag left by 20px total -> width +20
    EXPECT_EQ(sidebar_->getSidebarWidth(), 320);
    EXPECT_EQ(sidebar_->getEffectiveWidth(), 320);
}

TEST_F(SidebarComponentTest, SnappingACollapsingSidebarLandsOnTheCollapsedWidth)
{
    sidebar_->setSidebarWidth(420);
    sidebar_->setCollapsed(true);

    sidebar_->snapWidthToTarget();

    EXPECT_EQ(sidebar_->getEffectiveWidth(), WindowLayout::COLLAPSED_SIDEBAR_WIDTH);
    EXPECT_EQ(sidebar_->getSidebarWidth(), 420) << "expanding again restores the width";
}
