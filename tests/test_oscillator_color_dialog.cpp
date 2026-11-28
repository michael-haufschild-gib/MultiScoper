#include "core/WaveformColorPalette.h"
#include "ui/dialogs/OscillatorColorDialog.h"
#include "ui/theme/ThemeManager.h"

#include "MultiScoperTestUtils.h"

#include <gtest/gtest.h>

namespace multiscoper
{

class OscillatorColorDialogTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        themeManager_ = std::make_unique<ThemeManager>();
        dialog = std::make_unique<OscillatorColorDialog>(getThemeManager());
    }

    void TearDown() override
    {
        dialog.reset();
        themeManager_.reset();
    }

    ThemeManager& getThemeManager() { return *themeManager_; }

    MultiScoperColorSwatches& swatches()
    {
        auto* found = findChild<MultiScoperColorSwatches>(*dialog);
        EXPECT_NE(found, nullptr);
        return *found;
    }

    MultiScoperTextField& hexField()
    {
        auto* picker = findChild<MultiScoperColorPicker>(*dialog);
        EXPECT_NE(picker, nullptr);
        auto* field = findChild<MultiScoperTextField>(*picker);
        EXPECT_NE(field, nullptr);
        return *field;
    }

    /// Type into the hex field as a user does: the field reports the change from the message loop.
    void typeHex(const juce::String& text)
    {
        hexField().setText(text, true);
        test::pumpMessageQueue(50);
    }

    /// Press OK and return the colour the dialog reports.
    juce::Colour confirm()
    {
        juce::Colour chosen;
        dialog->setOnColorSelected([&chosen](juce::Colour colour) { chosen = colour; });
        auto* okButton = findButtonWithText("OK");
        EXPECT_NE(okButton, nullptr);
        if (okButton != nullptr)
            okButton->triggerClick();
        return chosen;
    }

    template <typename T>
    static T* findChild(juce::Component& parent)
    {
        for (auto* child : parent.getChildren())
            if (auto* typed = dynamic_cast<T*>(child))
                return typed;
        return nullptr;
    }

    MultiScoperButton* findButtonWithText(const juce::String& text)
    {
        for (auto* child : dialog->getChildren())
        {
            if (auto* button = dynamic_cast<MultiScoperButton*>(child); button && (button->getText() == text))

                return button;
        }
        return nullptr;
    }

    std::unique_ptr<ThemeManager> themeManager_;
    std::unique_ptr<OscillatorColorDialog> dialog;
};

TEST_F(OscillatorColorDialogTest, InitialState)
{
    EXPECT_NE(dialog->getPreferredWidth(), 0);
    EXPECT_NE(dialog->getPreferredHeight(), 0);
}

TEST_F(OscillatorColorDialogTest, SetColors)
{
    auto const colors = WaveformColorPalette::getAllColors();
    ASSERT_FALSE(colors.empty());

    dialog->setColors(colors);
    // Dialog should still report valid dimensions after setting colors
    EXPECT_GT(dialog->getPreferredWidth(), 0);
    EXPECT_GT(dialog->getPreferredHeight(), 0);
}

TEST_F(OscillatorColorDialogTest, CallbackTriggered)
{
    auto colors = WaveformColorPalette::getAllColors();
    ASSERT_FALSE(colors.empty());
    dialog->setColors(colors);
    dialog->setSelectedColor(colors[2]);

    bool callbackCalled = false;
    juce::Colour selectedColor;

    dialog->setOnColorSelected([&](juce::Colour c) {
        callbackCalled = true;
        selectedColor = c;
    });

    auto* okButton = findButtonWithText("OK");
    ASSERT_NE(okButton, nullptr);
    okButton->triggerClick();

    EXPECT_TRUE(callbackCalled);
    EXPECT_EQ(selectedColor.getARGB(), colors[2].getARGB());
}

TEST_F(OscillatorColorDialogTest, ACustomColourSurvivesOkUnchanged)
{
    // Bug caught: a colour that is not a swatch (restored state, preset, typed hex) fell back to
    // swatch 0, so opening the dialog and pressing OK silently recoloured the trace.
    dialog->setSelectedColor(juce::Colour(0xFF123456));

    EXPECT_EQ(confirm().getARGB(), 0xFF123456u);
    EXPECT_EQ(swatches().getSelectedIndex(), -1) << "no swatch is highlighted for a custom colour";
}

TEST_F(OscillatorColorDialogTest, ACustomColourDoesNotKeepAnEarlierSwatchHighlighted)
{
    auto const colors = WaveformColorPalette::getAllColors();
    ASSERT_GE(colors.size(), 6u);
    dialog->setSelectedColor(colors[5]); // An earlier invocation on a palette colour
    ASSERT_EQ(swatches().getSelectedIndex(), 5);

    dialog->setSelectedColor(juce::Colour(0xFF654321));

    EXPECT_EQ(swatches().getSelectedIndex(), -1);
    EXPECT_EQ(confirm().getARGB(), 0xFF654321u);
}

TEST_F(OscillatorColorDialogTest, ClickingASwatchChoosesItsColour)
{
    auto const colors = WaveformColorPalette::getAllColors();
    dialog->setSelectedColor(juce::Colour(0xFF123456));

    swatches().setSelectedIndex(3, true); // What a click on the fourth swatch does

    EXPECT_EQ(confirm().getARGB(), colors[3].getARGB());
}

TEST_F(OscillatorColorDialogTest, TypingAHexColourChoosesIt)
{
    dialog->setSelectedColor(WaveformColorPalette::getColor(0));

    typeHex("#3FA7FF");

    EXPECT_EQ(confirm().getARGB(), 0xFF3FA7FFu);
    EXPECT_EQ(swatches().getSelectedIndex(), -1);
}

TEST_F(OscillatorColorDialogTest, TypingAPaletteColourHighlightsItsSwatch)
{
    auto const colors = WaveformColorPalette::getAllColors();
    dialog->setSelectedColor(colors[0]);

    typeHex("#" + colors[4].toDisplayString(false).toLowerCase());

    EXPECT_EQ(swatches().getSelectedIndex(), 4);
    EXPECT_EQ(confirm().getARGB(), colors[4].getARGB());
}

TEST_F(OscillatorColorDialogTest, AnUnfinishedHexChangesNothing)
{
    dialog->setSelectedColor(juce::Colour(0xFF123456));

    typeHex("#3FA");

    EXPECT_EQ(confirm().getARGB(), 0xFF123456u);
}

TEST_F(OscillatorColorDialogTest, CancelReportsNoColour)
{
    bool cancelled = false;
    bool selected = false;
    dialog->setOnCancel([&] { cancelled = true; });
    dialog->setOnColorSelected([&](juce::Colour) { selected = true; });
    dialog->setSelectedColor(juce::Colour(0xFF123456));
    typeHex("#3FA7FF");

    auto* cancelButton = findButtonWithText("Cancel");
    ASSERT_NE(cancelButton, nullptr);
    cancelButton->triggerClick();

    EXPECT_TRUE(cancelled);
    EXPECT_FALSE(selected);
}

TEST_F(OscillatorColorDialogTest, TheDialogIsTallEnoughForSwatchesPickerAndButtons)
{
    // The modal reads the content's size once, at setContent: the palette must be in place by then
    OscillatorColorDialog const fresh(getThemeManager());
    EXPECT_EQ(fresh.getHeight(), fresh.getPreferredHeight());
    EXPECT_GE(fresh.getHeight(), 300);
}

} // namespace multiscoper
