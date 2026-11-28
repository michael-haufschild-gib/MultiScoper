/*
    MultiScoper - Dialog Tab order

    Every dialog's Tab stops, in the order JUCE's KeyboardFocusTraverser gives them: the order
    MultiScoperModal cycles through on Tab and Shift+Tab, and the first stop is where focus
    goes when the dialog opens. Real keyboard focus needs the app to be active, which test runs
    are not, so these tests check the order itself.
*/

#include "ui/components/MultiScoperButton.h"
#include "ui/components/MultiScoperColorSwatches.h"
#include "ui/components/MultiScoperTextField.h"
#include "ui/dialogs/AddOscillatorDialog.h"
#include "ui/dialogs/OscillatorColorDialog.h"
#include "ui/dialogs/OscillatorConfigDialog.h"
#include "ui/dialogs/SelectPaneDialog.h"
#include "ui/theme/ThemeManager.h"

#include "helpers/MockServices.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <set>
#include <string>
#include <typeinfo>
#include <vector>

namespace multiscoper
{
namespace
{

std::vector<juce::Component*> tabStops(juce::Component& dialog)
{
    return juce::KeyboardFocusTraverser().getAllComponents(&dialog);
}

std::string describe(const juce::Component& dialog, const std::vector<juce::Component*>& stops)
{
    std::string text;
    for (auto const* stop : stops)
    {
        auto const area = dialog.getLocalArea(stop, stop->getLocalBounds());
        text += std::string(typeid(*stop).name()) + " '" + stop->getName().toStdString() + "' at " +
                area.toString().toStdString() + "\n";
    }
    return text;
}

bool isTextFieldEditor(const juce::Component* stop)
{
    return dynamic_cast<const juce::TextEditor*>(stop) != nullptr &&
           dynamic_cast<const MultiScoperTextField*>(stop->getParentComponent()) != nullptr;
}

const MultiScoperButton* asButton(const juce::Component* stop) { return dynamic_cast<const MultiScoperButton*>(stop); }

/// Each stop once, and none of them a text field's wrapper (Shift+Tab would bounce back into the field).
void expectEachControlOnce(const juce::Component& dialog, const std::vector<juce::Component*>& stops)
{
    std::set<juce::Component*> const unique(stops.begin(), stops.end());
    EXPECT_EQ(unique.size(), stops.size()) << describe(dialog, stops);
    auto const wrappers = std::ranges::count_if(
        stops, [](const juce::Component* stop) { return dynamic_cast<const MultiScoperTextField*>(stop) != nullptr; });
    EXPECT_EQ(wrappers, 0) << describe(dialog, stops);
}

/// Tab goes down the dialog, and left to right along a row.
void expectLayoutOrder(const juce::Component& dialog, const std::vector<juce::Component*>& stops)
{
    for (size_t i = 1; i < stops.size(); ++i)
    {
        auto const before = dialog.getLocalPoint(stops[i - 1], juce::Point<int>{});
        auto const after = dialog.getLocalPoint(stops[i], juce::Point<int>{});
        bool const inOrder = after.y > before.y || (after.y == before.y && after.x > before.x);
        EXPECT_TRUE(inOrder) << "stop " << i << " is above or left of the one before it\n" << describe(dialog, stops);
    }
}

/// What every dialog owes keyboard users: each control once, in layout order, its own buttons last.
void expectSoundTabOrder(const juce::Component& dialog, const std::vector<juce::Component*>& stops)
{
    ASSERT_FALSE(stops.empty()) << "a dialog with no Tab stops cannot be used from the keyboard";
    expectEachControlOnce(dialog, stops);
    expectLayoutOrder(dialog, stops);
    EXPECT_NE(asButton(stops.back()), nullptr) << "the closing buttons come last\n" << describe(dialog, stops);
}

} // namespace

class DialogTabOrderTest : public ::testing::Test
{
protected:
    ThemeManager theme_;
};

TEST_F(DialogTabOrderTest, ColourDialogGoesSwatchesHexThenButtons)
{
    OscillatorColorDialog dialog(theme_);
    dialog.setSize(dialog.getPreferredWidth(), dialog.getPreferredHeight());

    auto const stops = tabStops(dialog);

    expectSoundTabOrder(dialog, stops);
    ASSERT_GE(stops.size(), 4u) << describe(dialog, stops);
    EXPECT_NE(dynamic_cast<MultiScoperColorSwatches*>(stops.front()), nullptr) << describe(dialog, stops);
    auto const hex = std::ranges::find_if(stops, isTextFieldEditor);
    ASSERT_NE(hex, stops.end()) << "the hex field is reachable from the keyboard\n" << describe(dialog, stops);
    ASSERT_NE(asButton(stops[stops.size() - 2]), nullptr) << describe(dialog, stops);
    EXPECT_LT(hex - stops.begin(), static_cast<std::ptrdiff_t>(stops.size()) - 2);
}

TEST_F(DialogTabOrderTest, ConfigPopupOpensOnTheNameField)
{
    test::MockInstanceRegistry registry;
    OscillatorConfigDialog dialog(theme_, registry);
    dialog.setSize(dialog.getPreferredWidth(), dialog.getPreferredHeight());

    auto const stops = tabStops(dialog);

    expectSoundTabOrder(dialog, stops);
    EXPECT_TRUE(isTextFieldEditor(stops.front())) << describe(dialog, stops);
}

TEST_F(DialogTabOrderTest, AddDialogReachesEveryFieldInLayoutOrder)
{
    AddOscillatorDialog dialog(theme_);
    dialog.setSize(dialog.getPreferredWidth(), dialog.getPreferredHeight());

    auto const stops = tabStops(dialog);

    expectSoundTabOrder(dialog, stops);
    EXPECT_EQ(std::ranges::count_if(stops, isTextFieldEditor), 1) << describe(dialog, stops);
    EXPECT_NE(dynamic_cast<MultiScoperColorSwatches*>(stops[3]), nullptr) << describe(dialog, stops);
}

TEST_F(DialogTabOrderTest, SelectPaneDialogGoesPanePickerThenButtons)
{
    SelectPaneDialog dialog(theme_);
    dialog.setSize(dialog.getPreferredWidth(), dialog.getPreferredHeight());

    auto const stops = tabStops(dialog);

    expectSoundTabOrder(dialog, stops);
    EXPECT_EQ(std::ranges::count_if(stops, [](const juce::Component* stop) { return asButton(stop) != nullptr; }), 2)
        << describe(dialog, stops);
}

} // namespace multiscoper
