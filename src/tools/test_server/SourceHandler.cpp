/*
    MultiScoper - Source Handler Implementation
*/

#include "tools/test_server/SourceHandler.h"

#include "core/DecimatingCaptureBuffer.h"
#include "core/InstanceRegistry.h"
#include "core/MultiScoperState.h"
#include "core/Oscillator.h"
#include "core/SharedCaptureBuffer.h"
#include "core/SourceActivity.h"
#include "ui/controllers/OscillatorPanelController.h"

#include "plugin/PluginEditor.h"
#include "plugin/PluginFactory.h"
#include "plugin/PluginProcessor.h"
#include "tools/test_server/TestServerUtils.h"
#include "tools/test_server/TestWaveformGenerator.h"

#include <utility>

namespace multiscoper
{

void SourceHandler::handleGetSources(const httplib::Request& /*req*/, httplib::Response& res)
{
    auto const result = runOnMessageThread([]() -> nlohmann::json {
        nlohmann::json response;
        auto const& registry = PluginFactory::getInstance().getInstanceRegistry();
        auto const sources = registry.getAllSources();

        nlohmann::json sourceList = nlohmann::json::array();
        for (const auto& source : sources)
        {
            nlohmann::json srcInfo;
            srcInfo["id"] = source.sourceId.id.toStdString();
            srcInfo["name"] = source.name.toStdString();
            srcInfo["channelCount"] = source.channelCount;
            srcInfo["sampleRate"] = source.sampleRate;
            srcInfo["activity"] = toString(measureSourceActivity(source)).toStdString();
            srcInfo["hasBuffer"] = !source.buffer.expired();
            sourceList.push_back(srcInfo);
        }

        response["sources"] = sourceList;
        response["count"] = static_cast<int>(sources.size());

        return response;
    });

    sendJson(res, result);
}

void SourceHandler::handleAddSource(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = nlohmann::json::parse(req.body.empty() ? "{}" : req.body);
        std::string const name = body.value("name", "Test Track");
        int const channelCount = body.value("channelCount", 2);
        double const sampleRate = body.value("sampleRate", 44100.0);
        std::string const trackId = body.value("trackId", juce::Uuid().toString().toStdString());

        // NOLINTNEXTLINE(bugprone-exception-escape)
        auto const result = runOnMessageThread([this, name, channelCount, sampleRate, trackId]() -> nlohmann::json {
            nlohmann::json response;
            auto& registry = PluginFactory::getInstance().getInstanceRegistry();

            // Create a new capture buffer for this source
            auto const captureBuffer = std::make_shared<SharedCaptureBuffer>();

            // Register the source
            SourceId const sourceId = registry.registerInstance(juce::String(trackId), captureBuffer,
                                                                juce::String(name), channelCount, sampleRate);

            // Store the buffer reference so it doesn't get destroyed
            testSourceBuffers_[sourceId.id.toStdString()] = captureBuffer;

            response["status"] = "ok";
            response["sourceId"] = sourceId.id.toStdString();
            response["name"] = name;
            response["channelCount"] = channelCount;
            response["sampleRate"] = sampleRate;
            response["sourceCount"] = static_cast<int>(registry.getSourceCount());

            return response;
        });

        sendJson(res, result);
    }
    catch (const std::exception& e)
    {
        sendJson(res, jsonError(e.what()), 400);
    }
}

void SourceHandler::handleRemoveSource(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = nlohmann::json::parse(req.body.empty() ? "{}" : req.body);
        std::string const sourceIdStr = body.value("sourceId", "");

        if (sourceIdStr.empty())
        {
            sendJson(res, jsonError("sourceId required"), 400);
            return;
        }

        // NOLINTNEXTLINE(bugprone-exception-escape)
        auto const result = runOnMessageThread([this, sourceIdStr]() -> nlohmann::json {
            nlohmann::json response;
            auto& registry = PluginFactory::getInstance().getInstanceRegistry();
            SourceId sourceId;
            sourceId.id = juce::String(sourceIdStr);

            // Unregister from registry
            registry.unregisterInstance(sourceId);

            // Remove from local buffer cache (fixing leak)
            testSourceBuffers_.erase(sourceIdStr);

            response["status"] = "ok";
            response["sourceId"] = sourceIdStr;
            response["sourceCount"] = static_cast<int>(registry.getSourceCount());

            return response;
        });

        sendJson(res, result);
    }
    catch (const std::exception& e)
    {
        sendJson(res, jsonError(e.what()), 400);
    }
}

nlohmann::json SourceHandler::assignSourceOnMessageThread(const std::string& oscillatorId, const std::string& sourceId,
                                                          int oscillatorIndex)
{
    nlohmann::json response;
    auto& state = editor_.getProcessor().getState();
    auto oscillators = state.getOscillators();

    auto const targetOscId = resolveOscillatorId(oscillatorId, oscillatorIndex, oscillators);
    if (!targetOscId.isValid())
    {
        response["error"] = "Invalid oscillator index";
        return response;
    }

    for (auto& osc : oscillators)
    {
        if (osc.getId().id != targetOscId.id)
            continue;

        SourceId newSourceId;
        newSourceId.id = juce::String(sourceId);
        osc.setSourceId(newSourceId);
        state.updateOscillator(osc);

        auto const& registry = PluginFactory::getInstance().getInstanceRegistry();
        auto const buffer = registry.getCaptureBuffer(newSourceId);

        if (auto* controller = editor_.getOscillatorPanelController())
            controller->updateOscillatorSource(targetOscId, newSourceId);

        response["status"] = "ok";
        response["oscillatorId"] = targetOscId.id.toStdString();
        response["sourceId"] = sourceId;
        response["hasBuffer"] = (buffer != nullptr);
        return response;
    }
    response["error"] = "Oscillator not found";
    return response;
}

void SourceHandler::handleAssignSource(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = nlohmann::json::parse(req.body);
        std::string const oscillatorId = body.value("oscillatorId", "");
        std::string const sourceId = body.value("sourceId", "");
        int const oscillatorIndex = body.value("oscillatorIndex", -1);

        if (oscillatorId.empty() && oscillatorIndex < 0)
        {
            sendJson(res, jsonError("oscillatorId or oscillatorIndex required"), 400);
            return;
        }

        // NOLINTNEXTLINE(bugprone-exception-escape)
        auto const result = runOnMessageThread([this, oscillatorId, sourceId, oscillatorIndex] {
            return assignSourceOnMessageThread(oscillatorId, sourceId, oscillatorIndex);
        });
        sendJson(res, result, result.contains("error") ? 400 : 200);
    }
    catch (const std::exception& e)
    {
        sendJson(res, jsonError(e.what()), 400);
    }
}

nlohmann::json SourceHandler::injectSourceDataOnMessageThread(const std::string& sourceId,
                                                              const std::string& waveformType, float frequency,
                                                              float amplitude, int numSamples, float sampleRate)
{
    nlohmann::json response;

    auto const& registry = PluginFactory::getInstance().getInstanceRegistry();
    SourceId srcId;
    srcId.id = juce::String(sourceId);
    auto captureBuffer = registry.getCaptureBuffer(srcId);

    if (!captureBuffer)
    {
        auto const it = testSourceBuffers_.find(sourceId);
        if (it != testSourceBuffers_.end())
            captureBuffer = it->second;
    }

    if (!captureBuffer)
    {
        response["error"] = "Source not found or no capture buffer";
        return response;
    }

    juce::AudioBuffer<float> testBuffer(2, numSamples);
    generateTestWaveform(testBuffer, waveformType, frequency, amplitude, sampleRate);

    auto const metadata = makeTestMetadata(sampleRate, numSamples);

    if (auto const decBuffer = std::dynamic_pointer_cast<DecimatingCaptureBuffer>(captureBuffer))
    {
        decBuffer->write(testBuffer, metadata);
    }
    else if (auto const sharedBuffer = std::dynamic_pointer_cast<SharedCaptureBuffer>(captureBuffer))
    {
        sharedBuffer->write(testBuffer, metadata, false);
    }
    else
    {
        response["error"] = "Buffer is not writable (unknown type)";
        return response;
    }

    editor_.repaint();

    response["status"] = "ok";
    response["sourceId"] = sourceId;
    response["waveformType"] = waveformType;
    response["frequency"] = frequency;
    response["amplitude"] = amplitude;
    response["samplesInjected"] = numSamples;
    return response;
}

void SourceHandler::handleInjectSourceData(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        auto const body = nlohmann::json::parse(req.body);
        std::string const sourceId = body.value("sourceId", "");
        std::string const waveformType = body.value("type", "sine");
        float const frequency = body.value("frequency", 440.0f);
        float const amplitude = body.value("amplitude", 0.8f);
        int const numSamples = body.value("samples", 4096);
        float const sampleRate = body.value("sampleRate", 44100.0f);

        if (sourceId.empty())
        {
            sendJson(res, jsonError("sourceId required"), 400);
            return;
        }
        if (!isValidWaveformType(waveformType))
        {
            // Same reasoning as WaveformHandler::handleInjectTestData —
            // silent silence-fallback lies to callers.
            sendJson(res, jsonError("unknown waveform type: " + waveformType), 400);
            return;
        }

        auto const result = runOnMessageThread([this, sourceId, waveformType, frequency, amplitude, numSamples,
                                                sampleRate] { // NOLINT(bugprone-exception-escape)
            return injectSourceDataOnMessageThread(sourceId, waveformType, frequency, amplitude, numSamples,
                                                   sampleRate);
        });
        sendJson(res, result, result.contains("error") ? 400 : 200);
    }
    catch (const std::exception& e)
    {
        sendJson(res, jsonError(e.what()), 400);
    }
}

} // namespace multiscoper
