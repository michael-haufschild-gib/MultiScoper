/*
    MultiScoper - Pane Header Tests
*/

#include "ui/layout/pane/PaneHeader.h"
#include "ui/theme/ThemeManager.h"

#include <cstdlib>
#include <gtest/gtest.h>
#include <initializer_list>
#include <vector>

using namespace multiscoper;

namespace
{
juce::MouseEvent makeMouseEvent(juce::Component& component, juce::Point<int> position,
                                juce::Point<int> mouseDownPosition, bool mouseWasDragged)
{
    auto const now = juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(),
            position.toFloat(),
            juce::ModifierKeys::leftButtonModifier,
            juce::MouseInputSource::defaultPressure,
            juce::MouseInputSource::defaultOrientation,
            juce::MouseInputSource::defaultRotation,
            juce::MouseInputSource::defaultTiltX,
            juce::MouseInputSource::defaultTiltY,
            &component,
            &component,
            now,
            mouseDownPosition.toFloat(),
            now,
            1,
            mouseWasDragged};
}
} // namespace

class PaneHeaderTest : public ::testing::Test
{
protected:
    ThemeManager themeManager;
    PaneHeader header{themeManager};

    void SetUp() override { header.setBounds(0, 0, 320, PaneHeader::HEIGHT); }
};

TEST_F(PaneHeaderTest, DragStartRequiresThresholdAndFiresOncePerGesture)
{
    int dragStartCalls = 0;
    header.onDragStarted = [&](const juce::MouseEvent&) { dragStartCalls++; };

    const juce::Point<int> downPos{4, PaneHeader::HEIGHT / 2};
    header.mouseDown(makeMouseEvent(header, downPos, downPos, false));

    // Small movement should not trigger drag start.
    header.mouseDrag(makeMouseEvent(header, {6, PaneHeader::HEIGHT / 2}, downPos, true));
    EXPECT_EQ(dragStartCalls, 0);

    // Movement beyond threshold should trigger once.
    header.mouseDrag(makeMouseEvent(header, {14, PaneHeader::HEIGHT / 2}, downPos, true));
    EXPECT_EQ(dragStartCalls, 1);

    // Continued drag in same gesture should not re-trigger.
    header.mouseDrag(makeMouseEvent(header, {18, PaneHeader::HEIGHT / 2}, downPos, true));
    EXPECT_EQ(dragStartCalls, 1);
}

TEST_F(PaneHeaderTest, DragDoesNotStartOutsideDragZone)
{
    int dragStartCalls = 0;
    header.onDragStarted = [&](const juce::MouseEvent&) { dragStartCalls++; };

    const juce::Point<int> downPos{40, PaneHeader::HEIGHT / 2};
    header.mouseDown(makeMouseEvent(header, downPos, downPos, false));
    header.mouseDrag(makeMouseEvent(header, {120, PaneHeader::HEIGHT / 2}, downPos, true));

    EXPECT_EQ(dragStartCalls, 0);
}

namespace
{
bool showsColour(const juce::Image& image, juce::Colour colour)
{
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
        {
            auto const pixel = image.getPixelAt(x, y);
            if (std::abs(pixel.getRed() - colour.getRed()) < 12 &&
                std::abs(pixel.getGreen() - colour.getGreen()) < 12 &&
                std::abs(pixel.getBlue() - colour.getBlue()) < 12)
                return true;
        }
    return false;
}

std::vector<PaneHeader::LegendEntry> tracesNamed(std::initializer_list<const char*> names)
{
    std::vector<PaneHeader::LegendEntry> legend;
    for (auto const* name : names)
        legend.push_back({.name = name, .colour = juce::Colours::orange, .mode = ProcessingMode::Mono});
    return legend;
}
} // namespace

// Bug caught: with several traces in a pane the header showed only the first one's processing
// mode ("Mono  +1 more"): nothing said which coloured trace was which.
TEST_F(PaneHeaderTest, TheLegendNamesEachTraceWithItsColourAndMode)
{
    header.setBounds(0, 0, 640, PaneHeader::HEIGHT);
    juce::Colour const kick(0xff40ff40);
    juce::Colour const bass(0xff3080ff);
    header.setLegend({{.name = "Kick", .colour = kick, .mode = ProcessingMode::Mono},
                      {.name = "Bass", .colour = bass, .mode = ProcessingMode::FullStereo}});

    EXPECT_EQ(header.getShownLegendCount(), 2);
    EXPECT_EQ(header.getTooltip(), "Kick - Mono\nBass - Stereo");
    auto const image = header.createComponentSnapshot(header.getLocalBounds(), true, 1.0f);
    EXPECT_TRUE(showsColour(image, kick)) << "the first trace's colour dot";
    EXPECT_TRUE(showsColour(image, bass)) << "the second trace's colour dot";
}

TEST_F(PaneHeaderTest, ANarrowHeaderNamesWhatFitsAndCountsTheRest)
{
    header.setBounds(0, 0, 320, PaneHeader::HEIGHT);
    header.setLegend(tracesNamed({"Kick drum", "Snare", "Bass synth", "Lead", "Pad"}));

    EXPECT_LT(header.getShownLegendCount(), 5) << "five traces do not fit in 320 px";
    EXPECT_EQ(juce::StringArray::fromLines(header.getTooltip()).size(), 5) << "the tooltip lists them all";

    header.setBounds(0, 0, 1400, PaneHeader::HEIGHT);
    EXPECT_EQ(header.getShownLegendCount(), 5) << "a wide header names them all";
}

TEST_F(PaneHeaderTest, AHiddenTraceStaysInTheLegendAndSaysSo)
{
    header.setBounds(0, 0, 640, PaneHeader::HEIGHT);
    header.setLegend({{.name = "Kick", .colour = juce::Colours::red, .mode = ProcessingMode::Left, .visible = false}});

    EXPECT_EQ(header.getShownLegendCount(), 1);
    EXPECT_EQ(header.getTooltip(), "Kick - Left (hidden)");
}
