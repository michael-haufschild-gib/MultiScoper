/*
    MultiScoper - Global Preferences Tests
    Tests for user-wide preference storage, defaults, persistence, and edge cases.

    Bug targets:
    - Defaults wrong type or value after fresh construction
    - set* not persisting (saveUnlocked not called)
    - get* returning stale values after set*
    - Concurrent reads and writes corrupting ValueTree
    - Corrupt preferences file crashing on load
    - Missing preferences directory preventing save
    - Listeners not told about a change, or told about a non-change
    - Tests reading or deleting the user's real preferences file
*/

#include "core/GlobalPreferences.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <gtest/gtest.h>
#include <thread>
#include <vector>

using namespace multiscoper;

class GlobalPreferencesTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        // A per-test file whose directory does not exist yet, never the user's own
        tempDir_ = juce::File::getSpecialLocation(juce::File::tempDirectory)
                       .getChildFile("multiscoper_prefs_" + juce::Uuid().toString());
        prefsFile_ = tempDir_.getChildFile("MultiScoper").getChildFile("preferences.xml");
        prefs_ = std::make_unique<GlobalPreferences>(prefsFile_);
    }

    void TearDown() override
    {
        prefs_.reset();
        tempDir_.deleteRecursively();
    }

    juce::File tempDir_;
    juce::File prefsFile_;
    std::unique_ptr<GlobalPreferences> prefs_;
};

// ============================================================================
// Default Values
// ============================================================================

TEST_F(GlobalPreferencesTest, DefaultThemeIsDarkProfessional)
{
    // Bug caught: default returning empty string instead of "Dark Professional"
    EXPECT_EQ(prefs_->getDefaultTheme(), juce::String("Dark Professional"));
}

TEST_F(GlobalPreferencesTest, DefaultColumnLayoutIsOne) { EXPECT_EQ(prefs_->getDefaultColumnLayout(), 1); }

TEST_F(GlobalPreferencesTest, DefaultShowStatusBarIsTrue) { EXPECT_TRUE(prefs_->getShowStatusBar()); }

TEST_F(GlobalPreferencesTest, DefaultTooltipsEnabledIsTrue) { EXPECT_TRUE(prefs_->getTooltipsEnabled()); }

TEST_F(GlobalPreferencesTest, DefaultSidebarWidthIs300) { EXPECT_EQ(prefs_->getDefaultSidebarWidth(), 300); }

TEST_F(GlobalPreferencesTest, DefaultEditorSizeIs1200By800)
{
    EXPECT_EQ(prefs_->getDefaultEditorWidth(), 1200);
    EXPECT_EQ(prefs_->getDefaultEditorHeight(), 800);
}

// ============================================================================
// Set-Then-Get Round Trip
// ============================================================================

TEST_F(GlobalPreferencesTest, SetAndGetTheme)
{
    prefs_->setDefaultTheme("Neon Green");
    EXPECT_EQ(prefs_->getDefaultTheme(), juce::String("Neon Green"));
}

TEST_F(GlobalPreferencesTest, SetAndGetColumnLayout)
{
    prefs_->setDefaultColumnLayout(3);
    EXPECT_EQ(prefs_->getDefaultColumnLayout(), 3);
}

TEST_F(GlobalPreferencesTest, SetAndGetShowStatusBar)
{
    prefs_->setShowStatusBar(false);
    EXPECT_FALSE(prefs_->getShowStatusBar());

    prefs_->setShowStatusBar(true);
    EXPECT_TRUE(prefs_->getShowStatusBar());
}

TEST_F(GlobalPreferencesTest, SetAndGetTooltipsEnabled)
{
    prefs_->setTooltipsEnabled(false);
    EXPECT_FALSE(prefs_->getTooltipsEnabled());
}

TEST_F(GlobalPreferencesTest, SetAndGetSidebarWidth)
{
    prefs_->setDefaultSidebarWidth(450);
    EXPECT_EQ(prefs_->getDefaultSidebarWidth(), 450);
}

// ============================================================================
// Edge Cases
// ============================================================================

TEST_F(GlobalPreferencesTest, EmptyThemeNameRoundTrip)
{
    // Bug caught: empty string stored as juce::var() instead of ""
    prefs_->setDefaultTheme("");
    EXPECT_EQ(prefs_->getDefaultTheme(), juce::String(""));
}

TEST_F(GlobalPreferencesTest, SpecialCharactersInThemeName)
{
    // Bug caught: XML special characters corrupting preferences file
    prefs_->setDefaultTheme("Theme <with> \"quotes\" & 'apostrophes'");
    EXPECT_EQ(prefs_->getDefaultTheme(), juce::String("Theme <with> \"quotes\" & 'apostrophes'"));
}

TEST_F(GlobalPreferencesTest, NegativeColumnLayout)
{
    // GlobalPreferences clamps column layout to valid ColumnLayout range [1, 3].
    prefs_->setDefaultColumnLayout(-5);
    EXPECT_EQ(prefs_->getDefaultColumnLayout(), 1);
}

TEST_F(GlobalPreferencesTest, ZeroSidebarWidth)
{
    // GlobalPreferences clamps sidebar width to WindowLayout bounds.
    prefs_->setDefaultSidebarWidth(0);
    EXPECT_EQ(prefs_->getDefaultSidebarWidth(), 200);
}

TEST_F(GlobalPreferencesTest, NegativeSidebarWidth)
{
    prefs_->setDefaultSidebarWidth(-100);
    EXPECT_EQ(prefs_->getDefaultSidebarWidth(), 200);
}

TEST_F(GlobalPreferencesTest, VeryLargeSidebarWidth)
{
    prefs_->setDefaultSidebarWidth(100000);
    EXPECT_EQ(prefs_->getDefaultSidebarWidth(), 800);
}

// The size a window closes at is the next new window's size: it must stay usable.
TEST_F(GlobalPreferencesTest, EditorSizeIsKeptWithinTheWindowLimits)
{
    prefs_->setDefaultEditorSize(10, 100000);
    EXPECT_EQ(prefs_->getDefaultEditorWidth(), 800);
    EXPECT_EQ(prefs_->getDefaultEditorHeight(), 2160);

    prefs_.reset();
    ASSERT_TRUE(prefsFile_.replaceWithText(
        R"(<?xml version="1.0"?><GlobalPreferences defaultEditorWidth="99999" defaultEditorHeight="-5"/>)"));
    GlobalPreferences const edited(prefsFile_);
    EXPECT_EQ(edited.getDefaultEditorWidth(), 3840) << "a hand-edited file is clamped on load";
    EXPECT_EQ(edited.getDefaultEditorHeight(), 600);
}

TEST_F(GlobalPreferencesTest, ThePluginKeepsPreferencesInTheUsersMultiScoperFolder)
{
    auto const userFile = GlobalPreferences::getUserPreferencesFile();
    EXPECT_EQ(userFile.getFileName(), juce::String("preferences.xml"));
    EXPECT_EQ(userFile.getParentDirectory().getFileName(), juce::String("MultiScoper"));
    EXPECT_EQ(prefs_->getPreferencesFile(), prefsFile_);
}

TEST_F(GlobalPreferencesTest, ASetterCreatesTheMissingPreferencesFolder)
{
    ASSERT_FALSE(prefsFile_.getParentDirectory().exists());
    prefs_->setTooltipsEnabled(false);
    EXPECT_TRUE(prefsFile_.existsAsFile());
}

// ============================================================================
// Change Notification
// ============================================================================

namespace
{
struct CountingListener : GlobalPreferences::Listener
{
    void globalPreferencesChanged() override { ++changes; }
    int changes = 0;
};
} // namespace

TEST_F(GlobalPreferencesTest, ChangingAPreferenceTellsEveryListenerOnce)
{
    // Bug caught: an open editor keeps showing tooltips after another instance's editor turned them off
    CountingListener first;
    CountingListener second;
    prefs_->addListener(&first);
    prefs_->addListener(&second);

    prefs_->setTooltipsEnabled(false);
    EXPECT_EQ(first.changes, 1);
    EXPECT_EQ(second.changes, 1);

    prefs_->setTooltipsEnabled(false);
    EXPECT_EQ(first.changes, 1) << "setting the value it already has is not a change";

    prefs_->removeListener(&second);
    prefs_->setTooltipsEnabled(true);
    EXPECT_EQ(first.changes, 2);
    EXPECT_EQ(second.changes, 1) << "a removed listener is not told";
    prefs_->removeListener(&first);
}

TEST_F(GlobalPreferencesTest, ResettingForgetsEveryChoiceAndTellsListenersOnce)
{
    prefs_->setTooltipsEnabled(false);
    prefs_->setShowStatusBar(false);
    prefs_->setDefaultColumnLayout(3);
    prefs_->setDefaultSidebarWidth(450);
    prefs_->setDefaultEditorSize(1500, 900);
    CountingListener listener;
    prefs_->addListener(&listener);

    prefs_->resetToDefaults();

    EXPECT_TRUE(prefs_->getTooltipsEnabled());
    EXPECT_TRUE(prefs_->getShowStatusBar());
    EXPECT_EQ(prefs_->getDefaultColumnLayout(), 1);
    EXPECT_EQ(prefs_->getDefaultSidebarWidth(), 300);
    EXPECT_EQ(prefs_->getDefaultEditorWidth(), 1200);
    EXPECT_EQ(listener.changes, 1) << "open editors follow the reset";

    prefs_->resetToDefaults();
    EXPECT_EQ(listener.changes, 1) << "resetting defaults is not a change";
    prefs_->removeListener(&listener);

    GlobalPreferences const reopened{prefsFile_};
    EXPECT_TRUE(reopened.getTooltipsEnabled()) << "the reset is saved";
    EXPECT_EQ(reopened.getDefaultSidebarWidth(), 300);
}

TEST_F(GlobalPreferencesTest, InMemoryPreferencesNeverTouchTheDisk)
{
    // Bug caught: tests that build processors overwrote the user's preferences file
    auto const userFile = GlobalPreferences::getUserPreferencesFile();
    auto const userFileModified = userFile.getLastModificationTime();

    GlobalPreferences inMemory{juce::File{}};
    inMemory.setTooltipsEnabled(false);
    inMemory.setDefaultTheme("Only In Memory");
    EXPECT_FALSE(inMemory.getTooltipsEnabled());
    EXPECT_EQ(inMemory.getPreferencesFile(), juce::File{});

    GlobalPreferences const another{juce::File{}};
    EXPECT_TRUE(another.getTooltipsEnabled()) << "nothing was saved for a new instance to load";
    EXPECT_EQ(userFile.getLastModificationTime(), userFileModified);
}

// ============================================================================
// Multiple Set Operations Preserve Latest Value
// ============================================================================

TEST_F(GlobalPreferencesTest, RapidSetOverwritesCorrectly)
{
    // Bug caught: race between save and subsequent set causing stale values
    for (int i = 1; i <= 3; ++i)
    {
        prefs_->setDefaultColumnLayout(i);
    }
    EXPECT_EQ(prefs_->getDefaultColumnLayout(), 3);
}

TEST_F(GlobalPreferencesTest, InterleavedSetsDontCorrupt)
{
    // Bug caught: setting different properties interleaved causes cross-property corruption
    prefs_->setDefaultTheme("Theme A");
    prefs_->setDefaultColumnLayout(2);
    prefs_->setShowStatusBar(false);
    prefs_->setDefaultTheme("Theme B");
    prefs_->setDefaultColumnLayout(3);

    EXPECT_EQ(prefs_->getDefaultTheme(), juce::String("Theme B"));
    EXPECT_EQ(prefs_->getDefaultColumnLayout(), 3);
    EXPECT_FALSE(prefs_->getShowStatusBar());
}

// ============================================================================
// Concurrent Access Safety
// ============================================================================

TEST_F(GlobalPreferencesTest, ConcurrentReadsDoNotCorruptDuringWrite)
{
    // Bug caught: mutex_ not held correctly, causing torn reads or ValueTree corruption.
    // GlobalPreferences holds the mutex during disk I/O, so writer throughput is low.
    // Instead of timing-based concurrency, we interleave explicit reads and writes
    // from two threads to verify correctness.

    // Pre-set to known state
    prefs_->setDefaultColumnLayout(5);
    prefs_->setDefaultTheme("ConcurrentTest");

    std::atomic<bool> writerDone{false};
    std::atomic<int> readErrors{0};

    // Writer: do a small number of writes (each involves disk I/O)
    std::thread writer([&] {
        for (int i = 0; i < 10; ++i)
        {
            prefs_->setDefaultColumnLayout((i % 8) + 1);
        }
        writerDone.store(true, std::memory_order_release);
    });

    // Reader: continuously read while writer is active
    std::thread reader([&] {
        while (!writerDone.load(std::memory_order_acquire))
        {
            int const cols = prefs_->getDefaultColumnLayout();
            if (cols < 1 || cols > 8)
                readErrors.fetch_add(1, std::memory_order_relaxed);
        }
    });

    writer.join();
    reader.join();

    EXPECT_EQ(readErrors.load(), 0) << "Reader saw invalid column layout during concurrent writes";

    // Final state must be deterministic (last write wins: (9 % 8) + 1 = 2)
    EXPECT_EQ(prefs_->getDefaultColumnLayout(), 2);
}

// ============================================================================
// Persistence Round-Trip via Save/Load
// ============================================================================

TEST_F(GlobalPreferencesTest, SaveAndLoadPreservesAllSettings)
{
    // Set non-default values for every property
    prefs_->setDefaultTheme("Custom Theme");
    prefs_->setDefaultColumnLayout(2);
    prefs_->setShowStatusBar(false);
    prefs_->setTooltipsEnabled(false);
    prefs_->setDefaultSidebarWidth(350);
    prefs_->setDefaultEditorSize(1600, 1000);

    // Force save (setters already call saveUnlocked)
    prefs_->save();

    // Create new instance — constructor calls load()
    auto prefs2 = std::make_unique<GlobalPreferences>(prefsFile_);

    EXPECT_EQ(prefs2->getDefaultTheme(), juce::String("Custom Theme"));
    EXPECT_EQ(prefs2->getDefaultColumnLayout(), 2);
    EXPECT_FALSE(prefs2->getShowStatusBar());
    EXPECT_FALSE(prefs2->getTooltipsEnabled());
    EXPECT_EQ(prefs2->getDefaultSidebarWidth(), 350);
    EXPECT_EQ(prefs2->getDefaultEditorWidth(), 1600);
    EXPECT_EQ(prefs2->getDefaultEditorHeight(), 1000);
}

// ============================================================================
// Corrupt / Wrong-Root File Recovery
// ============================================================================

TEST_F(GlobalPreferencesTest, LoadRejectsWrongRootXmlAndResavesWithCorrectRoot)
{
    // Bug caught: load() accepts any valid XML as preferences_ (including
    // wrong-root trees like <SomethingElse/>). This silently changes the
    // persisted format: subsequent save() writes the file with the wrong
    // root permanently. An audit tool or schema validator would flag the
    // file as invalid, and cross-version migration assumes the canonical
    // root is "GlobalPreferences".

    prefs_.reset();

    ASSERT_TRUE(prefsFile_.getParentDirectory().createDirectory());
    ASSERT_TRUE(
        prefsFile_.replaceWithText(R"(<?xml version="1.0"?><SomethingElse foo="bar" defaultTheme="Lurking"/>)"));

    // Construct — load() should reject the wrong root and fall back to defaults.
    auto prefs = std::make_unique<GlobalPreferences>(prefsFile_);

    // Fallback to defaults — the garbage "defaultTheme" in SomethingElse is ignored.
    EXPECT_EQ(prefs->getDefaultTheme(), juce::String("Dark Professional"));

    // Setter triggers save(), which should rewrite the file with the correct root.
    prefs->setDefaultTheme("Recovery Theme");

    // Verify the file on disk now has the CANONICAL root type.
    auto xml = juce::XmlDocument::parse(prefsFile_);
    ASSERT_NE(xml, nullptr);
    EXPECT_TRUE(xml->hasTagName("GlobalPreferences"))
        << "Expected root <GlobalPreferences/>, got <" << xml->getTagName() << "/>";

    // Reload preserves the recovery write.
    auto prefs2 = std::make_unique<GlobalPreferences>(prefsFile_);
    EXPECT_EQ(prefs2->getDefaultTheme(), juce::String("Recovery Theme"));
}

TEST_F(GlobalPreferencesTest, LoadRecoversFromMalformedXml)
{
    // Separate concern from wrong-root: bytes that aren't valid XML at all.
    // juce::XmlDocument::parse already fails gracefully here, but the test
    // guards the contract.
    prefs_.reset();

    ASSERT_TRUE(prefsFile_.getParentDirectory().createDirectory());
    ASSERT_TRUE(prefsFile_.replaceWithText("not xml at all <<<"));

    auto prefs = std::make_unique<GlobalPreferences>(prefsFile_);
    EXPECT_EQ(prefs->getDefaultTheme(), juce::String("Dark Professional"));

    prefs->setDefaultTheme("Recovery From Garbage");
    EXPECT_EQ(prefs->getDefaultTheme(), juce::String("Recovery From Garbage"));
}
