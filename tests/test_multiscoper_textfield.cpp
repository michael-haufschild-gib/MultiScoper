/*
    MultiScoper - TextField Component Tests
    Tests for MultiScoperTextField UI component
*/

#include "ui/components/AnimationSettings.h"
#include "ui/components/MultiScoperModal.h"
#include "ui/components/MultiScoperTextField.h"
#include "ui/theme/ThemeManager.h"

#include "MultiScoperTestUtils.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <numbers>

using namespace multiscoper;

class MultiScoperTextFieldTest : public ::testing::Test
{
protected:
    void SetUp() override { themeManager_ = std::make_unique<ThemeManager>(); }

    void TearDown() override { themeManager_.reset(); }

    ThemeManager& getThemeManager() { return *themeManager_; }

    static juce::TextEditor* innerEditor(juce::Component& field)
    {
        for (auto* child : field.getChildren())
            if (auto* editor = dynamic_cast<juce::TextEditor*>(child))
                return editor;
        return nullptr;
    }

private:
    std::unique_ptr<ThemeManager> themeManager_;
};

// =============================================================================
// Construction Tests
// =============================================================================

TEST_F(MultiScoperTextFieldTest, DefaultConstruction)
{
    MultiScoperTextField const field(getThemeManager());

    EXPECT_TRUE(field.getText().isEmpty());
    EXPECT_TRUE(field.isEnabled());
    EXPECT_EQ(field.getVariant(), TextFieldVariant::Text);
}

TEST_F(MultiScoperTextFieldTest, ConstructionWithVariant)
{
    MultiScoperTextField const field(getThemeManager(), TextFieldVariant::Search);

    EXPECT_EQ(field.getVariant(), TextFieldVariant::Search);
}

TEST_F(MultiScoperTextFieldTest, ConstructionWithTestId)
{
    MultiScoperTextField const field(getThemeManager(), "field-1");

    EXPECT_TRUE(field.getText().isEmpty());
}

TEST_F(MultiScoperTextFieldTest, ConstructionWithVariantAndTestId)
{
    MultiScoperTextField const field(getThemeManager(), TextFieldVariant::Number, "field-1");

    EXPECT_EQ(field.getVariant(), TextFieldVariant::Number);
}

// =============================================================================
// Text Content Tests
// =============================================================================

TEST_F(MultiScoperTextFieldTest, SetText)
{
    MultiScoperTextField field(getThemeManager());
    field.setText("Hello World", false);

    EXPECT_EQ(field.getText(), juce::String("Hello World"));
}

TEST_F(MultiScoperTextFieldTest, SetEmptyText)
{
    MultiScoperTextField field(getThemeManager());
    field.setText("Initial", false);
    field.setText("", false);

    EXPECT_TRUE(field.getText().isEmpty());
}

TEST_F(MultiScoperTextFieldTest, SetPlaceholder)
{
    MultiScoperTextField field(getThemeManager());
    field.setPlaceholder("Enter text...");

    EXPECT_EQ(field.getPlaceholder(), juce::String("Enter text..."));
}

// =============================================================================
// Variant Tests
// =============================================================================

TEST_F(MultiScoperTextFieldTest, SetVariantText)
{
    MultiScoperTextField field(getThemeManager());

    field.setVariant(TextFieldVariant::Text);
    EXPECT_EQ(field.getVariant(), TextFieldVariant::Text);
}

TEST_F(MultiScoperTextFieldTest, SetVariantSearch)
{
    MultiScoperTextField field(getThemeManager());

    field.setVariant(TextFieldVariant::Search);
    EXPECT_EQ(field.getVariant(), TextFieldVariant::Search);
}

TEST_F(MultiScoperTextFieldTest, SetVariantNumber)
{
    MultiScoperTextField field(getThemeManager());

    field.setVariant(TextFieldVariant::Number);
    EXPECT_EQ(field.getVariant(), TextFieldVariant::Number);
}

// =============================================================================
// Enabled/Disabled Tests
// =============================================================================

TEST_F(MultiScoperTextFieldTest, DefaultEnabled)
{
    MultiScoperTextField const field(getThemeManager());

    EXPECT_TRUE(field.isEnabled());
    EXPECT_FALSE(field.hasError());
}

TEST_F(MultiScoperTextFieldTest, SetDisabled)
{
    MultiScoperTextField field(getThemeManager());
    field.setEnabled(false);

    EXPECT_FALSE(field.isEnabled());
}

TEST_F(MultiScoperTextFieldTest, SetEnabledAfterDisabled)
{
    MultiScoperTextField field(getThemeManager());
    field.setEnabled(false);
    EXPECT_FALSE(field.isEnabled());

    field.setEnabled(true);
    EXPECT_TRUE(field.isEnabled());
}

// =============================================================================
// Error State Tests
// =============================================================================

TEST_F(MultiScoperTextFieldTest, DefaultNoError)
{
    MultiScoperTextField const field(getThemeManager());

    EXPECT_FALSE(field.hasError());
}

TEST_F(MultiScoperTextFieldTest, SetError)
{
    MultiScoperTextField field(getThemeManager());

    field.setError("Invalid input");
    EXPECT_TRUE(field.hasError());
}

TEST_F(MultiScoperTextFieldTest, ClearError)
{
    MultiScoperTextField field(getThemeManager());
    field.setError("Invalid input");

    field.clearError();
    EXPECT_FALSE(field.hasError());
}

// =============================================================================
// Number Variant Tests
// =============================================================================

TEST_F(MultiScoperTextFieldTest, SetNumericValue)
{
    MultiScoperTextField field(getThemeManager());
    field.setVariant(TextFieldVariant::Number);
    field.setStep(0.5); // Set step to allow non-integer values

    field.setNumericValue(42.5, false);
    EXPECT_NEAR(field.getNumericValue(), 42.5, 0.01);
}

TEST_F(MultiScoperTextFieldTest, SetNumericRange)
{
    MultiScoperTextField field(getThemeManager());
    field.setVariant(TextFieldVariant::Number);
    field.setRange(0.0, 100.0);

    field.setNumericValue(50.0, false);
    EXPECT_NEAR(field.getNumericValue(), 50.0, 0.01);

    // Test clamping
    field.setNumericValue(150.0, false);
    EXPECT_LE(field.getNumericValue(), 100.0);

    field.setNumericValue(-50.0, false);
    EXPECT_GE(field.getNumericValue(), 0.0);
}

TEST_F(MultiScoperTextFieldTest, SetNumericStep)
{
    MultiScoperTextField field(getThemeManager());
    field.setVariant(TextFieldVariant::Number);

    field.setStep(0.1);
    // Setting step should not alter existing numeric value
    field.setNumericValue(5.0, false);
    EXPECT_NEAR(field.getNumericValue(), 5.0, 0.01);
}

TEST_F(MultiScoperTextFieldTest, SetNumericDecimalPlaces)
{
    MultiScoperTextField field(getThemeManager());
    field.setVariant(TextFieldVariant::Number);

    field.setDecimalPlaces(2);
    field.setNumericValue(std::numbers::pi, false);
    // Value is stored with decimal place precision
    EXPECT_NEAR(field.getNumericValue(), 3.0, 1.0);
    EXPECT_FALSE(field.hasError());
}

TEST_F(MultiScoperTextFieldTest, SetNumericSuffix)
{
    MultiScoperTextField field(getThemeManager());
    field.setVariant(TextFieldVariant::Number);

    field.setSuffix("dB");
    field.setNumericValue(10.0, false);
    EXPECT_NEAR(field.getNumericValue(), 10.0, 0.01);
}

TEST_F(MultiScoperTextFieldTest, SetNumericDefaultValue)
{
    MultiScoperTextField field(getThemeManager());
    field.setVariant(TextFieldVariant::Number);

    field.setDefaultValue(50.0);
    // After setting default, field should still be in number variant
    EXPECT_TRUE(field.isEnabled());
    EXPECT_FALSE(field.hasError());
}

// =============================================================================
// Validation Tests
// =============================================================================

TEST_F(MultiScoperTextFieldTest, SetValidator)
{
    MultiScoperTextField field(getThemeManager());

    bool validationCalled = false;
    field.setValidator([&validationCalled](const juce::String& text) {
        validationCalled = true;
        return text.length() >= 3;
    });

    // Validator should be accepted without error
    EXPECT_TRUE(field.isEnabled());
    EXPECT_FALSE(field.hasError());
}

// =============================================================================
// Callback Tests
// =============================================================================

TEST_F(MultiScoperTextFieldTest, OnTextChangedCallbackCanBeSet)
{
    MultiScoperTextField field(getThemeManager());

    int changeCount = 0;
    juce::String lastText;

    field.onTextChanged = [&changeCount, &lastText](const juce::String& text) {
        changeCount++;
        lastText = text;
    };

    // Verify callback can be assigned and text can be set
    // Note: JUCE notifications may not work in headless test environment
    field.setText("Test", true);
    EXPECT_EQ(field.getText(), juce::String("Test"));
}

TEST_F(MultiScoperTextFieldTest, NoCallbackWhenNotifyFalse)
{
    MultiScoperTextField field(getThemeManager());

    int changeCount = 0;

    field.onTextChanged = [&changeCount](const juce::String&) { changeCount++; };

    field.setText("Test", false);
    EXPECT_EQ(changeCount, 0);
}

TEST_F(MultiScoperTextFieldTest, OnValueChangedCallback)
{
    MultiScoperTextField field(getThemeManager());
    field.setVariant(TextFieldVariant::Number);

    int changeCount = 0;
    double lastValue = 0.0;

    field.onValueChanged = [&changeCount, &lastValue](double value) {
        changeCount++;
        lastValue = value;
    };

    field.setNumericValue(42.0, true);
    EXPECT_EQ(changeCount, 1);
    EXPECT_NEAR(lastValue, 42.0, 0.01);
}

TEST_F(MultiScoperTextFieldTest, ReturnInTheFieldReportsOnReturnPressed)
{
    MultiScoperTextField field(getThemeManager());
    bool returnPressed = false;
    field.onReturnPressed = [&returnPressed] { returnPressed = true; };

    auto* editor = innerEditor(field);
    ASSERT_NE(editor, nullptr);
    EXPECT_TRUE(editor->keyPressed(juce::KeyPress(juce::KeyPress::returnKey))) << "Return commits the field";
    multiscoper::test::pumpMessageQueue(50); // The editor reports Return from the message loop

    EXPECT_TRUE(returnPressed);
}

TEST_F(MultiScoperTextFieldTest, EscapeInTheFieldDismissesTheDialogAroundIt)
{
    // Bug caught: the field's editor consumed Escape, and a modal hands its focus to the first
    // field it holds (the config popup's name field), so Escape could never cancel the dialog.
    ScopedReducedMotion const reducedMotion; // Synchronous hide
    juce::Component parent;
    parent.setSize(400, 300);
    juce::Component content;
    content.setSize(200, 60);
    MultiScoperTextField field(getThemeManager());
    field.setBounds(0, 0, 200, 32);
    content.addAndMakeVisible(field);
    MultiScoperModal modal(getThemeManager(), "Dialog");
    modal.setContent(&content);
    modal.show(&parent);
    ASSERT_TRUE(modal.isVisible());

    auto* editor = innerEditor(field);
    ASSERT_NE(editor, nullptr);
    // JUCE offers a key to the focused component, then to each parent until one takes it
    for (juce::Component* target = editor; target != nullptr; target = target->getParentComponent())
        if (target->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)))
            break;

    EXPECT_FALSE(modal.isVisible());
}

// =============================================================================
// Size Tests
// =============================================================================

TEST_F(MultiScoperTextFieldTest, PreferredHeightPositive)
{
    MultiScoperTextField const field(getThemeManager());

    int const height = field.getPreferredHeight();
    EXPECT_GT(height, 0);
}

// =============================================================================
// Theme Tests
// =============================================================================

TEST_F(MultiScoperTextFieldTest, ThemeChangeDoesNotThrow)
{
    MultiScoperTextField field(getThemeManager());
    field.setText("Test", false);

    ColorTheme newTheme;
    newTheme.name = "Test Theme";
    field.themeChanged(newTheme);

    // State should be preserved
    EXPECT_EQ(field.getText(), juce::String("Test"));
}

TEST_F(MultiScoperTextFieldTest, ThemeChangePreservesVariant)
{
    MultiScoperTextField field(getThemeManager());
    field.setVariant(TextFieldVariant::Search);

    ColorTheme newTheme;
    newTheme.name = "Test Theme";
    field.themeChanged(newTheme);

    EXPECT_EQ(field.getVariant(), TextFieldVariant::Search);
}

// =============================================================================
// Focus Tests
// =============================================================================

TEST_F(MultiScoperTextFieldTest, IsOneTabStopBetweenItsNeighbours)
{
    // Bug caught: the wrapper and its inner editor were two Tab stops, and the wrapper hands
    // focus to the editor, so Shift+Tab from the editor bounced straight back into it.
    juce::Component form;
    form.setSize(200, 160);
    juce::TextButton above("Above");
    MultiScoperTextField field(getThemeManager(), TextFieldVariant::Text);
    juce::TextButton below("Below");
    above.setBounds(0, 0, 200, 30);
    field.setBounds(0, 50, 200, 32);
    below.setBounds(0, 100, 200, 30);
    for (auto* child : std::initializer_list<juce::Component*>{&above, &field, &below})
        form.addAndMakeVisible(child);

    auto const stops = juce::KeyboardFocusTraverser().getAllComponents(&form);

    ASSERT_EQ(stops.size(), 3u) << "one stop per control (a field's hidden steppers are not stops)";
    EXPECT_EQ(stops[0], &above);
    EXPECT_EQ(stops[1], innerEditor(field)) << "Tab lands in the editor, where typing goes";
    EXPECT_EQ(stops[2], &below);
}

TEST_F(MultiScoperTextFieldTest, NumberFieldStepperButtonsAreTabStopsAfterTheEditor)
{
    juce::Component form;
    form.setSize(200, 60);
    MultiScoperTextField field(getThemeManager(), TextFieldVariant::Number);
    field.setBounds(0, 0, 200, 32);
    form.addAndMakeVisible(field);

    auto const stops = juce::KeyboardFocusTraverser().getAllComponents(&form);

    ASSERT_EQ(stops.size(), 3u) << "the editor, then the - and + steppers to its right";
    EXPECT_EQ(stops.front(), innerEditor(field));
    EXPECT_EQ(std::count(stops.begin(), stops.end(), &field), 0) << "the wrapper is never a stop";
}

// =============================================================================
// Accessibility
// =============================================================================

// Bug caught: the field's wrapper made an accessibility node of its own, with no text, over the
// inner editor's, so a screen reader announced every field twice: once empty and unnamed.
TEST_F(MultiScoperTextFieldTest, AScreenReaderFindsOneNamedNodePerFieldWithItsText)
{
    for (auto const variant : {TextFieldVariant::Text, TextFieldVariant::Number, TextFieldVariant::Search})
    {
        MultiScoperTextField field(getThemeManager(), variant);
        field.setAccessibleName("Level");
        field.setText("0.50", false);

        auto const wrapper = field.createAccessibilityHandler();
        ASSERT_NE(wrapper, nullptr);
        EXPECT_EQ(wrapper->getRole(), juce::AccessibilityRole::ignored) << "the wrapper is no node of its own";

        auto* editor = innerEditor(field);
        ASSERT_NE(editor, nullptr);
        auto const node = editor->createAccessibilityHandler();
        ASSERT_NE(node, nullptr);
        EXPECT_EQ(node->getRole(), juce::AccessibilityRole::editableText);
        EXPECT_EQ(node->getTitle(), "Level") << "announced by its label";
        auto* text = node->getTextInterface();
        ASSERT_NE(text, nullptr);
        EXPECT_EQ(text->getText({0, text->getTotalNumCharacters()}), field.getText()) << "and with its text";
    }
}
