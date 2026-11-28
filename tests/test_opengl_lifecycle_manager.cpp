/*
    MultiScoper - OpenGL context configuration tests
*/

#include "ui/controllers/OpenGLLifecycleManager.h"

#include <gtest/gtest.h>

using namespace multiscoper;

#if MULTISCOPER_ENABLE_OPENGL

// Bug caught: after the JUCE 9 migration the context asked for version 3.3 but
// kept JUCE's default compatibility profile. macOS then created a legacy 2.1
// context, every "#version 330 core" shader failed to compile and GPU mode drew
// nothing at all.
TEST(OpenGLLifecycleManagerTest, RequestsACoreProfileThatCompilesTheGlsl330Shaders)
{
    juce::OpenGLContext context;
    ASSERT_EQ(context.getPreferredProfile(), juce::OpenGLContext::Profile::compatibility)
        << "precondition: JUCE's desktop default is the profile that breaks our shaders";

    OpenGLLifecycleManager::configureContext(context);

    EXPECT_EQ(context.getPreferredProfile(), juce::OpenGLContext::Profile::core);
    EXPECT_GE(context.getPreferredVersion(), (juce::OpenGLVersion{3, 3}));
}

#endif
