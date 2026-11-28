/*
    MultiScoper Test Harness - HTTP Server: Diagnostic Snapshot Handler

    Single endpoint that dumps the complete plugin state for automated diagnosis.
    Designed to be consumed by AI coding agents and scenario-based test runners.
*/

#include "core/MultiScoperState.h"
#include "core/dsp/TimingEngine.h"
#include "core/dsp/TimingEngineTypes.h"
#include "core/interfaces/IAudioBuffer.h"
#include "core/interfaces/IInstanceRegistry.h"
#include "ui/layout/PaneComponent.h"
#include "ui/panels/WaveformComponent.h"

#include "TestAudioGenerator.h"
#include "TestElementRegistry.h"
#include "TestHttpServer.h"
#include "TestLogCapture.h"
#include "plugin/PluginEditor.h"
#include "plugin/PluginFactory.h"

#include <algorithm>

namespace multiscoper::test
{

namespace
{

json snapshotOscillators(MultiScoperPluginProcessor& processor)
{
    auto const& state = processor.getState();
    auto const oscillators = state.getOscillators();
    json arr = json::array();

    for (const auto& osc : oscillators)
    {
        json j;
        j["id"] = osc.getId().id.toStdString();
        j["name"] = osc.getName().toStdString();
        j["sourceId"] = osc.getSourceId().id.toStdString();
        j["paneId"] = osc.getPaneId().id.toStdString();
        j["mode"] = processingModeToString(osc.getProcessingMode()).toStdString();
        j["orderIndex"] = osc.getOrderIndex();
        j["visible"] = osc.isVisible();
        j["opacity"] = osc.getOpacity();
        j["lineWidth"] = osc.getLineWidth();

        // Capture buffer stats for this oscillator's source
        auto const buffer = processor.getBuffer(osc.getSourceId());
        if (buffer)
        {
            auto available = static_cast<int64_t>(buffer->getAvailableSamples());
            float peakL = buffer->getPeakLevel(0, 1024);
            float peakR = buffer->getPeakLevel(1, 1024);
            j["captureBuffer"] = {{"available", available},
                                  {"peakL", peakL},
                                  {"peakR", peakR},
                                  {"rmsL", buffer->getRMSLevel(0, 1024)},
                                  {"rmsR", buffer->getRMSLevel(1, 1024)},
                                  {"peak", std::max(peakL, peakR)},
                                  {"hasData", available > 0 && std::max(peakL, peakR) > 0.0001f}};
        }
        else
        {
            j["captureBuffer"] = {{"available", 0}, {"peakL", 0}, {"peakR", 0},      {"rmsL", 0},
                                  {"rmsR", 0},      {"peak", 0},  {"hasData", false}};
        }

        arr.push_back(j);
    }
    return arr;
}

json snapshotPanes(const MultiScoperState& state)
{
    const auto& layoutManager = state.getLayoutManager();
    json arr = json::array();
    for (const auto& pane : layoutManager.getPanes())
    {
        arr.push_back({{"id", pane.getId().id.toStdString()},
                       {"name", pane.getName().toStdString()},
                       {"column", pane.getColumnIndex()},
                       {"order", pane.getOrderIndex()},
                       {"collapsed", pane.isCollapsed()}});
    }
    return arr;
}

json snapshotTransport(TestDAW& daw)
{
    auto const& transport = daw.getTransport();
    return {{"playing", transport.isPlaying()},
            {"bpm", transport.getBpm()},
            {"positionSamples", transport.getPositionSamples()},
            {"sampleRate", daw.getSampleRate()}};
}

json snapshotTiming(MultiScoperPluginProcessor& processor)
{
    auto const& timingEngine = processor.getTimingEngine();
    auto config = timingEngine.getConfig();
    double const sr = processor.getSampleRate();
    return {{"mode", config.timingMode == TimingMode::TIME ? "TIME" : "MELODIC"},
            {"timeIntervalMs", config.timeIntervalMs},
            {"actualIntervalMs", config.actualIntervalMs},
            {"noteInterval", static_cast<int>(config.noteInterval)},
            {"internalBPM", config.internalBPM},
            {"hostBPM", config.hostBPM},
            {"hostSyncEnabled", config.hostSyncEnabled},
            {"displaySamples", timingEngine.getDisplaySampleCount(sr)},
            {"triggerMode", static_cast<int>(config.triggerMode)},
            {"triggerThreshold", config.triggerThreshold},
            {"triggerHysteresis", config.triggerHysteresis}};
}

json snapshotSources(IInstanceRegistry const& registry)
{
    json arr = json::array();
    auto const allSources = registry.getAllSources();
    for (const auto& s : allSources)
    {
        arr.push_back({{"id", s.sourceId.id.toStdString()},
                       {"name", s.name.toStdString()},
                       {"channels", s.channelCount},
                       {"sampleRate", s.sampleRate}});
    }
    return arr;
}

json snapshotUI()
{
    auto& registry = TestElementRegistry::getInstance();
    auto const elements = registry.getAllElements();
    json ids = json::array();
    for (const auto& [id, _] : elements)
        ids.push_back(id.toStdString());
    return {{"elementCount", static_cast<int>(elements.size())}, {"elementIds", ids}};
}

json snapshotMetrics(TestMetrics& metrics)
{
    auto snapshot = metrics.getCurrentSnapshot();
    return {{"fps", snapshot.fps},
            {"cpuPercent", snapshot.cpuPercent},
            {"memoryMB", snapshot.memoryMB},
            {"oscillatorCount", snapshot.oscillatorCount},
            {"sourceCount", snapshot.sourceCount}};
}

json snapshotLogs()
{
    auto const entries = TestLogCapture::getInstance().getRecentLogs(50);
    json arr = json::array();
    for (const auto& e : entries)
    {
        arr.push_back({{"t", e.timestampMs}, {"msg", e.message}});
    }
    return arr;
}

json snapshotAudioGenerators(TestDAW& daw)
{
    // Iterate on the message thread — add/remove track also runs on the MT,
    // so walking the vector here cannot race a slot reassignment.  Outputs
    // (`arr`, `done`) are heap-owned via shared_ptr so the MT lambda is safe
    // even if we return early on timeout. `&daw` is fine: TestDAW has
    // process lifetime (owned by the application).
    auto const arr = std::make_shared<json>(json::array());
    auto const done = std::make_shared<juce::WaitableEvent>();
    juce::MessageManager::callAsync([&daw, arr, done] {
        for (int i = 0; i < daw.getNumTracks(); ++i)
        {
            auto* track = daw.getTrack(i);
            if (!track)
                continue;
            auto const& gen = track->getAudioGenerator();
            arr->push_back({{"track", i},
                            {"waveform", TestAudioGenerator::waveformToString(gen.getWaveform()).toStdString()},
                            {"frequency", gen.getFrequency()},
                            {"amplitude", gen.getAmplitude()},
                            {"generating", gen.isGenerating()}});
        }
        done->signal();
    });
    if (!done->wait(3000))
    {
        // Do NOT dereference `arr` here: the MT lambda may still fire and
        // mutate the same json object, racing with our copy. Return a
        // distinct diagnostic payload instead so callers can tell a timeout
        // apart from an actually-empty generator list.
        juce::Logger::writeToLog("[snapshotAudioGenerators] soft timeout 3000ms; giving up");
        return json{{"_timeout", true}, {"_error", "snapshotAudioGenerators timeout after 3000ms"}};
    }
    return *arr;
}

json serializeWaveformState(WaveformComponent* wf, const Oscillator* osc)
{
    wf->forceUpdateWaveformData();
    json j;
    j["oscillatorId"] = osc->getId().id.toStdString();
    j["name"] = osc->getName().toStdString();
    j["hasWaveformData"] = wf->hasWaveformData();
    j["peakLevel"] = wf->getPeakLevel();
    j["rmsLevel"] = wf->getRMSLevel();
    j["showGrid"] = wf->isGridVisible();
    j["autoScale"] = wf->isAutoScaleEnabled();
    j["holdDisplay"] = wf->isHoldDisplayEnabled();
    const auto history = wf->getHistoryView();
    j["history"] = history ? json{{"offsetSeconds", history->offsetSeconds}, {"lengthSeconds", history->lengthSeconds}}
                           : json(nullptr);
    j["gainLinear"] = wf->getGainLinear();
    j["signalScale"] = wf->getSignalScale();
    j["opacity"] = wf->getOpacity();
    j["lineWidth"] = wf->getLineWidth();
    j["visualPresetId"] = wf->getVisualPresetId().toStdString();
    j["shaderId"] = wf->getShaderId().toStdString();
    j["displaySamples"] = wf->getDisplaySamples();
    j["processingMode"] = static_cast<int>(wf->getProcessingMode());
    j["mode"] = processingModeToString(wf->getProcessingMode()).toStdString();
    const auto displayed = wf->getDisplayedPeaks();
    j["displayedPeaks"] = {{"primary", displayed.primary},
                           {"secondary", displayed.secondary ? json(*displayed.secondary) : json(nullptr)}};
    const auto trigger = wf->getTrigger();
    j["triggerEnabled"] = trigger.enabled;
    j["triggerEdge"] = triggerEdgeToString(trigger.edge).toStdString();
    j["triggerLevel"] = trigger.level;
    j["frameTriggered"] = wf->isFrameTriggered();
    const auto correlation = wf->getCorrelation();
    j["correlation"] = correlation ? json(*correlation) : json(nullptr);
    auto const c = wf->getColour();
    j["colour"] = {{"r", c.getRed()}, {"g", c.getGreen()}, {"b", c.getBlue()}, {"a", c.getAlpha()}};
    auto const bounds = wf->getBounds();
    j["bounds"] = {{"x", bounds.getX()}, {"y", bounds.getY()}, {"w", bounds.getWidth()}, {"h", bounds.getHeight()}};
    return j;
}

json rectJson(juce::Rectangle<int> r)
{
    return {{"x", r.getX()}, {"y", r.getY()}, {"w", r.getWidth()}, {"h", r.getHeight()}};
}

json serializeGpuStatus(const GpuStatus& gpu)
{
    return {{"contextReady", gpu.contextReady},
            {"engineReady", gpu.engineReady},
            {"glMajor", gpu.glMajor},
            {"glMinor", gpu.glMinor},
            {"coreProfile", gpu.coreProfile}};
}

json serializePane(MultiScoperPluginEditor const& editor, PaneComponent const& pane, size_t index)
{
    json paneJson;
    paneJson["index"] = index;
    paneJson["paneId"] = pane.getPaneId().id.toStdString();
    paneJson["oscillatorCount"] = pane.getOscillatorCount();
    paneJson["bounds"] = rectJson(pane.getBounds());

    json waveformsArr = json::array();
    for (size_t wi = 0; wi < pane.getOscillatorCount(); ++wi)
    {
        auto* wf = pane.getWaveformAt(wi);
        const auto* osc = pane.getOscillatorAt(wi);
        if (wf == nullptr || osc == nullptr)
            continue;
        auto wfJson = serializeWaveformState(wf, osc);
        // Plot area in editor coordinates, for pixel checks on window screenshots
        wfJson["editorBounds"] = rectJson(editor.getLocalArea(wf, wf->getLocalBounds()));
        waveformsArr.push_back(std::move(wfJson));
    }
    paneJson["waveforms"] = std::move(waveformsArr);
    return paneJson;
}

} // anonymous namespace

static json snapshotGUI(TestDAW& daw)
{
    // Must read WaveformComponent state on the message thread. Outputs
    // (`result`, `done`) are heap-owned via shared_ptr so the MT lambda is
    // safe even if we return early on timeout.
    //
    // Fetch the editor pointer inside the MT lambda. Reading it here on the
    // HTTP worker thread and capturing across the dispatch could land us on
    // a stale pointer if the editor is closed between post and execution.
    auto const result = std::make_shared<json>();
    (*result)["editorOpen"] = false;

    auto const done = std::make_shared<juce::WaitableEvent>();
    juce::MessageManager::callAsync([&daw, result, done] {
        auto const* editor = daw.getPrimaryEditor();
        auto const* multiscoperEditor = dynamic_cast<const MultiScoperPluginEditor*>(editor);
        if (!multiscoperEditor)
        {
            done->signal();
            return;
        }

        (*result)["editorOpen"] = true;
        (*result)["editorSize"] = {{"w", multiscoperEditor->getWidth()}, {"h", multiscoperEditor->getHeight()}};
        (*result)["gpu"] = serializeGpuStatus(multiscoperEditor->getGpuStatus());
        (*result)["tooltipsShown"] = multiscoperEditor->areTooltipsShown();
        (*result)["statusBarShown"] = multiscoperEditor->isStatusBarShown();
        const auto& paneComponents = multiscoperEditor->getPaneComponents();
        json panesArr = json::array();
        for (size_t pi = 0; pi < paneComponents.size(); ++pi)
        {
            if (auto const* pane = paneComponents[pi].get())
                panesArr.push_back(serializePane(*multiscoperEditor, *pane, pi));
        }
        (*result)["panes"] = panesArr;
        done->signal();
    });
    if (!done->wait(3000))
    {
        // Same rationale as snapshotAudioGenerators: on timeout the MT
        // lambda may still execute and write to *result, so returning it
        // would race with a later write. Emit a distinct timeout payload.
        juce::Logger::writeToLog("[snapshotGUI] soft timeout 3000ms; giving up");
        return json{{"_timeout", true}, {"_error", "snapshotGUI timeout after 3000ms"}};
    }

    return *result;
}

void TestHttpServer::setupDiagnosticRoutes()
{
    // Complete state dump for AI agent consumption
    server_->Get("/diagnostic/snapshot",
                 [this](const httplib::Request& req, httplib::Response& res) { handleDiagnosticSnapshot(req, res); });

    // Failed JUCE assertions; conftest fails the test during which one fired
    server_->Get("/diagnostic/assertions",
                 [this](const httplib::Request& req, httplib::Response& res) { handleAssertions(req, res); });

    // Fails a jassert on purpose, so the suite can prove assertions reach it
    server_->Post("/diagnostic/assertions/trigger", [this](const httplib::Request&, httplib::Response& res) {
        jassertfalse;
        res.set_content(successResponse({{"count", TestLogCapture::getInstance().getAssertionCount()}}).dump(),
                        "application/json");
    });
}

void TestHttpServer::handleAssertions(const httplib::Request& req, httplib::Response& res)
{
    // ?after=N lists the assertions numbered above N; without it only the count is returned
    const auto& log = TestLogCapture::getInstance();
    json assertions = json::array();
    if (req.has_param("after"))
    {
        const auto after = juce::String(req.get_param_value("after")).getLargeIntValue();
        for (const auto& record : log.getAssertionsAfter(after))
            assertions.push_back({{"sequence", record.sequence}, {"message", record.message}});
    }
    res.set_content(successResponse({{"count", log.getAssertionCount()}, {"assertions", assertions}}).dump(),
                    "application/json");
}

void TestHttpServer::handleDiagnosticSnapshot(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        const auto trackIdOpt = tryResolveTrackId(req, res);
        if (!trackIdOpt)
            return;
        const int trackId = *trackIdOpt;
        auto const data = std::make_shared<json>();

        // Snapshots that read plugin state (oscillators / panes / timing /
        // sources) must run on the message thread: add/remove track and
        // state mutations are all MT-serialized, so a read inside the
        // lambda sees a coherent view. Sources in particular must come from
        // the *track-scoped* InstanceRegistry — in registry-isolation mode
        // PluginFactory's global registry reports peers the resolved track
        // cannot actually see, making /diagnostic/snapshot inconsistent.
        const auto result = runOnTrackSync(
            trackId,
            [data](TestTrack& track) {
                auto& processor = track.getProcessor();
                (*data)["oscillators"] = snapshotOscillators(processor);
                (*data)["panes"] = snapshotPanes(processor.getState());
                (*data)["timing"] = snapshotTiming(processor);
                (*data)["sources"] = snapshotSources(track.getInstanceRegistry());
            },
            5000);

        if (respondIfTrackCallFailed(result, res, "No track available", "Timeout collecting diagnostic snapshot"))
            return;

        (*data)["transport"] = snapshotTransport(daw_);
        // Atomics only: safe from the HTTP thread. processedTicks advancing
        // separates "audio stopped" from "audio runs but capture stays empty".
        (*data)["daw"] = {{"sampleRate", daw_.getSampleRate()},
                          {"bufferSize", daw_.getBufferSize()},
                          {"processedTicks", daw_.getProcessedTickCount()},
                          {"audioThreadPrepare", daw_.isAudioThreadPrepareMode()}};
        (*data)["audioGenerators"] = snapshotAudioGenerators(daw_);
        (*data)["ui"] = snapshotUI();
        (*data)["gui"] = snapshotGUI(daw_);
        (*data)["metrics"] = snapshotMetrics(metrics_);
        (*data)["logs"] = snapshotLogs();

        res.set_content(successResponse(*data).dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

} // namespace multiscoper::test
