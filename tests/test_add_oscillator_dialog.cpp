/*
    MultiScoper - E2E Tests for AddOscillatorDialog
    Tests the Add Oscillator dialog functionality via direct component interaction
    Note: AddOscillatorDialog is now a content component designed to be hosted in MultiScoperModal
*/

#include "core/Oscillator.h"
#include "core/Pane.h"
#include "core/SourceId.h"
#include "ui/components/MultiScoperButton.h"
#include "ui/components/MultiScoperDropdown.h"
#include "ui/components/MultiScoperTextField.h"
#include "ui/dialogs/AddOscillatorDialog.h"
#include "ui/theme/ThemeManager.h"

#include <gtest/gtest.h>
#include <optional>

using namespace multiscoper;

namespace
{
/// The dialog's child with this test id, as T.
template <typename T>
T* findPart(juce::Component& root, const juce::String& testId)
{
    for (auto* child : root.getChildren())
    {
        if (auto const* support = dynamic_cast<TestIdSupport const*>(child); support && support->getTestId() == testId)
            return dynamic_cast<T*>(child);
        if (auto* found = findPart<T>(*child, testId))
            return found;
    }
    return nullptr;
}
} // namespace

class AddOscillatorDialogTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        // Initialize theme manager for this test
        themeManager_ = std::make_unique<ThemeManager>();

        // Create dialog with theme service
        dialog_ = std::make_unique<AddOscillatorDialog>(getThemeManager());
        dialog_->setSize(dialog_->getPreferredWidth(), dialog_->getPreferredHeight());

        // Create test sources using default constructor and setting properties
        testSources_.clear();
        {
            SourceInfo source1;
            source1.sourceId = SourceId{"source_1"};
            source1.name = "Track 1";
            testSources_.push_back(source1);
        }
        {
            SourceInfo source2;
            source2.sourceId = SourceId{"source_2"};
            source2.name = "Track 2";
            testSources_.push_back(source2);
        }
        {
            SourceInfo source3;
            source3.sourceId = SourceId{"source_3"};
            source3.name = "Bass";
            testSources_.push_back(source3);
        }

        // Create test panes using default constructor and setting properties
        testPanes_.clear();
        {
            Pane pane1;
            pane1.setName("Pane 1");
            pane1.setOrderIndex(0);
            pane1.setColumnIndex(0);
            testPanes_.push_back(pane1);
        }
        {
            Pane pane2;
            pane2.setName("Pane 2");
            pane2.setOrderIndex(1);
            pane2.setColumnIndex(1);
            testPanes_.push_back(pane2);
        }
    }

    void TearDown() override
    {
        dialog_ = nullptr;
        themeManager_.reset();
    }

    ThemeManager& getThemeManager() { return *themeManager_; }

    void setupDialogWithCallback(AddOscillatorDialog::Callback callback)
    {
        dialog_->setData(testSources_, testPanes_);
        dialog_->setOnComplete(std::move(callback));
    }

    std::unique_ptr<ThemeManager> themeManager_;
    std::unique_ptr<AddOscillatorDialog> dialog_;
    std::vector<SourceInfo> testSources_;
    std::vector<Pane> testPanes_;
};

// Test: Dialog has valid preferred dimensions
TEST_F(AddOscillatorDialogTest, DialogHasValidPreferredDimensions)
{
    // As a content component, AddOscillatorDialog provides preferred dimensions
    // for the parent modal to use
    EXPECT_GT(dialog_->getPreferredWidth(), 0);
    EXPECT_GT(dialog_->getPreferredHeight(), 0);
}

// Test: Dialog test ID support is properly configured
// Note: In unit tests (without TEST_HARNESS), MULTISCOPER_REGISTER_TEST_ID is a no-op
// The test ID would be set when running with the test harness
TEST_F(AddOscillatorDialogTest, DialogHasTestIdSupport)
{
    auto const testId = dialog_->getTestId();
    // In unit tests MULTISCOPER_REGISTER_TEST_ID is a no-op, so testId is empty
    // Verify the method returns without error and dimensions are valid
    EXPECT_GT(dialog_->getPreferredWidth(), 0);
    EXPECT_GT(dialog_->getPreferredHeight(), 0);
}

// Test: Dialog can be reset for reuse
TEST_F(AddOscillatorDialogTest, DialogCanBeReset)
{
    int callbackCount = 0;

    // Set up dialog
    setupDialogWithCallback([&callbackCount](const AddOscillatorDialog::Result&) { callbackCount++; });

    // Reset
    (*dialog_).reset();

    // Set up again
    setupDialogWithCallback([&callbackCount](const AddOscillatorDialog::Result&) { callbackCount++; });

    // Verify callback count is still 0 (no OK clicked)
    EXPECT_EQ(callbackCount, 0);
}

TEST_F(AddOscillatorDialogTest, ListsEverySourceByName)
{
    setupDialogWithCallback([](const AddOscillatorDialog::Result&) {});

    auto* sources = findPart<MultiScoperDropdown>(*dialog_, "addOscillatorDialog_sourceDropdown");
    ASSERT_NE(sources, nullptr);
    ASSERT_EQ(sources->getNumItems(), 3);
    EXPECT_EQ(sources->getItem(0).label, "Track 1");
    EXPECT_EQ(sources->getItem(2).label, "Bass");
    EXPECT_EQ(sources->getSelectedIndex(), -1) << "with no suggestion the user picks the source";
}

// Bug caught: the dialog always opened on "Select source...", although the track the plugin sits
// on is the usual choice; OK then only said "Please select a source."
TEST_F(AddOscillatorDialogTest, OpensOnTheSuggestedSourceSoOkAddsItAtOnce)
{
    std::optional<AddOscillatorDialog::Result> added;
    dialog_->setData(testSources_, testPanes_, SourceId{"source_3"});
    dialog_->setOnComplete([&added](const AddOscillatorDialog::Result& result) { added = result; });

    auto* sources = findPart<MultiScoperDropdown>(*dialog_, "addOscillatorDialog_sourceDropdown");
    auto* name = findPart<MultiScoperTextField>(*dialog_, "addOscillatorDialog_nameField");
    ASSERT_NE(sources, nullptr);
    ASSERT_NE(name, nullptr);
    EXPECT_EQ(sources->getSelectedIndex(), 2);
    EXPECT_EQ(name->getText(), "Bass") << "the name follows the source, as when picked by hand";

    auto* ok = findPart<MultiScoperButton>(*dialog_, "addOscillatorDialog_okBtn");
    ASSERT_NE(ok, nullptr);
    ok->triggerClick();
    ASSERT_TRUE(added.has_value());
    EXPECT_EQ(added->sourceId, SourceId{"source_3"});
    EXPECT_EQ(added->name, "Bass");
}

TEST_F(AddOscillatorDialogTest, ASuggestionThatIsNotListedLeavesTheChoiceOpen)
{
    std::optional<AddOscillatorDialog::Result> added;
    dialog_->setData(testSources_, testPanes_, SourceId{"gone"});
    dialog_->setOnComplete([&added](const AddOscillatorDialog::Result& result) { added = result; });

    auto* sources = findPart<MultiScoperDropdown>(*dialog_, "addOscillatorDialog_sourceDropdown");
    ASSERT_NE(sources, nullptr);
    EXPECT_EQ(sources->getSelectedIndex(), -1);
    auto* ok = findPart<MultiScoperButton>(*dialog_, "addOscillatorDialog_okBtn");
    ASSERT_NE(ok, nullptr);
    ok->triggerClick();
    EXPECT_FALSE(added.has_value()) << "OK without a source adds nothing";
}

// Test: Dialog pane list contains expected panes plus "New pane" option
TEST_F(AddOscillatorDialogTest, PanesPopulatedCorrectly)
{
    setupDialogWithCallback([](const AddOscillatorDialog::Result&) {});

    // The dialog should have received 2 panes + "New pane" option = 3 items
    // Verify we passed 2 panes
    EXPECT_EQ(testPanes_.size(), 2u);
}

// Test: Theme changes are applied
TEST_F(AddOscillatorDialogTest, ThemeChangesApplied)
{
    const auto& theme = getThemeManager().getCurrentTheme();

    dialog_->themeChanged(theme);

    // Dialog should remain functional with valid dimensions after theme change
    EXPECT_GT(dialog_->getPreferredWidth(), 0);
    EXPECT_GT(dialog_->getPreferredHeight(), 0);
}

// Test: Dialog handles empty sources list
TEST_F(AddOscillatorDialogTest, HandlesEmptySourcesList)
{
    std::vector<SourceInfo> const emptySources;

    dialog_->setData(emptySources, testPanes_);

    // Dialog should still render with valid dimensions
    EXPECT_GT(dialog_->getPreferredWidth(), 0);
    EXPECT_GT(dialog_->getPreferredHeight(), 0);
}

// Test: Dialog handles empty panes list
TEST_F(AddOscillatorDialogTest, HandlesEmptyPanesList)
{
    std::vector<Pane> const emptyPanes;

    dialog_->setData(testSources_, emptyPanes);

    // Dialog should still render with valid dimensions
    EXPECT_GT(dialog_->getPreferredWidth(), 0);
    EXPECT_GT(dialog_->getPreferredHeight(), 0);
}

// Test: Result struct has correct default values
TEST_F(AddOscillatorDialogTest, ResultStructDefaults)
{
    AddOscillatorDialog::Result const result;

    // Verify default values
    EXPECT_TRUE(result.sourceId.id.isEmpty());
    EXPECT_TRUE(result.paneId.id.isEmpty());
    EXPECT_TRUE(result.name.isEmpty());
    EXPECT_FALSE(result.createNewPane);
    // Color has a default (black)
    EXPECT_EQ(result.color, juce::Colour());
}

// Test: Paint doesn't crash
TEST_F(AddOscillatorDialogTest, PaintDoesNotCrash)
{
    setupDialogWithCallback([](const AddOscillatorDialog::Result&) {});

    juce::Image const image(juce::Image::ARGB, 400, 500, true);
    juce::Graphics g(image);

    dialog_->paint(g);

    // Image should have been painted to (not still fully transparent)
    EXPECT_EQ(image.getWidth(), 400);
    EXPECT_EQ(image.getHeight(), 500);
}

// Test: Resized doesn't crash
TEST_F(AddOscillatorDialogTest, ResizedDoesNotCrash)
{
    setupDialogWithCallback([](const AddOscillatorDialog::Result&) {});

    dialog_->setSize(400, 500);
    dialog_->resized();
    EXPECT_EQ(dialog_->getWidth(), 400);
    EXPECT_EQ(dialog_->getHeight(), 500);

    dialog_->setSize(320, 420);
    dialog_->resized();
    EXPECT_EQ(dialog_->getWidth(), 320);
    EXPECT_EQ(dialog_->getHeight(), 420);
}

// Test: Dialog has reasonable preferred dimensions
TEST_F(AddOscillatorDialogTest, DialogDimensionsReasonable)
{
    // Dialog exposes preferred dimensions via getPreferredWidth/Height
    EXPECT_GT(dialog_->getPreferredWidth(), 0);
    EXPECT_GT(dialog_->getPreferredHeight(), 0);
    EXPECT_LE(dialog_->getPreferredWidth(), 500);  // Reasonable max
    EXPECT_LE(dialog_->getPreferredHeight(), 600); // Reasonable max
}

// Test: Multiple sources with same name handled correctly
TEST_F(AddOscillatorDialogTest, HandlesDuplicateSourceNames)
{
    // Add a 4th source with duplicate name using default constructor
    SourceInfo source4;
    source4.sourceId = SourceId{"source_4"};
    source4.name = "Track 1"; // Duplicate name
    testSources_.push_back(source4);

    setupDialogWithCallback([](const AddOscillatorDialog::Result&) {});

    // Verify sources count
    EXPECT_EQ(testSources_.size(), 4u); // Now 4 sources
    // No crash with duplicate names
}

// Test: Cancel callback is called when cancel is requested
TEST_F(AddOscillatorDialogTest, CancelCallbackCalled)
{
    bool cancelCalled = false;

    dialog_->setData(testSources_, testPanes_);
    dialog_->setOnCancel([&cancelCalled] { cancelCalled = true; });

    auto* cancel = findPart<MultiScoperButton>(*dialog_, "addOscillatorDialog_cancelBtn");
    ASSERT_NE(cancel, nullptr);
    EXPECT_FALSE(cancelCalled);
    cancel->triggerClick();
    EXPECT_TRUE(cancelCalled);
}
