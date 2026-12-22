#include "objectgraph.hpp"

#include "GlobalNamespace/BeatmapData.hpp"
#include "GlobalNamespace/BeatmapDataItem.hpp"
#include "GlobalNamespace/ColorType.hpp"
#include "GlobalNamespace/IReadonlyBeatmapData.hpp"
#include "GlobalNamespace/NoteData.hpp"
#include "GlobalNamespace/ObstacleData.hpp"
#include "System/Collections/Generic/LinkedListNode_1.hpp"
#include "System/Collections/Generic/LinkedList_1.hpp"
#include "UnityEngine/CanvasRenderer.hpp"
#include "UnityEngine/Color32.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Material.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/RectTransform.hpp"
#include <cmath>

#include "bsml/shared/BSML-Lite.hpp"
#include "bsml/shared/Helpers/getters.hpp"
#include "bsml/shared/Helpers/utilities.hpp"
#include "main.hpp"
#include "metacore/shared/events.hpp"
#include "metacore/shared/internals.hpp"
#include "metacore/shared/stats.hpp"
#include "qounters++/shared/api.hpp"

DEFINE_TYPE(QountersQounts, ObjectGraphGraphic);

using namespace QountersQounts;
using namespace GlobalNamespace;
using namespace UnityEngine;
using UnityEngine::UI::Graphic;
using UnityEngine::UI::VertexHelper;

namespace {
    using Options = GraphOptions;

    // stacked bottom to top in this order
    enum Series { Walls, Blue, Red, Bombs, SeriesCount };

    struct MapData {
        std::string key;
        std::array<std::vector<float>, SeriesCount> times;
        float length = 0;
    };

    MapData mapData;
    int dataVersion = 0;

    // made up data for the editor, where no map is loaded
    MapData const& SampleData() {
        static MapData const sample = []() {
            MapData ret;
            ret.length = 120;
            for (int i = 0; i < 480; i++) {
                float time = i / 4.f;
                float wave = std::sin(time / 9) + std::sin(time / 4);
                if (wave > -0.8 || i % 4 == 0)
                    ret.times[i % 2 ? Blue : Red].push_back(time);
                if (wave > 0.6)
                    ret.times[i % 3 ? Red : Blue].push_back(time);
                if (wave < -0.4 && i % 3 == 0)
                    ret.times[Walls].push_back(time);
                if (std::cos(time / 11) > 0.8 && i % 3 == 0)
                    ret.times[Bombs].push_back(time);
            }
            return ret;
        }();
        return sample;
    }

    MapData const& CurrentData() {
        return Qounters::API::InSettings() ? SampleData() : mapData;
    }

    void Load(std::string const& key, IReadonlyBeatmapData* readonly) {
        // set first, so a map that can't be read is not retried 4 times per second
        mapData = {};
        mapData.key = key;
        dataVersion++;

        auto beatmap = il2cpp_utils::try_cast<BeatmapData>(readonly).value_or(nullptr);
        auto items = beatmap ? beatmap->allBeatmapDataItems : nullptr;
        if (!items) {
            logger.warn("no readable objects in map {}", key);
            return;
        }
        // plain field reads only: the generic enumerator and list methods are not guaranteed to exist for every type
        auto node = items->head;
        for (int i = 0; i < items->count && node; i++, node = node->next) {
            auto item = node->item;
            if (!item)
                continue;
            if (auto note = il2cpp_utils::try_cast<NoteData>(item).value_or(nullptr)) {
                mapData.length = std::max(mapData.length, note->time);
                if (note->gameplayType == NoteData::GameplayType::Bomb)
                    mapData.times[Bombs].push_back(note->time);
                else if (MetaCore::Stats::ShouldCountNote(note))
                    mapData.times[note->colorType == ColorType::ColorA ? Red : Blue].push_back(note->time);
            } else if (auto wall = il2cpp_utils::try_cast<ObstacleData>(item).value_or(nullptr)) {
                mapData.length = std::max(mapData.length, wall->time);
                mapData.times[Walls].push_back(wall->time);
            }
        }
        logger.info(
            "graph loaded: {} walls, {} blue, {} red, {} bombs",
            mapData.times[Walls].size(),
            mapData.times[Blue].size(),
            mapData.times[Red].size(),
            mapData.times[Bombs].size()
        );
    }

    void LoadCurrent() {
        using namespace MetaCore;
        if (Qounters::API::InSettings() || !Internals::referencesValid || !Internals::beatmapKey.IsValid())
            return;
        std::string key = Internals::beatmapKey.SerializedName();
        auto controller = Internals::beatmapCallbacksController;
        if (key == mapData.key || !controller || !controller->_beatmapData)
            return;
        Guard("loading graph data", [&]() { Load(key, controller->_beatmapData); });
    }

    // per-bin counts, box blurred `passes` times
    std::vector<float> Bin(std::vector<float> const& times, float length, int bins, int passes) {
        std::vector<float> counts(bins, 0);
        if (length <= 0)
            return counts;
        for (float time : times)
            counts[std::clamp((int) (time / length * bins), 0, bins - 1)]++;
        for (int pass = 0; pass < passes; pass++) {
            auto prev = counts;
            for (int i = 0; i < bins; i++)
                counts[i] = (prev[std::max(i - 1, 0)] + prev[i] + prev[std::min(i + 1, bins - 1)]) / 3;
        }
        return counts;
    }

    float CatmullRom(std::vector<float> const& v, float x) {
        int i = std::clamp((int) x, 0, (int) v.size() - 1);
        float t = x - i;
        auto at = [&v](int j) { return v[std::clamp(j, 0, (int) v.size() - 1)]; };
        float p0 = at(i - 1), p1 = at(i), p2 = at(i + 1), p3 = at(i + 2);
        float ret = 0.5f * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (3 * p1 - p0 - 3 * p2 + p3) * t * t * t);
        return std::max(ret, 0.f);
    }

    void AddQuad(VertexHelper* vh, Vector2 a, Vector2 b, Vector2 c, Vector2 d, Color32 color) {
        int start = vh->currentVertCount;
        for (auto& p : {a, b, c, d})
            vh->AddVert({p.x, p.y, 0}, color, {0, 0, 0, 0});
        vh->AddTriangle(start, start + 1, start + 2);
        vh->AddTriangle(start, start + 2, start + 3);
    }

}

void ObjectGraphGraphic::MoveBar() {
    if (!bar)
        return;
    float length = CurrentData().length;
    bool show = options.ShowPosition && length > 0;
    if (bar->enabled != show)
        bar->enabled = show;
    if (!show)
        return;
    // the editor has no song, so the bar stands still there
    float progress = Qounters::API::InSettings() ? 0.4f : std::clamp(MetaCore::Stats::GetSongTime() / length, 0.f, 1.f);
    float x = options.Width * (progress - 0.5f);
    // most frames move it by less than can be seen
    if (std::abs(bar->rectTransform->anchoredPosition.x - x) > 0.02f)
        bar->rectTransform->anchoredPosition = {x, 0};
}

void ObjectGraphGraphic::Update() {
    MoveBar();
    if (drawnVersion == dataVersion)
        return;
    drawnVersion = dataVersion;
    SetVerticesDirty();
}

void ObjectGraphGraphic::OnPopulateMesh(VertexHelper* vh) {
    vh->Clear();
    auto& data = CurrentData();
    auto& opts = options;
    if (data.length <= 0)
        return;
    auto rect = GetPixelAdjustedRect();

    int bins = std::clamp(opts.Bins, 2, 300);
    std::array<std::vector<float>, SeriesCount> counts;
    for (int s = 0; s < SeriesCount; s++)
        counts[s] = Bin(data.times[s], data.length, bins, opts.Smoothing);

    // sample smoothed curves and stack them
    int const steps = bins * 4;
    std::array<std::vector<float>, SeriesCount> stacked;
    float max = 0;
    for (int s = 0; s < SeriesCount; s++) {
        stacked[s].resize(steps + 1);
        for (int i = 0; i <= steps; i++) {
            float value = CatmullRom(counts[s], i / (float) steps * (bins - 1));
            stacked[s][i] = value + (s > 0 ? stacked[s - 1][i] : 0);
            max = std::max(max, stacked[s][i]);
        }
    }
    if (max <= 0)
        max = 1;

    std::array<ConfigUtils::Color, SeriesCount> colors = {opts.WallColor, opts.BlueColor, opts.RedColor, opts.BombColor};
    auto tint = color;
    auto point = [&](int i, float value) {
        return Vector2(rect.m_XMin + rect.m_Width * i / steps, rect.m_YMin + rect.m_Height * value / max);
    };
    float half = opts.LineWidth / 2;

    for (int s = 0; s < SeriesCount; s++) {
        Color base = colors[s];
        Color32 line = Color32::op_Implicit___UnityEngine__Color32(Color(base.r * tint.r, base.g * tint.g, base.b * tint.b, base.a * tint.a));
        Color32 fill = Color32::op_Implicit___UnityEngine__Color32(Color(base.r * tint.r, base.g * tint.g, base.b * tint.b, base.a * tint.a * 0.6f));
        for (int i = 0; i < steps; i++) {
            auto top0 = point(i, stacked[s][i]);
            auto top1 = point(i + 1, stacked[s][i + 1]);
            if (opts.Filled) {
                auto bottom0 = point(i, s > 0 ? stacked[s - 1][i] : 0);
                auto bottom1 = point(i + 1, s > 0 ? stacked[s - 1][i + 1] : 0);
                AddQuad(vh, bottom0, top0, top1, bottom1, fill);
            }
            if (half > 0)
                AddQuad(vh, {top0.x, top0.y - half}, {top0.x, top0.y + half}, {top1.x, top1.y + half}, {top1.x, top1.y - half}, line);
        }
    }
}

namespace {
    void Update(Graphic* graphic, UnparsedJSON unparsed) {
        auto graph = il2cpp_utils::try_cast<ObjectGraphGraphic>(graphic).value_or(nullptr);
        if (!graph)
            return;
        graph->options = ParseOptions<Options>(unparsed);
        graph->rectTransform->sizeDelta = {graph->options.Width, graph->options.Height};
        graph->SetVerticesDirty();
        if (graph->bar) {
            graph->bar->rectTransform->sizeDelta = {0.6f, graph->options.Height + 2};
            graph->bar->color = graph->options.PositionColor;
            graph->MoveBar();
        }
    }

    Graphic* Create(GameObject* parent, UnparsedJSON unparsed) {
        auto object = GameObject::New_ctor("QountersQountsObjectGraph");
        object->AddComponent<RectTransform*>();
        object->AddComponent<CanvasRenderer*>();
        auto graph = object->AddComponent<ObjectGraphGraphic*>();
        graph->transform->SetParent(parent->transform, false);
        // the default UI material breaks the game's bloom
        if (auto material = BSML::Helpers::GetUINoGlowMat())
            graph->material = material;
        graph->raycastTarget = false;
        graph->bar = BSML::Lite::CreateImage(graph->transform, BSML::Utilities::ImageResources::GetWhitePixel(), {0, 0}, {0.6f, 20});
        graph->bar->raycastTarget = false;
        Update(graph, unparsed);
        return graph;
    }

    void ColorPicker(GameObject* parent, std::string name, ConfigUtils::Color Options::* field);

    Options uiOpts;

    void OptionsUI(GameObject* parent, UnparsedJSON unparsed) {
        uiOpts = ParseOptions<Options>(unparsed);

        auto increment = [parent](std::string name, int decimals, float step, float value, float min, float max, auto setter, std::string hint) {
            BSML::Lite::AddHoverHint(BSML::Lite::CreateIncrementSetting(parent, name, decimals, step, value, min, max, setter), hint);
        };
        increment("Width", 0, 5, uiOpts.Width, 5, 200, [](float val) {
            static int id = Qounters::API::GetActionId();
            uiOpts.Width = val;
            Qounters::API::SetSourceOptions(id, uiOpts);
            Qounters::API::FinalizeAction();
        }, "Width of the graph");
        increment("Height", 0, 5, uiOpts.Height, 5, 200, [](float val) {
            static int id = Qounters::API::GetActionId();
            uiOpts.Height = val;
            Qounters::API::SetSourceOptions(id, uiOpts);
            Qounters::API::FinalizeAction();
        }, "Height of the graph");
        increment("Time Buckets", 0, 10, uiOpts.Bins, 10, 300, [](float val) {
            static int id = Qounters::API::GetActionId();
            uiOpts.Bins = val;
            Qounters::API::SetSourceOptions(id, uiOpts);
            Qounters::API::FinalizeAction();
        }, "How many time slices the map is split into");
        increment("Smoothing", 0, 1, uiOpts.Smoothing, 0, 20, [](float val) {
            static int id = Qounters::API::GetActionId();
            uiOpts.Smoothing = val;
            Qounters::API::SetSourceOptions(id, uiOpts);
            Qounters::API::FinalizeAction();
        }, "Number of smoothing passes over the counts");
        increment("Line Width", 1, 0.2, uiOpts.LineWidth, 0, 5, [](float val) {
            static int id = Qounters::API::GetActionId();
            uiOpts.LineWidth = val;
            Qounters::API::SetSourceOptions(id, uiOpts);
            Qounters::API::FinalizeAction();
        }, "Thickness of the line on top of each layer");
        BSML::Lite::AddHoverHint(
            BSML::Lite::CreateToggle(parent, "Filled", uiOpts.Filled, [](bool val) {
                static int id = Qounters::API::GetActionId();
                uiOpts.Filled = val;
                Qounters::API::SetSourceOptions(id, uiOpts);
                Qounters::API::FinalizeAction();
            }),
            "Fill the area under each layer"
        );

        BSML::Lite::AddHoverHint(
            BSML::Lite::CreateToggle(parent, "Song Position", uiOpts.ShowPosition, [](bool val) {
                static int id = Qounters::API::GetActionId();
                uiOpts.ShowPosition = val;
                Qounters::API::SetSourceOptions(id, uiOpts);
                Qounters::API::FinalizeAction();
            }),
            "Show a bar at the current position in the song"
        );

        ColorPicker(parent, "Song Position", &Options::PositionColor);
        ColorPicker(parent, "Walls", &Options::WallColor);
        ColorPicker(parent, "Blue Notes", &Options::BlueColor);
        ColorPicker(parent, "Red Notes", &Options::RedColor);
        ColorPicker(parent, "Bombs", &Options::BombColor);
    }

    void ColorPicker(GameObject* parent, std::string name, ConfigUtils::Color Options::* field) {
        static std::map<std::string, int> ids;
        Qounters::API::CreateColorPicker(
            parent,
            name,
            uiOpts.*field,
            [name, field](Color val) {
                if (!ids.contains(name))
                    ids[name] = Qounters::API::GetActionId();
                uiOpts.*field = val;
                Qounters::API::SetSourceOptions(ids[name], uiOpts);
            },
            [name]() {
                ids.erase(name);
                Qounters::API::FinalizeAction();
            }
        );
    }
}

ON_EVENT(MetaCore::Events::GameplaySceneStarted) {
    LoadCurrent();
}
ON_EVENT(MetaCore::Events::MapStarted) {
    LoadCurrent();
}
// the graph may be created before the map's data is available, so keep checking until it is
ON_EVENT(MetaCore::Events::SlowUpdate) {
    LoadCurrent();
}

UnparsedJSON ObjectGraph::DefaultOptions() {
    return Options();
}

void ObjectGraph::Register() {
    Qounters::API::RegisterPremade(ModName, Name, Create, OptionsUI, Update);
}
