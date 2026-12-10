#include "objectgraph.hpp"

#include "GlobalNamespace/BeatmapData.hpp"
#include "GlobalNamespace/BeatmapDataItem.hpp"
#include "GlobalNamespace/BeatmapDataSortedListForTypeAndIds_1.hpp"
#include "GlobalNamespace/ColorType.hpp"
#include "GlobalNamespace/IReadonlyBeatmapData.hpp"
#include "GlobalNamespace/ISortedList_1.hpp"
#include "GlobalNamespace/NoteData.hpp"
#include "GlobalNamespace/ObstacleData.hpp"
#include "System/Collections/Generic/LinkedList_1.hpp"
#include "UnityEngine/Color32.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Material.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/Resources.hpp"
#include "UnityEngine/RectTransform.hpp"
#include "bsml/shared/BSML-Lite.hpp"
#include "bsml/shared/Helpers/utilities.hpp"
#include "main.hpp"
#include "metacore/shared/events.hpp"
#include "metacore/shared/internals.hpp"
#include "metacore/shared/songs.hpp"
#include "metacore/shared/stats.hpp"
#include "qounters++/shared/api.hpp"

DEFINE_TYPE(QountersQounts, ObjectGraphGraphic);

using namespace QountersQounts;
using namespace GlobalNamespace;
using namespace UnityEngine;
using UnityEngine::UI::Graphic;
using UnityEngine::UI::VertexHelper;

namespace {
    DECLARE_JSON_STRUCT(Options) {
        VALUE_DEFAULT(float, Width, 60);
        VALUE_DEFAULT(float, Height, 20);
        VALUE_DEFAULT(int, Bins, 60);
        VALUE_DEFAULT(int, Smoothing, 2);
        VALUE_DEFAULT(bool, Filled, true);
        VALUE_DEFAULT(float, LineWidth, 0.6);
        VALUE_DEFAULT(ConfigUtils::Color, WallColor, ConfigUtils::Color(0.8, 0.8, 0.8, 1));
        VALUE_DEFAULT(ConfigUtils::Color, BlueColor, ConfigUtils::Color(0.2, 0.45, 1, 1));
        VALUE_DEFAULT(ConfigUtils::Color, RedColor, ConfigUtils::Color(1, 0.25, 0.25, 1));
        VALUE_DEFAULT(ConfigUtils::Color, BombColor, ConfigUtils::Color(0, 0, 0, 1));
    };

    // stacked bottom to top in this order
    enum Series { Walls, Blue, Red, Bombs, SeriesCount };

    struct MapData {
        std::string key;
        std::array<std::vector<float>, SeriesCount> times;
        float length = 0;
    } data;

    // keyed by instance id, never by pointer: preview objects are destroyed and garbage collected under us
    std::map<int, Options> instances;
    bool graphCreated = false;
    std::string pendingKey;

    void RefreshAll() {
        std::set<int> live;
        for (auto graph : Resources::FindObjectsOfTypeAll<ObjectGraphGraphic*>()) {
            if (!graph || !graph->m_CachedPtr.m_value)
                continue;
            live.insert(graph->GetInstanceID());
            graph->SetVerticesDirty();
        }
        std::erase_if(instances, [&live](auto& pair) { return !live.contains(pair.first); });
    }

    template <class T>
    System::Collections::Generic::LinkedList_1<BeatmapDataItem*>* GetItems(BeatmapData* beatmap) {
        auto list = beatmap->_beatmapDataItemsPerTypeAndId->GetList(csTypeOf(T), 0);
        return list ? list->items : nullptr;
    }

    void Load(std::string key, IReadonlyBeatmapData* readonly) {
        auto beatmap = il2cpp_utils::try_cast<BeatmapData>(readonly).value_or(nullptr);
        if (!beatmap)
            return;
        data = {};
        data.key = key;

        if (auto noteList = GetItems<NoteData*>(beatmap)) {
            auto notes = noteList->GetEnumerator();
            while (notes.MoveNext()) {
                auto note = (NoteData*) notes.Current;
                data.length = std::max(data.length, note->time);
                if (note->gameplayType == NoteData::GameplayType::Bomb)
                    data.times[Bombs].push_back(note->time);
                else if (MetaCore::Stats::ShouldCountNote(note))
                    data.times[note->colorType == ColorType::ColorA ? Red : Blue].push_back(note->time);
            }
        }
        if (auto wallList = GetItems<ObstacleData*>(beatmap)) {
            auto walls = wallList->GetEnumerator();
            while (walls.MoveNext()) {
                auto wall = (ObstacleData*) walls.Current;
                data.length = std::max(data.length, wall->time);
                data.times[Walls].push_back(wall->time);
            }
        }
        RefreshAll();
    }

    // the key of the map whose data should currently be shown, empty if none is available yet
    std::string CurrentKey() {
        if (Qounters::API::InSettings()) {
            auto key = MetaCore::Songs::GetSelectedKey();
            return key.IsValid() ? std::string(key.SerializedName()) : "";
        }
        if (MetaCore::Internals::referencesValid && MetaCore::Internals::beatmapKey.IsValid())
            return MetaCore::Internals::beatmapKey.SerializedName();
        return "";
    }

    void LoadCurrent() {
        if (!graphCreated)
            return;
        auto key = CurrentKey();
        if (key.empty() || key == data.key)
            return;
        if (Qounters::API::InSettings()) {
            auto selected = MetaCore::Songs::GetSelectedKey();
            // one request per map, and only for maps the game can actually find
            if (key == pendingKey || !MetaCore::Songs::FindLevel(selected))
                return;
            pendingKey = key;
            MetaCore::Songs::GetBeatmapData(selected, [key](IReadonlyBeatmapData* beatmap) {
                if (pendingKey == key)
                    pendingKey.clear();
                if (beatmap && CurrentKey() == key)
                    Load(key, beatmap);
            });
            return;
        }
        auto controller = MetaCore::Internals::beatmapCallbacksController;
        if (controller && controller->_beatmapData)
            Load(key, controller->_beatmapData);
    }

    // the shared UI material the game's own images use, since the default UI material breaks the HUD's bloom
    UnityW<Material> uiMaterial;

    Material* GetMaterial(GameObject* parent) {
        if (!uiMaterial) {
            auto image = BSML::Lite::CreateImage(parent, BSML::Utilities::ImageResources::GetWhitePixel());
            uiMaterial = image->material;
            Object::Destroy(image->gameObject);
        }
        return uiMaterial;
    }

    // per-bin counts, box blurred `passes` times
    std::vector<float> Bin(std::vector<float> const& times, int bins, int passes) {
        std::vector<float> counts(bins, 0);
        if (data.length <= 0)
            return counts;
        for (float time : times)
            counts[std::clamp((int) (time / data.length * bins), 0, bins - 1)]++;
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

    Graphic* Create(GameObject* parent, UnparsedJSON unparsed);
    void Update(Graphic* graphic, UnparsedJSON unparsed);
}

void ObjectGraphGraphic::OnPopulateMesh(VertexHelper* vh) {
    vh->Clear();
    auto found = instances.find(GetInstanceID());
    if (found == instances.end() || data.length <= 0)
        return;
    auto& opts = found->second;
    auto rect = GetPixelAdjustedRect();

    int bins = std::max(opts.Bins, 2);
    std::array<std::vector<float>, SeriesCount> counts;
    for (int s = 0; s < SeriesCount; s++)
        counts[s] = Bin(data.times[s], bins, opts.Smoothing);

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
    Graphic* Create(GameObject* parent, UnparsedJSON unparsed) {
        graphCreated = true;
        auto object = GameObject::New_ctor("QountersQountsObjectGraph");
        object->transform->SetParent(parent->transform, false);
        auto graph = object->AddComponent<ObjectGraphGraphic*>();
        graph->material = GetMaterial(object);
        graph->raycastTarget = false;
        Update(graph, unparsed);
        LoadCurrent();
        return graph;
    }

    void Update(Graphic* graphic, UnparsedJSON unparsed) {
        auto graph = (ObjectGraphGraphic*) graphic;
        auto opts = unparsed.Parse<Options>();
        instances[graph->GetInstanceID()] = opts;
        graph->rectTransform->sizeDelta = {opts.Width, opts.Height};
        graph->SetVerticesDirty();
    }

    void ColorPicker(GameObject* parent, std::string name, ConfigUtils::Color Options::* field);

    Options uiOpts;

    void OptionsUI(GameObject* parent, UnparsedJSON unparsed) {
        uiOpts = unparsed.Parse<Options>();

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
ON_EVENT(MetaCore::Events::MapSelected) {
    LoadCurrent();
}

void ObjectGraph::Register() {
    Qounters::API::RegisterPremade(ModName, Name, Create, OptionsUI, Update);
}
