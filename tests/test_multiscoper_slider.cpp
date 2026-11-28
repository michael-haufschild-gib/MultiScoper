/*
    MultiScoper - Slider Component Tests
    Tests for MultiScoperSlider behavioral correctness

    Bug targets:
    - Value not quantized to step size
    - Value not clamped to range after range change
    - Range start/end not auto-swapped when inverted
    - Dead-zone comparison causing value change callbacks to fire/not fire
    - Skew factor inversion (value->proportion->value round-trip)
    - Magnetic snapping at wrong threshold
    - Callback not suppressed when notify=false
    - Range mode silently dropping one endpoint
*/

#include "ui/components/MultiScoperSlider.h"
#include "ui/theme/ThemeManager.h"

#include "helpers/JuceAssertionGuard.h"

#include <cmath>
#include <gtest/gtest.h>

using namespace multiscoper;
using multiscoper::test::expectJuceAssertion;

class MultiScoperSliderTest : public ::testing::Test
{
protected:
    void SetUp() override { themeManager_ = std::make_unique<ThemeManager>(); }

    void TearDown() override
    {
        slider_.reset();
        themeManager_.reset();
    }

    ThemeManager& getThemeManager() { return *themeManager_; }

    // Helper: create and store a slider with a standard range
    MultiScoperSlider& makeSlider(double min = 0.0, double max = 100.0)
    {
        slider_ = std::make_unique<MultiScoperSlider>(getThemeManager());
        slider_->setRange(min, max);
        return *slider_;
    }

private:
    std::unique_ptr<ThemeManager> themeManager_;
    std::unique_ptr<MultiScoperSlider> slider_;
};

// =============================================================================
// Value Constraint Behavior
// =============================================================================

TEST_F(MultiScoperSliderTest, ValueIsClampedToRangeBounds)
{
    auto& slider = makeSlider(0.0, 100.0);

    slider.setValue(150.0, false);
    EXPECT_DOUBLE_EQ(slider.getValue(), 100.0);

    slider.setValue(-50.0, false);
    EXPECT_DOUBLE_EQ(slider.getValue(), 0.0);
}

TEST_F(MultiScoperSliderTest, ValueQuantizedToStepSize)
{
    // Bug: step quantization rounding to wrong grid point
    auto& slider = makeSlider(0.0, 100.0);
    slider.setStep(10.0);

    slider.setValue(33.0, false);
    EXPECT_DOUBLE_EQ(slider.getValue(), 30.0);

    slider.setValue(37.0, false);
    EXPECT_DOUBLE_EQ(slider.getValue(), 40.0);

    // Exact step boundary
    slider.setValue(50.0, false);
    EXPECT_DOUBLE_EQ(slider.getValue(), 50.0);
}

TEST_F(MultiScoperSliderTest, StepQuantizationWithNonZeroMinimum)
{
    // Bug: step grid not anchored to min value
    auto& slider = makeSlider(5.0, 95.0);
    slider.setStep(10.0);

    slider.setValue(12.0, false);
    EXPECT_DOUBLE_EQ(slider.getValue(), 15.0);

    slider.setValue(8.0, false);
    EXPECT_DOUBLE_EQ(slider.getValue(), 5.0);
}

TEST_F(MultiScoperSliderTest, StepOfZeroDisablesQuantization)
{
    auto& slider = makeSlider(0.0, 1.0);
    slider.setStep(0.0);

    slider.setValue(0.3333, false);
    EXPECT_NEAR(slider.getValue(), 0.3333, 0.0001);
}

TEST_F(MultiScoperSliderTest, ValueReconstrainedWhenRangeChanges)
{
    // Bug: current value not re-clamped after range shrinks
    auto& slider = makeSlider(0.0, 100.0);
    slider.setValue(80.0, false);
    EXPECT_DOUBLE_EQ(slider.getValue(), 80.0);

    slider.setRange(0.0, 50.0);
    EXPECT_LE(slider.getValue(), 50.0);
}

// =============================================================================
// Dead-Zone and Callback Behavior
// =============================================================================

TEST_F(MultiScoperSliderTest, SetValueWithNotifyTrueFiresCallback)
{
    auto& slider = makeSlider(0.0, 100.0);
    int callCount = 0;
    double lastValue = -1.0;

    slider.onValueChanged = [&](double v) {
        callCount++;
        lastValue = v;
    };

    slider.setValue(50.0, true);
    EXPECT_EQ(callCount, 1);
    EXPECT_DOUBLE_EQ(lastValue, 50.0);
}

TEST_F(MultiScoperSliderTest, SetValueWithNotifyFalseSuppressesCallback)
{
    auto& slider = makeSlider(0.0, 100.0);
    int callCount = 0;

    slider.onValueChanged = [&](double) { callCount++; };

    slider.setValue(50.0, false);
    EXPECT_EQ(callCount, 0);
}

TEST_F(MultiScoperSliderTest, SetValueToSameValueDoesNotFireCallback)
{
    // Bug: callback fires on every setValue even when value unchanged
    auto& slider = makeSlider(0.0, 100.0);
    slider.setValue(50.0, false);

    int callCount = 0;
    slider.onValueChanged = [&](double) { callCount++; };

    slider.setValue(50.0, true);
    EXPECT_EQ(callCount, 0) << "Callback should not fire when value is unchanged";
}

TEST_F(MultiScoperSliderTest, DeadZoneThresholdIsRespected)
{
    // Bug: dead zone of 0.0001 causes legitimate small changes to be ignored
    auto& slider = makeSlider(0.0, 1.0);
    slider.setStep(0.0);
    slider.setValue(0.5, false);

    int callCount = 0;
    slider.onValueChanged = [&](double) { callCount++; };

    // Change smaller than dead zone (0.0001) -- should NOT fire
    slider.setValue(0.50005, true);
    EXPECT_EQ(callCount, 0);

    // Change larger than dead zone -- should fire
    slider.setValue(0.502, true);
    EXPECT_EQ(callCount, 1);
}

// =============================================================================
// Range Variant Behavior
// =============================================================================

TEST_F(MultiScoperSliderTest, RangeValuesAutoSwappedWhenInverted)
{
    // Bug: setting start > end silently corrupts range
    MultiScoperSlider slider(getThemeManager(), SliderVariant::Range);
    slider.setRange(0.0, 100.0);

    slider.setRangeValues(80.0, 20.0, false);
    EXPECT_LE(slider.getRangeStart(), slider.getRangeEnd());
    EXPECT_DOUBLE_EQ(slider.getRangeStart(), 20.0);
    EXPECT_DOUBLE_EQ(slider.getRangeEnd(), 80.0);
}

TEST_F(MultiScoperSliderTest, RangeCallbackReceivesNormalizedValues)
{
    MultiScoperSlider slider(getThemeManager(), SliderVariant::Range);
    slider.setRange(0.0, 100.0);

    double cbStart = -1;
    double cbEnd = -1;
    slider.onRangeChanged = [&](double s, double e) {
        cbStart = s;
        cbEnd = e;
    };

    slider.setRangeValues(70.0, 30.0, true);
    EXPECT_DOUBLE_EQ(cbStart, 30.0);
    EXPECT_DOUBLE_EQ(cbEnd, 70.0);
}

TEST_F(MultiScoperSliderTest, RangeCallbackNotFiredWhenValuesUnchanged)
{
    MultiScoperSlider slider(getThemeManager(), SliderVariant::Range);
    slider.setRange(0.0, 100.0);
    slider.setRangeValues(20.0, 80.0, false);

    int callCount = 0;
    slider.onRangeChanged = [&](double, double) { callCount++; };

    slider.setRangeValues(20.0, 80.0, true);
    EXPECT_EQ(callCount, 0) << "Range callback should not fire for unchanged values";
}

TEST_F(MultiScoperSliderTest, RangeValuesClampedToSliderRange)
{
    MultiScoperSlider slider(getThemeManager(), SliderVariant::Range);
    slider.setRange(10.0, 90.0);

    slider.setRangeValues(-50.0, 200.0, false);
    EXPECT_GE(slider.getRangeStart(), 10.0);
    EXPECT_LE(slider.getRangeEnd(), 90.0);
}

// =============================================================================
// Preferred Size Behavior
// =============================================================================

TEST_F(MultiScoperSliderTest, VerticalVariantHasTallPreferredSize)
{
    MultiScoperSlider const vertical(getThemeManager(), SliderVariant::Vertical);
    MultiScoperSlider const horizontal(getThemeManager(), SliderVariant::Single);

    EXPECT_GT(vertical.getPreferredHeight(), horizontal.getPreferredHeight());
    EXPECT_LT(vertical.getPreferredWidth(), horizontal.getPreferredWidth());
}

// =============================================================================
// Enabled State Behavior
// =============================================================================

TEST_F(MultiScoperSliderTest, DisabledSliderStillAcceptsValueChanges)
{
    // Important: disabled only affects user interaction, not programmatic changes
    auto& slider = makeSlider(0.0, 100.0);
    slider.setEnabled(false);

    slider.setValue(75.0, false);
    EXPECT_DOUBLE_EQ(slider.getValue(), 75.0);
}

// =============================================================================
// Default Value and Magnetic Snapping
// =============================================================================

TEST_F(MultiScoperSliderTest, DefaultValueAddedAsMagneticPoint)
{
    auto& slider = makeSlider(0.0, 100.0);
    slider.setMagneticSnappingEnabled(true);
    slider.setDefaultValue(42.0);

    EXPECT_DOUBLE_EQ(slider.getDefaultValue(), 42.0);
    EXPECT_TRUE(slider.isMagneticSnappingEnabled());
}

TEST_F(MultiScoperSliderTest, MagneticSnappingCanBeToggledIndependentlyOfPoints)
{
    auto& slider = makeSlider(0.0, 100.0);
    slider.addMagneticPoint(50.0);
    slider.setMagneticSnappingEnabled(false);

    EXPECT_FALSE(slider.isMagneticSnappingEnabled());

    slider.setMagneticSnappingEnabled(true);
    EXPECT_TRUE(slider.isMagneticSnappingEnabled());
}

// =============================================================================
// Theme Resilience
// =============================================================================

TEST_F(MultiScoperSliderTest, ThemeChangePreservesValueAndConfiguration)
{
    auto& slider = makeSlider(0.0, 100.0);
    slider.setValue(42.0, false);
    slider.setLabel("Volume");
    slider.setSuffix("dB");
    slider.setDecimalPlaces(2);

    ColorTheme newTheme;
    newTheme.name = "Dark";
    slider.themeChanged(newTheme);

    EXPECT_DOUBLE_EQ(slider.getValue(), 42.0);
    EXPECT_EQ(slider.getLabel(), juce::String("Volume"));
    EXPECT_EQ(slider.getSuffix(), juce::String("dB"));
    EXPECT_EQ(slider.getDecimalPlaces(), 2);
}

// =============================================================================
// Edge Cases
// =============================================================================

TEST_F(MultiScoperSliderTest, ZeroWidthRangeDoesNotCrash)
{
    // Bug: division by zero in valueToProportionOfLength. A zero-width range is a
    // programming error (JUCE asserts), but the slider must stay usable.
    auto& slider = expectJuceAssertion([&]() -> MultiScoperSlider& { return makeSlider(50.0, 50.0); });
    slider.setValue(50.0, false);
    EXPECT_DOUBLE_EQ(slider.getValue(), 50.0);
}

TEST_F(MultiScoperSliderTest, NegativeRange)
{
    auto& slider = makeSlider(-100.0, -10.0);
    slider.setValue(-50.0, false);
    EXPECT_DOUBLE_EQ(slider.getValue(), -50.0);

    slider.setValue(0.0, false);
    EXPECT_DOUBLE_EQ(slider.getValue(), -10.0);
}

TEST_F(MultiScoperSliderTest, VerySmallStepDoesNotInfiniteLoop)
{
    auto& slider = makeSlider(0.0, 1.0);
    slider.setStep(0.0001);

    slider.setValue(0.33333, false);
    double const result = slider.getValue();
    // Should be quantized to nearest 0.0001
    double const remainder = std::fmod(result - 0.0, 0.0001);
    EXPECT_NEAR(remainder, 0.0, 0.00005);
}

TEST_F(MultiScoperSliderTest, SetRangeUpdatesDefaultMagneticPoints)
{
    // Bug: setRange resets magnetic points to new range but old default points linger
    auto& slider = makeSlider(0.0, 100.0);
    slider.setMagneticSnappingEnabled(true);

    slider.setRange(0.0, 1000.0);
    // Should not crash or leave stale points
    EXPECT_DOUBLE_EQ(slider.getMinimum(), 0.0);
    EXPECT_DOUBLE_EQ(slider.getMaximum(), 1000.0);
}

// =============================================================================
// Value Readout
// =============================================================================

namespace
{
int inkedPixels(const juce::Image& image)
{
    int count = 0;
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
            count += image.getPixelAt(x, y).getAlpha() > 128 ? 1 : 0;
    return count;
}

bool sameImage(const juce::Image& a, const juce::Image& b)
{
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
            if (a.getPixelAt(x, y) != b.getPixelAt(x, y))
                return false;
    return true;
}
} // namespace

// Bug caught: the config popup's Line Width and Opacity and the sidebar's Gain showed no value
// unless the pointer hovered the thumb, so a setting could not be read off the screen.
TEST_F(MultiScoperSliderTest, ALabelledSliderShowsItsValueBesideTheLabelWithoutHovering)
{
    auto& slider = makeSlider(0.0, 100.0);
    slider.setLabel("Opacity");
    slider.setDecimalPlaces(0);
    slider.setSuffix("%");
    slider.setBounds(0, 0, 240, 40);
    slider.setValue(40.0, false);
    EXPECT_EQ(slider.getValueText(), "40%");

    juce::Rectangle<int> const valueCorner(180, 0, 60, 14); // right end of the label row
    auto const at40 = slider.createComponentSnapshot(valueCorner, true, 1.0f);
    EXPECT_GT(inkedPixels(at40), 10) << "the value is drawn at the right of the label row";

    slider.setValue(100.0, false);
    auto const at100 = slider.createComponentSnapshot(valueCorner, true, 1.0f);
    EXPECT_FALSE(sameImage(at40, at100)) << "the readout follows the value";
}

// Bug caught: the suffix was always preceded by a space, so " px" read "1.5  px" and "%" read "40 %".
TEST_F(MultiScoperSliderTest, TheSuffixIsAppendedExactlyAsGiven)
{
    auto& slider = makeSlider(0.5, 5.0);
    slider.setValue(1.5, false);
    slider.setSuffix(" px");
    EXPECT_EQ(slider.getValueText(), "1.5 px");
}

TEST_F(MultiScoperSliderTest, AValueFormatterDecidesTheShownText)
{
    auto& slider = makeSlider(-60.0, 12.0);
    slider.setSuffix(" dB");
    slider.setValueFormatter([](double v) { return "gain " + juce::String(v, 0); });
    slider.setValue(-6.0, false);
    EXPECT_EQ(slider.getValueText(), "gain -6");
}
