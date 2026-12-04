/*
    MultiScoper - State Persistence Tests: Load Operations
    Tests for state deserialization, XML parsing, and load operations
*/

#include "core/MultiScoperState.h"

#include "helpers/Fixtures.h"
#include "helpers/StateBuilder.h"

#include <gtest/gtest.h>

using namespace multiscoper;
using namespace multiscoper::test;

class StatePersistenceLoadTest : public StateTestFixture
{
};

// Test: Empty XML handling
TEST_F(StatePersistenceLoadTest, EmptyXmlHandling)
{
    EXPECT_FALSE(state->fromXmlString(""));
    EXPECT_FALSE(state->fromXmlString("invalid xml"));
}

// Test: Invalid XML handling
TEST_F(StatePersistenceLoadTest, InvalidXmlHandling)
{
    // Valid XML but wrong structure
    EXPECT_FALSE(state->fromXmlString("<WrongRoot></WrongRoot>"));
}

// Test: XML with missing child nodes
TEST_F(StatePersistenceLoadTest, XmlWithMissingChildNodes)
{
    // Valid MultiScoperState but missing all child nodes
    juce::String const minimalXml = "<MultiScoperState version=\"3\"/>";
    EXPECT_TRUE(state->fromXmlString(minimalXml));

    // Should have empty oscillators
    EXPECT_TRUE(state->getOscillators().empty());

    // Adding oscillator should still work (creates Oscillators node)
    auto const osc = OscillatorBuilder().withName("Test").build();
    state->addOscillator(osc);
    EXPECT_EQ(state->getOscillators().size(), 1);
}

// Test: Setting theme after loading minimal state creates missing Theme node
TEST_F(StatePersistenceLoadTest, SetThemeNameAfterMissingChildNodesCreatesThemeNode)
{
    ASSERT_TRUE(state->fromXmlString("<MultiScoperState version=\"3\"/>"));

    state->setThemeName("Recovered Theme");

    EXPECT_EQ(state->getThemeName(), "Recovered Theme");
}

// Test: Setting layout after loading minimal state creates missing Layout node
TEST_F(StatePersistenceLoadTest, SetColumnLayoutAfterMissingChildNodesCreatesLayoutNode)
{
    ASSERT_TRUE(state->fromXmlString("<MultiScoperState version=\"3\"/>"));

    state->setColumnLayout(ColumnLayout::Triple);

    EXPECT_EQ(state->getColumnLayout(), ColumnLayout::Triple);
}

// Test: XML with partial child nodes
TEST_F(StatePersistenceLoadTest, XmlWithPartialChildNodes)
{
    // Has Oscillators but missing Layout and Theme
    juce::String const partialXml = R"(
        <MultiScoperState version="3">
            <Oscillators/>
        </MultiScoperState>
    )";
    EXPECT_TRUE(state->fromXmlString(partialXml));

    // Should use defaults for missing nodes
    EXPECT_EQ(state->getThemeName(), "Dark Professional");
}

// Test: Corrupted oscillator data recovery
TEST_F(StatePersistenceLoadTest, CorruptedOscillatorDataRecovery)
{
    // Oscillator with invalid/missing properties
    juce::String const xmlWithBadOsc = R"(
        <MultiScoperState version="3">
            <Oscillators>
                <Oscillator/>
                <Oscillator id="valid-id" name="Valid Osc"/>
            </Oscillators>
        </MultiScoperState>
    )";
    EXPECT_TRUE(state->fromXmlString(xmlWithBadOsc));

    // Should load what it can
    auto const oscillators = state->getOscillators();
    EXPECT_GE(oscillators.size(), 1);
}

// Test: Construct from valid XML
TEST_F(StatePersistenceLoadTest, ConstructFromValidXml)
{
    juce::String const xml = R"(
        <MultiScoperState version="3">
            <Oscillators/>
            <Theme themeName="Constructed Theme"/>
        </MultiScoperState>
    )";

    MultiScoperState const loaded(xml);

    EXPECT_EQ(loaded.getThemeName(), "Constructed Theme");
}

// Test: Construct from invalid XML
TEST_F(StatePersistenceLoadTest, ConstructFromInvalidXml)
{
    MultiScoperState const loaded("invalid xml content");

    // Should have default loaded
    EXPECT_EQ(loaded.getSchemaVersion(), MultiScoperState::CURRENT_SCHEMA_VERSION);
    EXPECT_EQ(loaded.getThemeName(), "Dark Professional");
}

// Test: Construct from empty string
TEST_F(StatePersistenceLoadTest, ConstructFromEmptyString)
{
    MultiScoperState const loaded("");

    // Should have default loaded
    EXPECT_EQ(loaded.getSchemaVersion(), MultiScoperState::CURRENT_SCHEMA_VERSION);
}

// Test: Display options defaults
TEST_F(StatePersistenceLoadTest, DisplayOptionsDefaults)
{
    // Check defaults
    EXPECT_TRUE(state->isShowGridEnabled());
    EXPECT_TRUE(state->isAutoScaleEnabled());
    EXPECT_FLOAT_EQ(state->getGainDb(), 0.0f);
}

// Test: Sidebar defaults
TEST_F(StatePersistenceLoadTest, SidebarDefaults)
{
    EXPECT_EQ(state->getSidebarWidth(), 300);
    EXPECT_FALSE(state->isSidebarCollapsed());
}

// Note: GlobalPreferences tests are in test_global_preferences.cpp
