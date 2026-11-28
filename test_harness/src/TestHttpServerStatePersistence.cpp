/*
    MultiScoper Test Harness - HTTP Server: Single-Track State Persistence

    The /state/save and /state/load endpoints persist a single track's plugin
    state to/from an XML file. This is the raw XML path (no multi-track
    bundling) — see TestHttpServerProject.cpp for the multi-track equivalent.

    restoreLoadedState is defined here as well because /state/load and
    /project/reopen share it; it restores through setStateInformation, the
    host path, so the open editor refreshes itself exactly as in a DAW.
*/

#include "core/MultiScoperState.h"
#include "core/dsp/TimingEngine.h"

#include "HarnessFilePaths.h"
#include "TestHttpServer.h"

namespace multiscoper::test
{

void TestHttpServer::handleStateSave(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const path = body.value("path", "/tmp/state.xml");
        const auto target = resolvePathForWriting(path);
        if (!target.ok())
        {
            res.status = 400;
            res.set_content(errorResponse(target.error.toStdString()).dump(), "application/json");
            return;
        }
        const auto trackIdOpt = tryResolveTrackId(req, res);
        if (!trackIdOpt)
            return;
        const int trackId = *trackIdOpt;

        auto const xml = std::make_shared<juce::String>();
        const auto result = runOnTrackSync(
            trackId,
            [xml](TestTrack& track) {
                auto& processor = track.getProcessor();
                auto& stateTree = processor.getState().getState();
                auto const timingState = processor.getTimingEngine().toValueTree();
                auto const existingTiming = stateTree.getChildWithName(StateIds::Timing);
                if (existingTiming.isValid())
                    stateTree.removeChild(existingTiming, nullptr);
                stateTree.appendChild(timingState, nullptr);
                *xml = processor.getState().toXmlString();
            },
            5000);

        if (respondIfTrackCallFailed(result, res, "No tracks available", "Timeout serializing state"))
            return;

        const bool written = target.file.replaceWithText(*xml);
        if (written && target.file.existsAsFile())
            res.set_content(successResponse().dump(), "application/json");
        else
            res.set_content(errorResponse("Failed to write state to: " + path).dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

bool TestHttpServer::restoreLoadedState(MultiScoperPluginProcessor& processor, const juce::String& xml)
{
    // setStateInformation cannot report a parse failure to its host; check here
    // so /state/load and /project/reopen answer with an error instead of success.
    if (juce::parseXML(xml) == nullptr)
        return false;

    // Prefer the production setStateInformation path so every restore hits
    // the same code the DAW drives — including reRegisterUnderPersistedTrackIdentifier,
    // the branch that rebinds this instance to its persisted SourceId. The
    // legacy direct-fromXmlString path bypassed that and silently broke the
    // cross-session binding invariant exercised by test_project_save_reload.
    const auto* const utf8 = xml.toRawUTF8();
    const int sizeBytes = static_cast<int>(xml.getNumBytesAsUTF8());
    processor.setStateInformation(utf8, sizeBytes);

    // setStateInformation is synchronous on the message thread (this path always
    // is), and the open editor resyncs itself via StateListener::stateRestored —
    // exactly what a host recalling a session gets. No UI poking here, or the
    // harness would hide a missing production refresh.
    return true;
}

void TestHttpServer::handleStateLoad(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = json::parse(req.body);
        std::string const path = body.value("path", "");
        const auto source = resolvePathForReading(path);
        if (!source.ok())
        {
            res.status = 400;
            res.set_content(errorResponse(source.error.toStdString()).dump(), "application/json");
            return;
        }

        juce::String const xml = source.file.loadFileAsString();
        const auto trackIdOpt = tryResolveTrackId(req, res);
        if (!trackIdOpt)
            return;
        const int trackId = *trackIdOpt;

        auto const success = std::make_shared<bool>(false);
        const auto result = runOnTrackSync(
            trackId,
            [this, success, xml](TestTrack& track) { *success = restoreLoadedState(track.getProcessor(), xml); }, 5000);

        if (respondIfTrackCallFailed(result, res, "No tracks available", "Timeout restoring state"))
            return;

        if (*success)
            res.set_content(successResponse().dump(), "application/json");
        else
            res.set_content(errorResponse("Failed to restore state from XML").dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

} // namespace multiscoper::test
