#include "GlobalNamespace/BeatmapCharacteristicSO.hpp"
#include "GlobalNamespace/BeatmapDifficultySerializedMethods.hpp"
#include "beatsaber-hook/shared/config/rapidjson-utils.hpp"
#include "bsml/shared/BSML-Lite.hpp"
#include "bsml/shared/BSML/MainThreadScheduler.hpp"
#include "main.hpp"
#include "metacore/shared/events.hpp"
#include "metacore/shared/internals.hpp"
#include "metacore/shared/pp.hpp"
#include "metacore/shared/songs.hpp"
#include "metacore/shared/stats.hpp"
#include "metacore/shared/ui.hpp"
#include "qounters++/shared/api.hpp"
#include "qounters++/shared/events.hpp"
#include "web-utils/shared/WebUtils.hpp"

using namespace QountersQounts;

namespace {
    DECLARE_JSON_STRUCT(Options) {
        VALUE_DEFAULT(std::string, PlayerId, "");
        VALUE_DEFAULT(bool, Label, true);
        VALUE_DEFAULT(int, Interval, 10);
        VALUE_DEFAULT(std::string, UpArrow, "▲");
        VALUE_DEFAULT(std::string, DownArrow, "▼");
    };

    std::string const API = "https://api.beatleader.com";
    std::string const UserAgent = MOD_ID " " VERSION;

    struct MapState {
        std::string key;  // serialized beatmap key of the loaded map
        bool ranked = false;
        bool loaded = false;
        MetaCore::PP::BLSongDiff diff;
        std::vector<std::pair<std::string, float>> scores;  // player id, pp
    } map;

    // player id from the options, and the BeatLeader main id it resolves to
    std::string requestedPlayer;
    std::string mainPlayer;

    int currentRank = 0;
    int lastBucket = -1;

    void Broadcast() {
        lastBucket = -1;
        MetaCore::Events::Broadcast(DataLoadedEvent());
    }

    void Get(std::string url, std::function<void(rapidjson::Document&)> onSuccess) {
        WebUtils::GetAsync<WebUtils::StringResponse>({url, UserAgent}, [url, onSuccess](WebUtils::StringResponse response) {
            if (!response.IsSuccessful() || !response.responseData) {
                logger.warn("request {} failed: {} {}", url, response.httpCode, response.curlStatus);
                return;
            }
            auto doc = std::make_shared<rapidjson::Document>();
            doc->Parse(response.responseData->c_str());
            if (doc->HasParseError()) {
                logger.warn("bad json from {}", url);
                return;
            }
            BSML::MainThreadScheduler::Schedule([doc, onSuccess]() { onSuccess(*doc); });
        });
    }

    void ResolvePlayer(std::string id) {
        requestedPlayer = id;
        mainPlayer = id;
        if (id.empty())
            return;
        Get(API + "/player/" + id + "?stats=false", [id](rapidjson::Document& doc) {
            if (requestedPlayer != id || !doc.IsObject() || !doc.HasMember("id") || !doc["id"].IsString())
                return;
            mainPlayer = doc["id"].GetString();
            Broadcast();
        });
    }

    void LoadScores(std::string key, std::string leaderboardId) {
        Get(API + "/leaderboard/" + leaderboardId + "/scoregraph", [key](rapidjson::Document& doc) {
            if (map.key != key || !doc.IsArray())
                return;
            map.scores.clear();
            for (auto& entry : doc.GetArray()) {
                if (!entry.IsObject() || !entry.HasMember("playerId") || !entry.HasMember("pp"))
                    continue;
                map.scores.emplace_back(entry["playerId"].GetString(), entry["pp"].GetFloat());
            }
            map.loaded = true;
            logger.info("loaded {} beatleader scores", map.scores.size());
            Broadcast();
        });
    }

    void LoadMap(GlobalNamespace::BeatmapKey beatmap) {
        std::string key = beatmap.SerializedName();
        if (key == map.key)
            return;
        map = {};
        map.key = key;
        Broadcast();

        MetaCore::PP::GetMapInfo(beatmap, [key, beatmap](std::optional<MetaCore::PP::BLSongDiff> diff, auto) {
            if (map.key != key || !diff || !MetaCore::PP::IsRanked(*diff))
                return;
            map.ranked = true;
            map.diff = *diff;
            std::string hash = MetaCore::Songs::GetHash(beatmap);
            std::string difficulty = GlobalNamespace::BeatmapDifficultySerializedMethods::SerializedName(beatmap.difficulty);
            auto characteristic = beatmap.beatmapCharacteristic;
            std::string mode = characteristic->serializedName;
            Get(API + "/leaderboard/" + hash + "/" + difficulty + "/" + mode, [key](rapidjson::Document& doc) {
                if (map.key == key && doc.IsObject() && doc.HasMember("id") && doc["id"].IsString())
                    LoadScores(key, doc["id"].GetString());
            });
        });
    }

    // rank on the leaderboard for a pp value, ignoring the player's own score
    int RankFor(float pp) {
        int rank = 1;
        for (auto& [player, otherPP] : map.scores) {
            if (player != mainPlayer && otherPP > pp)
                rank++;
        }
        return rank;
    }

    int BestRank() {
        if (mainPlayer.empty())
            return 0;
        for (auto& [player, pp] : map.scores) {
            if (player == mainPlayer)
                return RankFor(pp);
        }
        return 0;
    }

    void UpdateRank(int interval) {
        using namespace MetaCore::Stats;
        int events = GetNotesCut(BothSabers) + GetNotesBadCut(BothSabers) + GetNotesMissed(BothSabers);
        int bucket = events / std::max(interval, 1);
        if (bucket == lastBucket)
            return;
        lastBucket = bucket;
        int maxScore = GetMaxScore(BothSabers);
        float acc = maxScore > 0 ? GetScore(BothSabers) / (float) maxScore : 1;
        float pp = MetaCore::PP::Calculate(map.diff, acc, MetaCore::Internals::modifiers, GetHealth() <= 0);
        currentRank = RankFor(pp);
    }

    std::string Format(Options const& opts, int rank, int best) {
        std::string ret = opts.Label ? "BL #" : "#";
        ret += std::to_string(rank);
        if (best > 0 && rank < best)
            ret += " <color=#33ff33>" + opts.UpArrow + "</color>";
        else if (best > 0 && rank > best)
            ret += " <color=#ff3333>" + opts.DownArrow + "</color>";
        return ret;
    }

    std::string GetText(UnparsedJSON unparsed) {
        auto opts = unparsed.Parse<Options>();
        if (Qounters::API::InSettings())
            return Format(opts, 42, 50);

        if (opts.PlayerId != requestedPlayer)
            ResolvePlayer(opts.PlayerId);
        if (MetaCore::Internals::stateValid)
            LoadMap(MetaCore::Internals::beatmapKey);

        if (!map.ranked)
            return "";
        if (!map.loaded)
            return opts.Label ? "BL #..." : "#...";
        UpdateRank(opts.Interval);
        return Format(opts, currentRank, BestRank());
    }

    void UI(UnityEngine::GameObject* parent, UnparsedJSON unparsed) {
        static Options opts;
        opts = unparsed.Parse<Options>();

        auto id = BSML::Lite::CreateStringSetting(parent, "BeatLeader ID", opts.PlayerId, [](StringW val) {
            static int id = Qounters::API::GetActionId();
            opts.PlayerId = (std::string) val;
            Qounters::API::SetSourceOptions(id, opts);
        });
        MetaCore::UI::AddStringSettingOnClose(id, []() { Qounters::API::FinalizeAction(); });
        BSML::Lite::AddHoverHint(id, "Your BeatLeader player ID, used to compare against your best rank on the map");

        BSML::Lite::AddHoverHint(
            BSML::Lite::CreateToggle(parent, "Label", opts.Label, [](bool val) {
                static int id = Qounters::API::GetActionId();
                opts.Label = val;
                Qounters::API::SetSourceOptions(id, opts);
                Qounters::API::FinalizeAction();
            }),
            "Prefix the rank with \"BL\""
        );

        BSML::Lite::AddHoverHint(
            BSML::Lite::CreateIncrementSetting(parent, "Update Every", 0, 1, opts.Interval, 1, 100, [](float val) {
                static int id = Qounters::API::GetActionId();
                opts.Interval = val;
                Qounters::API::SetSourceOptions(id, opts);
                Qounters::API::FinalizeAction();
            }),
            "Recalculate the rank after this many hits, misses, or bad cuts"
        );

        auto up = BSML::Lite::CreateStringSetting(parent, "Up Arrow", opts.UpArrow, [](StringW val) {
            static int id = Qounters::API::GetActionId();
            opts.UpArrow = (std::string) val;
            Qounters::API::SetSourceOptions(id, opts);
        });
        MetaCore::UI::AddStringSettingOnClose(up, []() { Qounters::API::FinalizeAction(); });
        BSML::Lite::AddHoverHint(up, "Shown in green when you are above your best rank");

        auto down = BSML::Lite::CreateStringSetting(parent, "Down Arrow", opts.DownArrow, [](StringW val) {
            static int id = Qounters::API::GetActionId();
            opts.DownArrow = (std::string) val;
            Qounters::API::SetSourceOptions(id, opts);
        });
        MetaCore::UI::AddStringSettingOnClose(down, []() { Qounters::API::FinalizeAction(); });
        BSML::Lite::AddHoverHint(down, "Shown in red when you are below your best rank");
    }
}

ON_EVENT(MetaCore::Events::GameplaySceneStarted) {
    lastBucket = -1;
    LoadMap(MetaCore::Internals::beatmapKey);
}
ON_EVENT(MetaCore::Events::MapRestarted) {
    lastBucket = -1;
}

UnparsedJSON BLRank::DefaultOptions() {
    return Options();
}

void BLRank::Register() {
    using Qounters::Types::Sources;
    Qounters::Sources::RegisterText(Name, GetText, UI);
    for (int event : {MetaCore::Events::NoteCut, MetaCore::Events::NoteMissed, MetaCore::Events::MapStarted})
        Qounters::Events::RegisterToEvent(Sources::Text, Name, event);
    Qounters::Events::RegisterToEvent(Sources::Text, Name, MOD_ID, DataLoaded);
}
