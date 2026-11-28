/*
    MultiScoper - Test Runner Handler - Layout & Rendering Tests
*/

#include "tools/test_server/TestRunnerHandler.h"

#include "core/MultiScoperState.h"
#include "core/Pane.h"
#include "ui/layout/PaneComponent.h"
#include "ui/panels/WaveformComponent.h"

#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"

namespace multiscoper
{

namespace
{
nlohmann::json testSingleColumnLayout(MultiScoperState& state, MultiScoperPluginEditor& editor,
                                      PaneLayoutManager const& layoutManager, const juce::Rectangle<int>& availableArea)
{
    nlohmann::json test;
    test["name"] = "SingleColumnLayout";
    state.setColumnLayout(ColumnLayout::Single);
    editor.resized();
    auto const bounds0 = layoutManager.getPaneBounds(0, availableArea);
    test["passed"] = (bounds0.getWidth() == availableArea.getWidth() - 4);
    test["details"] = "Pane should use full width minus margins";
    return test;
}

nlohmann::json testDoubleColumnLayout(MultiScoperState& state, MultiScoperPluginEditor& editor,
                                      PaneLayoutManager const& layoutManager, const juce::Rectangle<int>& availableArea)
{
    nlohmann::json test;
    test["name"] = "DoubleColumnLayout";
    state.setColumnLayout(ColumnLayout::Double);
    editor.resized();
    auto const bounds0 = layoutManager.getPaneBounds(0, availableArea);
    auto const bounds1 = layoutManager.getPaneBounds(1, availableArea);
    int const columnWidth = availableArea.getWidth() / 2;
    int const expectedPaneWidth = columnWidth - 4;
    bool const widthsCorrect = (bounds0.getWidth() == expectedPaneWidth) && (bounds1.getWidth() == expectedPaneWidth);
    bool const columnsCorrect = (bounds0.getX() == 2) && (bounds1.getX() == columnWidth + 2);
    test["passed"] = widthsCorrect && columnsCorrect;
    test["details"] = "Each pane should be half width, in separate columns";
    return test;
}

nlohmann::json testTripleColumnLayout(MultiScoperState& state, MultiScoperPluginEditor& editor,
                                      PaneLayoutManager const& layoutManager, const juce::Rectangle<int>& availableArea)
{
    nlohmann::json test;
    test["name"] = "TripleColumnLayout";
    state.setColumnLayout(ColumnLayout::Triple);
    editor.resized();
    auto const bounds0 = layoutManager.getPaneBounds(0, availableArea);
    auto const bounds1 = layoutManager.getPaneBounds(1, availableArea);
    auto const bounds2 = layoutManager.getPaneBounds(2, availableArea);
    int const columnWidth = availableArea.getWidth() / 3;
    int const expectedPaneWidth = columnWidth - 4;
    bool const widthsCorrect = (bounds0.getWidth() == expectedPaneWidth) && (bounds1.getWidth() == expectedPaneWidth) &&
                               (bounds2.getWidth() == expectedPaneWidth);
    bool const columnsCorrect =
        (bounds0.getX() == 2) && (bounds1.getX() == columnWidth + 2) && (bounds2.getX() == (2 * columnWidth) + 2);
    test["passed"] = widthsCorrect && columnsCorrect;
    test["details"] = "Each pane should be one-third width, in separate columns";
    return test;
}

nlohmann::json testUIResponsiveness(MultiScoperPluginEditor& editor)
{
    nlohmann::json test;
    test["name"] = "UIResponsiveness";

    // Measure actual paint cost by rendering the component to an offscreen image.
    // This tests real paint performance, not artificial sleep.
    constexpr int iterations = 10;
    auto const bounds = editor.getLocalBounds();
    juce::Image const image(juce::Image::ARGB, bounds.getWidth(), bounds.getHeight(), true);

    auto const startTime = juce::Time::getMillisecondCounterHiRes();
    for (int i = 0; i < iterations; ++i)
    {
        juce::Graphics g(image);
        editor.paintEntireComponent(g, true);
    }
    double const elapsedMs = juce::Time::getMillisecondCounterHiRes() - startTime;
    double const avgMs = elapsedMs / iterations;

    test["passed"] = avgMs < 50.0;
    test["details"] = "Average paint time should be under 50ms per frame";
    test["totalMs"] = elapsedMs;
    test["avgMs"] = avgMs;
    test["iterations"] = iterations;
    return test;
}

nlohmann::json testScreenshotGeneration(MultiScoperPluginEditor& editor)
{
    nlohmann::json test;
    test["name"] = "ScreenshotGeneration";
    auto const bounds = editor.getLocalBounds();
    juce::Image const image(juce::Image::ARGB, bounds.getWidth(), bounds.getHeight(), true);
    juce::Graphics g(image);
    editor.paintEntireComponent(g, true);

    int nonZeroPixels = 0;
    for (int y = 0; y < std::min(100, image.getHeight()); ++y)
        for (int x = 0; x < std::min(100, image.getWidth()); ++x)
            if (image.getPixelAt(x, y).getARGB() != 0)
                nonZeroPixels++;

    test["passed"] = nonZeroPixels > 100;
    test["details"] = "Screenshot should contain non-empty pixels";
    return test;
}

} // namespace

void TestRunnerHandler::handleRunLayoutTest(const httplib::Request& /*req*/, httplib::Response& res)
{
    auto const result = runOnMessageThread([this]() -> nlohmann::json {
        nlohmann::json response;
        nlohmann::json tests = nlohmann::json::array();

        auto& state = editor_.getProcessor().getState();
        auto& layoutManager = state.getLayoutManager();

        auto const editorBounds = editor_.getLocalBounds();
        int const availableWidth = std::max(100, editorBounds.getWidth() - 250);
        int const availableHeight = std::max(100, editorBounds.getHeight() - 40 - 24);
        juce::Rectangle<int> const availableArea(0, 0, availableWidth, availableHeight);

        // Snapshot original state for restoration after tests
        auto const originalLayout = state.getColumnLayout();

        // Track panes added by this test so we can remove them afterward
        std::vector<PaneId> addedPaneIds;
        while (layoutManager.getPaneCount() < 3)
        {
            Pane pane;
            pane.setName("Test Pane " + juce::String(layoutManager.getPaneCount() + 1));
            pane.setOrderIndex(static_cast<int>(layoutManager.getPaneCount()));
            addedPaneIds.push_back(pane.getId());
            layoutManager.addPane(pane);
        }

        tests.push_back(testSingleColumnLayout(state, editor_, layoutManager, availableArea));
        tests.push_back(testDoubleColumnLayout(state, editor_, layoutManager, availableArea));
        tests.push_back(testTripleColumnLayout(state, editor_, layoutManager, availableArea));

        // Remove panes added by this test to avoid leaking into live state
        for (const auto& id : addedPaneIds)
            layoutManager.removePane(id);

        // Restore original column layout
        state.setColumnLayout(originalLayout);
        editor_.resized();

        TestServerHandlerBase::countTestResults(tests, response);
        return response;
    });

    res.set_content(result.dump(), "application/json");
}

void TestRunnerHandler::handleRunRenderingTest(const httplib::Request& /*req*/, httplib::Response& res)
{
    auto const result = runOnMessageThread([this]() -> nlohmann::json {
        nlohmann::json response;
        nlohmann::json tests = nlohmann::json::array();

        // Test 1: Rendering mode check
        {
            nlohmann::json test;
            test["name"] = "RenderingModeCheck";
#if MULTISCOPER_ENABLE_OPENGL
            test["renderingMode"] = "OpenGL";
            test["passed"] = true;
            test["details"] = "OpenGL rendering is enabled";
#else
            test["renderingMode"] = "Software";
            test["passed"] = true;
            test["details"] = "Software rendering is enabled (OpenGL not compiled)";
#endif
            tests.push_back(test);
        }

        tests.push_back(testUIResponsiveness(editor_));

        // Test 3: Component hierarchy integrity
        {
            nlohmann::json test;
            test["name"] = "ComponentHierarchy";
            const auto& paneComponents = editor_.getPaneComponents();
            bool allPanesValid = true;
            for (const auto& paneComponent : paneComponents)
                if (!paneComponent)
                {
                    allPanesValid = false;
                    break;
                }
            test["passed"] = allPanesValid;
            test["details"] = "All pane components should be valid";
            test["paneCount"] = paneComponents.size();
            tests.push_back(test);
        }

        tests.push_back(testScreenshotGeneration(editor_));

        TestServerHandlerBase::countTestResults(tests, response);
        return response;
    });

    res.set_content(result.dump(), "application/json");
}

} // namespace multiscoper
