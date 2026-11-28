/*
    MultiScoper Test Harness - HTTP Server: Pane Management Handlers
*/

#include "core/MultiScoperState.h"
#include "ui/layout/PaneComponent.h"

#include "TestHttpServer.h"
#include "plugin/PluginEditor.h"
#include "plugin/PluginFactory.h"

#include <utility>

namespace multiscoper::test
{

namespace
{

void reassignOrphansAndRemovePane(MultiScoperState& state, PaneLayoutManager& layoutManager, PaneId paneId)
{
    PaneId fallback = PaneId::invalid();
    for (const auto& pane : layoutManager.getPanes())
        if (pane.getId() != paneId)
        {
            fallback = pane.getId();
            break;
        }

    for (auto& osc : state.getOscillators())
    {
        if (osc.getPaneId() == paneId)
        {
            osc.setPaneId(fallback);
            state.updateOscillator(osc);
        }
    }
    layoutManager.removePane(paneId);
}

} // namespace

void TestHttpServer::handlePaneAdd(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        const auto trackIdOpt = tryResolveTrackId(req, res);
        if (!trackIdOpt)
            return;
        const int trackId = *trackIdOpt;
        auto const body = json::parse(req.body);
        std::string const name = body.value("name", "");

        auto const pane = std::make_shared<Pane>();
        const auto result = runOnTrackSync(
            trackId,
            [pane, name](TestTrack& track) {
                auto& layoutManager = track.getProcessor().getState().getLayoutManager();
                if (!name.empty())
                    pane->setName(juce::String(name));
                else
                    pane->setName("Pane " + juce::String(layoutManager.getPaneCount() + 1));
                pane->setOrderIndex(static_cast<int>(layoutManager.getPaneCount()));
                layoutManager.addPane(*pane);
                if (auto* ed = dynamic_cast<MultiScoperPluginEditor*>(track.getEditor()))
                    ed->refreshPanels();
            },
            5000);

        if (respondIfTrackCallFailed(result, res, "No track available", "Timeout adding pane"))
            return;

        json data;
        data["id"] = pane->getId().id.toStdString();
        data["name"] = pane->getName().toStdString();
        res.set_content(successResponse(data).dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

namespace
{
enum class RemovePaneOutcome
{
    Removed,
    LastPane,
    PaneMissing
};

RemovePaneOutcome removePaneOnTrack(TestTrack& track, const PaneId& paneId)
{
    auto& state = track.getProcessor().getState();
    auto& layoutManager = state.getLayoutManager();
    if (layoutManager.getPaneCount() <= 1)
        return RemovePaneOutcome::LastPane;
    // PaneLayoutManager::removePane silently no-ops on unknown IDs; without
    // this explicit check the handler would lie "success" for a call that
    // did nothing.
    bool exists = false;
    for (const auto& p : layoutManager.getPanes())
        if (p.getId() == paneId)
        {
            exists = true;
            break;
        }
    if (!exists)
        return RemovePaneOutcome::PaneMissing;
    reassignOrphansAndRemovePane(state, layoutManager, paneId);
    if (auto* ed = dynamic_cast<MultiScoperPluginEditor*>(track.getEditor()))
        ed->refreshPanels();
    return RemovePaneOutcome::Removed;
}
} // namespace

void TestHttpServer::handlePaneRemove(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        const auto trackIdOpt = tryResolveTrackId(req, res);
        if (!trackIdOpt)
            return;
        const int trackId = *trackIdOpt;
        auto const body = json::parse(req.body);
        std::string const idStr = body.value("id", "");
        if (idStr.empty())
        {
            res.set_content(errorResponse("Pane 'id' is required").dump(), "application/json");
            return;
        }

        PaneId const paneId{juce::String(idStr)};
        auto const outcome = std::make_shared<RemovePaneOutcome>(RemovePaneOutcome::Removed);

        const auto result = runOnTrackSync(
            trackId, [paneId, outcome](TestTrack& track) { *outcome = removePaneOnTrack(track, paneId); }, 5000);

        if (respondIfTrackCallFailed(result, res, "No track available", "Timeout removing pane"))
            return;
        if (*outcome == RemovePaneOutcome::LastPane)
        {
            res.set_content(errorResponse("Cannot remove the last pane").dump(), "application/json");
            return;
        }
        if (*outcome == RemovePaneOutcome::PaneMissing)
        {
            // Follow the handler convention: keep status 200 with success=false
            // in the body. The harness installs a generic error_handler that
            // clobbers response bodies for non-2xx status, so setting
            // res.status=404 would lose our specific "Pane not found: X".
            res.set_content(errorResponse("Pane not found: " + idStr).dump(), "application/json");
            return;
        }

        json data;
        data["id"] = idStr;
        res.set_content(successResponse(data).dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

namespace
{

enum class MoveOutcome
{
    Moved,
    OscillatorMissing,
    PaneMissing
};

/// Message thread: moves the oscillator to the pane and refreshes the open editor.
MoveOutcome moveOscillatorToPane(TestTrack& track, const OscillatorId& oscId, const PaneId& targetPaneId)
{
    auto& state = track.getProcessor().getState();
    auto oscillator = state.getOscillator(oscId);
    if (!oscillator.has_value())
        return MoveOutcome::OscillatorMissing;
    if (state.getLayoutManager().getPane(targetPaneId) == nullptr)
        return MoveOutcome::PaneMissing;
    oscillator->setPaneId(targetPaneId);
    state.updateOscillator(*oscillator);
    if (auto* editor = dynamic_cast<MultiScoperPluginEditor*>(track.getEditor()))
        editor->refreshPanels();
    return MoveOutcome::Moved;
}

} // namespace

void TestHttpServer::handleOscillatorMove(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        const auto trackIdOpt = tryResolveTrackId(req, res);
        if (!trackIdOpt)
            return;
        const int trackId = *trackIdOpt;
        auto const body = json::parse(req.body);
        std::string const idStr = body.value("id", "");
        std::string const paneIdStr = body.value("paneId", "");

        if (idStr.empty() || paneIdStr.empty())
        {
            res.set_content(errorResponse("'id' and 'paneId' are required").dump(), "application/json");
            return;
        }

        OscillatorId const oscId{juce::String(idStr)};
        PaneId const targetPaneId{juce::String(paneIdStr)};

        auto const outcome = std::make_shared<MoveOutcome>(MoveOutcome::Moved);
        const auto result = runOnTrackSync(
            trackId,
            [oscId, targetPaneId, outcome](TestTrack& track) {
                *outcome = moveOscillatorToPane(track, oscId, targetPaneId);
            },
            5000);

        if (respondIfTrackCallFailed(result, res, "No track available", "Timeout moving oscillator"))
            return;
        if (*outcome == MoveOutcome::OscillatorMissing)
        {
            res.set_content(errorResponse("Oscillator not found: " + idStr).dump(), "application/json");
            return;
        }
        if (*outcome == MoveOutcome::PaneMissing)
        {
            res.set_content(errorResponse("Target pane not found: " + paneIdStr).dump(), "application/json");
            return;
        }

        json data;
        data["id"] = idStr;
        data["paneId"] = paneIdStr;
        res.set_content(successResponse(data).dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleLayoutInfo(const httplib::Request& req, httplib::Response& res)
{
    const auto trackIdOpt = tryResolveTrackId(req, res);
    if (!trackIdOpt)
        return;
    const int trackId = *trackIdOpt;
    auto const data = std::make_shared<json>();
    const auto result = runOnTrackSync(trackId, [data](TestTrack& track) {
        auto const& layoutManager = track.getProcessor().getState().getLayoutManager();
        (*data)["columns"] = layoutManager.getColumnCount();
        (*data)["paneCount"] = static_cast<int>(layoutManager.getPaneCount());
    });

    if (respondIfTrackCallFailed(result, res, "No track available", "Timeout reading layout info"))
        return;
    res.set_content(successResponse(*data).dump(), "application/json");
}

void TestHttpServer::handleSetLayout(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        const auto trackIdOpt = tryResolveTrackId(req, res);
        if (!trackIdOpt)
            return;
        const int trackId = *trackIdOpt;
        auto const body = json::parse(req.body);
        int const columns = body.value("columns", 1);
        if (columns < 1 || columns > 3)
        {
            res.set_content(errorResponse("columns must be 1, 2, or 3").dump(), "application/json");
            return;
        }

        auto const layout = static_cast<ColumnLayout>(columns);
        auto const resolvedColumns = std::make_shared<int>(0);

        const auto result = runOnTrackSync(trackId, [layout, resolvedColumns](TestTrack& track) {
            track.getProcessor().getState().setColumnLayout(layout);
            if (auto* ed = dynamic_cast<MultiScoperPluginEditor*>(track.getEditor()))
                ed->refreshPanels();
            *resolvedColumns = track.getProcessor().getState().getLayoutManager().getColumnCount();
        });

        if (respondIfTrackCallFailed(result, res, "No track available", "Timeout setting layout"))
            return;

        json data;
        data["status"] = "ok";
        data["columns"] = *resolvedColumns;
        res.set_content(successResponse(data).dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

namespace
{

json buildAvailableArea(MultiScoperPluginEditor const* editor)
{
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    if (editor)
    {
        w = editor->getWidth();
        h = editor->getHeight();

        const auto& paneComps = editor->getPaneComponents();
        if (!paneComps.empty() && paneComps[0] != nullptr)
        {
            if (auto const* parent = paneComps[0]->getParentComponent())
            {
                x = parent->getX();
                y = parent->getY();
                w = parent->getWidth();
                h = parent->getHeight();
            }
        }
    }
    return {{"x", x}, {"y", y}, {"width", w}, {"height", h}};
}

json buildPaneBounds(const PaneId& paneId, MultiScoperPluginEditor const* editor)
{
    if (editor)
    {
        for (const auto& comp : editor->getPaneComponents())
        {
            if (comp && comp->getPaneId() == paneId)
                return {{"x", comp->getX()},
                        {"y", comp->getY()},
                        {"width", comp->getWidth()},
                        {"height", comp->getHeight()}};
        }
    }
    return {{"x", 0}, {"y", 0}, {"width", 0}, {"height", 0}};
}

} // namespace

void TestHttpServer::handlePaneLayout(const httplib::Request& req, httplib::Response& res)
{
    const auto trackIdOpt = tryResolveTrackId(req, res);
    if (!trackIdOpt)
        return;
    const int trackId = *trackIdOpt;

    auto const data = std::make_shared<json>();
    const auto result = runOnTrackSync(
        trackId,
        [data](TestTrack& track) {
            auto const& layoutManager = track.getProcessor().getState().getLayoutManager();
            auto const* editor = dynamic_cast<const MultiScoperPluginEditor*>(track.getEditor());
            (*data)["columns"] = layoutManager.getColumnCount();
            (*data)["availableArea"] = buildAvailableArea(editor);

            json panesJson = json::array();
            for (int i = 0; std::cmp_less(i, layoutManager.getPanes().size()); ++i)
            {
                const auto& pane = layoutManager.getPanes()[static_cast<size_t>(i)];
                panesJson.push_back({{"index", i},
                                     {"id", pane.getId().id.toStdString()},
                                     {"name", pane.getName().toStdString()},
                                     {"columnIndex", pane.getColumnIndex()},
                                     {"bounds", buildPaneBounds(pane.getId(), editor)}});
            }
            (*data)["panes"] = panesJson;
        },
        5000);

    if (respondIfTrackCallFailed(result, res, "No track available", "Timeout building pane layout"))
        return;

    res.set_content(successResponse(*data).dump(), "application/json");
}

void TestHttpServer::handlePaneMove(const httplib::Request& req, httplib::Response& res)
{
    try
    {
        const auto trackIdOpt = tryResolveTrackId(req, res);
        if (!trackIdOpt)
            return;
        const int trackId = *trackIdOpt;
        auto const body = json::parse(req.body);
        int const fromIndex = body.value("fromIndex", -1);
        int const toIndex = body.value("toIndex", -1);

        if (fromIndex < 0 || toIndex < 0)
        {
            res.set_content(errorResponse("fromIndex and toIndex required").dump(), "application/json");
            return;
        }

        enum class RangeErr
        {
            None,
            FromOutOfRange,
            ToOutOfRange
        };
        auto const rangeErr = std::make_shared<RangeErr>(RangeErr::None);

        const auto result = runOnTrackSync(
            trackId,
            [fromIndex, toIndex, rangeErr](TestTrack& track) {
                auto& layoutManager = track.getProcessor().getState().getLayoutManager();
                const auto& panes = layoutManager.getPanes();
                const int paneCount = static_cast<int>(panes.size());
                if (fromIndex >= paneCount)
                {
                    *rangeErr = RangeErr::FromOutOfRange;
                    return;
                }
                if (toIndex >= paneCount)
                {
                    *rangeErr = RangeErr::ToOutOfRange;
                    return;
                }
                const auto paneId = panes[static_cast<size_t>(fromIndex)].getId();
                layoutManager.movePane(paneId, toIndex);
            },
            5000);

        if (respondIfTrackCallFailed(result, res, "No track available", "Timeout moving pane"))
            return;
        if (*rangeErr == RangeErr::FromOutOfRange)
        {
            res.set_content(errorResponse("fromIndex out of range").dump(), "application/json");
            return;
        }
        if (*rangeErr == RangeErr::ToOutOfRange)
        {
            res.set_content(errorResponse("toIndex out of range").dump(), "application/json");
            return;
        }

        json data;
        data["status"] = "ok";
        res.set_content(successResponse(data).dump(), "application/json");
    }
    catch (const std::exception& e)
    {
        res.set_content(errorResponse(e.what()).dump(), "application/json");
    }
}

void TestHttpServer::handleStatePanes(const httplib::Request& req, httplib::Response& res)
{
    const auto trackIdOpt = tryResolveTrackId(req, res);
    if (!trackIdOpt)
        return;
    const int trackId = *trackIdOpt;
    auto const panes = std::make_shared<json>(json::array());

    (void) runOnTrackSync(trackId, [panes](TestTrack& track) {
        auto const& layoutManager = track.getProcessor().getState().getLayoutManager();
        for (const auto& pane : layoutManager.getPanes())
        {
            json paneJson;
            paneJson["id"] = pane.getId().id.toStdString();
            paneJson["name"] = pane.getName().toStdString();
            paneJson["column"] = pane.getColumnIndex();
            paneJson["order"] = pane.getOrderIndex();
            paneJson["collapsed"] = pane.isCollapsed();
            panes->push_back(paneJson);
        }
    });

    // NotFound or Timeout fall through to an empty array, preserving the
    // historical "best-effort" semantic this endpoint offered.
    res.set_content(successResponse(*panes).dump(), "application/json");
}

} // namespace multiscoper::test
