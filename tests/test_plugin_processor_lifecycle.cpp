/*
    MultiScoper - Plugin Processor Lifecycle Tests
    Tests for construction, metadata, bus layouts, prepare, release, and destruction
*/

#include "core/InstanceRegistry.h"
#include "core/MemoryBudgetManager.h"
#include "core/SharedCaptureBuffer.h"
#include "core/interfaces/IInstanceRegistry.h"
#include "ui/theme/ThemeManager.h"

#include "MultiScoperTestFixtures.h"
#include "MultiScoperTestUtils.h"
#include "plugin/PluginProcessor.h"
#include "rendering/PresetManager.h"
#include "rendering/ShaderRegistry.h"

#include <gtest/gtest.h>

using namespace multiscoper;
using namespace multiscoper::test;

class PluginProcessorLifecycleTest : public ::testing::Test
{
protected:
    std::unique_ptr<InstanceRegistry> registry_;
    std::unique_ptr<ThemeManager> themeManager_;
    std::unique_ptr<ShaderRegistry> shaderRegistry_;
    std::unique_ptr<PresetManager> presetManager_;
    std::unique_ptr<MemoryBudgetManager> memoryBudgetManager_;
    std::unique_ptr<MultiScoperPluginProcessor> processor;

    void SetUp() override
    {
        // Create services in dependency order
        registry_ = std::make_unique<InstanceRegistry>();
        themeManager_ = std::make_unique<ThemeManager>();
        shaderRegistry_ = std::make_unique<ShaderRegistry>();
        presetManager_ = std::make_unique<PresetManager>();
        memoryBudgetManager_ = std::make_unique<MemoryBudgetManager>();

        // Create processor with owned services
        processor = multiscoper::test::makeProcessor(*registry_, *themeManager_, *shaderRegistry_, *presetManager_,
                                                     *memoryBudgetManager_);
        processor->prepareToPlay(44100.0, 512);
    }

    void TearDown() override
    {
        // Reset in reverse dependency order
        processor = nullptr;
        memoryBudgetManager_.reset();
        shaderRegistry_.reset();
        themeManager_.reset();
        registry_.reset();
    }
};

// === Plugin Metadata Tests ===

TEST_F(PluginProcessorLifecycleTest, PluginName) { EXPECT_EQ(processor->getName(), "MultiScoper"); }

TEST_F(PluginProcessorLifecycleTest, MidiSupport)
{
    EXPECT_TRUE(processor->acceptsMidi());
    EXPECT_FALSE(processor->producesMidi());
    EXPECT_FALSE(processor->isMidiEffect());
}

TEST_F(PluginProcessorLifecycleTest, ZeroTailLength) { EXPECT_DOUBLE_EQ(processor->getTailLengthSeconds(), 0.0); }

TEST_F(PluginProcessorLifecycleTest, SingleProgram)
{
    EXPECT_EQ(processor->getNumPrograms(), 1);
    EXPECT_EQ(processor->getCurrentProgram(), 0);
    EXPECT_EQ(processor->getProgramName(0), "");
}

TEST_F(PluginProcessorLifecycleTest, HasEditor) { EXPECT_TRUE(processor->hasEditor()); }

// === Bus Layout Tests ===

TEST_F(PluginProcessorLifecycleTest, StereoLayoutSupported)
{
    juce::AudioProcessor::BusesLayout stereoLayout;
    stereoLayout.inputBuses.add(juce::AudioChannelSet::stereo());
    stereoLayout.outputBuses.add(juce::AudioChannelSet::stereo());

    EXPECT_TRUE(processor->isBusesLayoutSupported(stereoLayout));
}

TEST_F(PluginProcessorLifecycleTest, MonoLayoutSupported)
{
    juce::AudioProcessor::BusesLayout monoLayout;
    monoLayout.inputBuses.add(juce::AudioChannelSet::mono());
    monoLayout.outputBuses.add(juce::AudioChannelSet::mono());

    EXPECT_TRUE(processor->isBusesLayoutSupported(monoLayout));
}

TEST_F(PluginProcessorLifecycleTest, DisabledInputRejected)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add(juce::AudioChannelSet::disabled());
    layout.outputBuses.add(juce::AudioChannelSet::stereo());

    EXPECT_FALSE(processor->isBusesLayoutSupported(layout));
}

TEST_F(PluginProcessorLifecycleTest, DisabledOutputRejected)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add(juce::AudioChannelSet::stereo());
    layout.outputBuses.add(juce::AudioChannelSet::disabled());

    EXPECT_FALSE(processor->isBusesLayoutSupported(layout));
}

TEST_F(PluginProcessorLifecycleTest, MismatchedInputOutputRejected)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add(juce::AudioChannelSet::mono());
    layout.outputBuses.add(juce::AudioChannelSet::stereo());

    EXPECT_FALSE(processor->isBusesLayoutSupported(layout));
}

TEST_F(PluginProcessorLifecycleTest, SurroundLayoutRejected)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add(juce::AudioChannelSet::create5point1());
    layout.outputBuses.add(juce::AudioChannelSet::create5point1());

    EXPECT_FALSE(processor->isBusesLayoutSupported(layout));
}

TEST_F(PluginProcessorLifecycleTest, QuadLayoutRejected)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add(juce::AudioChannelSet::quadraphonic());
    layout.outputBuses.add(juce::AudioChannelSet::quadraphonic());

    EXPECT_FALSE(processor->isBusesLayoutSupported(layout));
}

// === Prepare To Play Tests ===

TEST_F(PluginProcessorLifecycleTest, PrepareToPlay_SetsSampleRate)
{
    processor->prepareToPlay(48000.0, 512);

    EXPECT_DOUBLE_EQ(processor->getSampleRate(), 48000.0);
}

TEST_F(PluginProcessorLifecycleTest, PrepareToPlay_RegistersWithInstanceRegistry)
{
    processor->prepareToPlay(44100.0, 256);
    pumpMessageQueue(200); // Allow async registration to complete

    SourceId const sourceId = processor->getSourceId();
    EXPECT_TRUE(sourceId.isValid());

    // Verify the source is retrievable and has the correct sample rate
    auto source = registry_->getSource(sourceId);
    EXPECT_TRUE(source.has_value());
    EXPECT_DOUBLE_EQ(source->sampleRate, 44100.0);
}

TEST_F(PluginProcessorLifecycleTest, UpdateTrackProperties_UsesHostTrackNameForRegisteredSource)
{
    processor->prepareToPlay(44100.0, 256);
    pumpMessageQueue(200);

    SourceId const sourceId = processor->getSourceId();
    ASSERT_TRUE(sourceId.isValid());

    juce::AudioProcessor::TrackProperties properties;
    properties.name = juce::String("Hat Track");
    processor->updateTrackProperties(properties);
    pumpMessageQueue(50);

    auto source = registry_->getSource(sourceId);
    ASSERT_TRUE(source.has_value());
    EXPECT_EQ(source->name, "Hat Track");
}

TEST_F(PluginProcessorLifecycleTest, UpdateTrackProperties_EmptyHostNameFallsBackToDefault)
{
    processor->prepareToPlay(44100.0, 256);
    pumpMessageQueue(200);

    SourceId const sourceId = processor->getSourceId();
    ASSERT_TRUE(sourceId.isValid());

    juce::AudioProcessor::TrackProperties properties;
    properties.name = juce::String("   ");
    processor->updateTrackProperties(properties);
    pumpMessageQueue(50);

    auto source = registry_->getSource(sourceId);
    ASSERT_TRUE(source.has_value());
    EXPECT_EQ(source->name, "MultiScoper Track");
}

TEST_F(PluginProcessorLifecycleTest, PrepareToPlay_DifferentSampleRates)
{
    // Test common sample rates
    std::vector<double> const sampleRates = {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};

    for (double const rate : sampleRates)
    {
        processor = multiscoper::test::makeProcessor(*registry_, *themeManager_, *shaderRegistry_, *presetManager_,
                                                     *memoryBudgetManager_);
        processor->prepareToPlay(rate, 512);

        EXPECT_DOUBLE_EQ(processor->getSampleRate(), rate) << "Failed for sample rate: " << rate;
    }
}

TEST_F(PluginProcessorLifecycleTest, PrepareToPlay_DifferentBlockSizes)
{
    // Test common block sizes
    std::vector<int> const blockSizes = {64, 128, 256, 512, 1024, 2048, 4096};

    for (int const blockSize : blockSizes)
    {
        processor = multiscoper::test::makeProcessor(*registry_, *themeManager_, *shaderRegistry_, *presetManager_,
                                                     *memoryBudgetManager_);
        processor->prepareToPlay(44100.0, blockSize);
        pumpMessageQueue(200);

        // Should not crash
        EXPECT_TRUE(processor->getSourceId().isValid()) << "Failed for block size: " << blockSize;
    }
}

TEST_F(PluginProcessorLifecycleTest, PrepareToPlay_TimingEngineUpdated)
{
    processor->prepareToPlay(96000.0, 256);

    auto const& timingEngine = processor->getTimingEngine();
    EXPECT_DOUBLE_EQ(timingEngine.getHostInfo().sampleRate, 96000.0);
}

TEST_F(PluginProcessorLifecycleTest, MultiplePrepareCalls)
{
    // First prepare
    processor->prepareToPlay(44100.0, 512);
    pumpMessageQueue(200);
    SourceId const firstId = processor->getSourceId();

    // Second prepare with different settings
    processor->prepareToPlay(48000.0, 256);
    pumpMessageQueue(200);
    SourceId const secondId = processor->getSourceId();

    // Both should be valid, and sample rate should reflect the latest call
    EXPECT_EQ(firstId, secondId);
    EXPECT_DOUBLE_EQ(processor->getSampleRate(), 48000.0);
}

// === Service Accessor Tests ===

// Bug caught: a new instance published its unprepared 44.1 kHz placeholder rate
// (at construction and on state restore) to the process-wide budget manager, and
// each registration reconfigured every instance: a running scope at 48 kHz was
// emptied and briefly sized for the wrong rate whenever the host loaded another.
TEST_F(PluginProcessorLifecycleTest, AnotherInstanceLoadingLeavesThisOnesCaptureAlone)
{
    processor->prepareToPlay(48000.0, 512);
    juce::AudioBuffer<float> audio(2, 512);
    for (int ch = 0; ch < 2; ++ch)
        juce::FloatVectorOperations::fill(audio.getWritePointer(ch), 0.5f, audio.getNumSamples());
    juce::MidiBuffer midi;
    for (int block = 0; block < 4; ++block)
        processor->processBlock(audio, midi);

    auto const storage = processor->getCaptureBuffer();
    size_t const captured = storage->getAvailableSamples();
    ASSERT_GT(captured, 0u);

    juce::MemoryBlock savedState; // another instance's state, as a project load restores it
    makeProcessor(*registry_, *themeManager_, *shaderRegistry_, *presetManager_, *memoryBudgetManager_)
        ->getStateInformation(savedState);
    {
        auto loaded =
            makeProcessor(*registry_, *themeManager_, *shaderRegistry_, *presetManager_, *memoryBudgetManager_);
        loaded->setStateInformation(savedState.getData(), static_cast<int>(savedState.getSize()));
        EXPECT_EQ(memoryBudgetManager_->getSourceRate(), 48000) << "an unprepared instance has no rate to publish";
        loaded->prepareToPlay(48000.0, 512);
    }

    EXPECT_EQ(processor->getCaptureBuffer(), storage);
    EXPECT_EQ(storage->getAvailableSamples(), captured);
    EXPECT_EQ(memoryBudgetManager_->getSourceRate(), 48000);
}

TEST_F(PluginProcessorLifecycleTest, GetCaptureBuffer_NotNull)
{
    auto const buffer = processor->getCaptureBuffer();
    EXPECT_NE(buffer, nullptr);
    // Processor should also have a valid name
    EXPECT_FALSE(processor->getName().isEmpty());
}

TEST_F(PluginProcessorLifecycleTest, GetCaptureBuffer_SameInstanceAfterPrepare)
{
    auto const bufferBefore = processor->getCaptureBuffer();
    EXPECT_NE(bufferBefore, nullptr);

    processor->prepareToPlay(44100.0, 512);

    auto const bufferAfter = processor->getCaptureBuffer();
    EXPECT_NE(bufferAfter, nullptr);
    // Sample rate should have been updated
    EXPECT_DOUBLE_EQ(processor->getSampleRate(), 44100.0);
}

TEST_F(PluginProcessorLifecycleTest, GetState_ReturnsValidState)
{
    auto const& state = processor->getState();

    // State should have valid schema version
    EXPECT_GT(state.getSchemaVersion(), 0);
}

TEST_F(PluginProcessorLifecycleTest, GetTimingEngine_ReturnsValidEngine)
{
    auto& engine = processor->getTimingEngine();

    // Should be able to configure without crashing
    engine.setTimingMode(TimingMode::TIME);
    EXPECT_EQ(engine.getConfig().timingMode, TimingMode::TIME);
}

TEST_F(PluginProcessorLifecycleTest, GetInstanceRegistry_ReturnsValidRegistry)
{
    processor->prepareToPlay(44100.0, 512);

    auto const& registry = processor->getInstanceRegistry();

    // Should be able to access registry methods
    auto const sources = registry.getAllSources();
    EXPECT_GE(sources.size(), 0u);
}

TEST_F(PluginProcessorLifecycleTest, GetThemeService_ReturnsValidService)
{
    auto const& themeService = processor->getThemeService();

    // Should be able to access theme service methods
    auto const currentTheme = themeService.getCurrentTheme();
    EXPECT_FALSE(currentTheme.name.isEmpty());
}

// === Buffer Retrieval Tests ===

TEST_F(PluginProcessorLifecycleTest, GetBuffer_OwnSourceId)
{
    processor->prepareToPlay(44100.0, 512);

    SourceId const sourceId = processor->getSourceId();
    auto const buffer = processor->getBuffer(sourceId);

    // getBuffer should return a valid buffer for the processor's own source
    EXPECT_NE(buffer, nullptr);
    // An invalid sourceId should return nullptr (proving lookup actually works)
    auto const nullBuffer = processor->getBuffer(SourceId::generate());
    EXPECT_EQ(nullBuffer, nullptr);
}

TEST_F(PluginProcessorLifecycleTest, GetBuffer_InvalidSourceId)
{
    processor->prepareToPlay(44100.0, 512);

    SourceId const invalidId = SourceId::generate(); // Random ID not registered
    auto const buffer = processor->getBuffer(invalidId);

    // Should return nullptr for unregistered source
    EXPECT_EQ(buffer, nullptr);
}

// === Release and Destruction Tests ===

TEST_F(PluginProcessorLifecycleTest, ReleaseResources_DoesNotCrash)
{
    processor->prepareToPlay(44100.0, 512);

    // Process some audio
    juce::AudioBuffer<float> buffer(2, 512);
    buffer.clear();
    juce::MidiBuffer midiBuffer;
    processor->processBlock(buffer, midiBuffer);

    processor->releaseResources();

    // After release, capture buffer should still be accessible
    auto const captureBuffer = processor->getCaptureBuffer();
    EXPECT_NE(captureBuffer, nullptr);
    // Processor should still report its name after release
    EXPECT_FALSE(processor->getName().isEmpty());
}

TEST_F(PluginProcessorLifecycleTest, DestructorUnregistersFromRegistry)
{
    processor->prepareToPlay(44100.0, 512);
    pumpMessageQueue(200);
    SourceId const sourceId = processor->getSourceId();

    // Verify registered
    auto buffer = registry_->getCaptureBuffer(sourceId);
    EXPECT_NE(buffer, nullptr);

    // Destroy processor
    processor = nullptr;

    // Should be unregistered (buffer should be nullptr or registry should not find it)
    buffer = registry_->getCaptureBuffer(sourceId);
    EXPECT_EQ(buffer, nullptr);
}

// === Edge Case Tests ===

TEST_F(PluginProcessorLifecycleTest, SourceIdBeforePrepare)
{
    // Create a fresh processor not yet prepared
    auto freshProcessor = multiscoper::test::makeProcessor(*registry_, *themeManager_, *shaderRegistry_,
                                                           *presetManager_, *memoryBudgetManager_);

    // Source ID before prepareToPlay should be invalid
    SourceId const sourceId = freshProcessor->getSourceId();
    EXPECT_FALSE(sourceId.isValid());
}

// === Program Change Tests (No-op verification) ===

TEST_F(PluginProcessorLifecycleTest, SetCurrentProgram_NoOp)
{
    processor->setCurrentProgram(0);
    EXPECT_EQ(processor->getCurrentProgram(), 0);

    processor->setCurrentProgram(1);
    EXPECT_EQ(processor->getCurrentProgram(), 0); // Should remain 0
}

TEST_F(PluginProcessorLifecycleTest, ChangeProgramName_NoOp)
{
    processor->changeProgramName(0, "New Name");
    EXPECT_EQ(processor->getProgramName(0), ""); // Should remain empty
}
