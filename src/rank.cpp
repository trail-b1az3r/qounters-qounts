#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <sstream>

#include "GlobalNamespace/BeatmapCharacteristicSO.hpp"
#include "GlobalNamespace/BeatmapDifficultySerializedMethods.hpp"
#include "GlobalNamespace/GameplayModifiers.hpp"
#include "beatsaber-hook/shared/config/rapidjson-utils.hpp"
#include "bsml/shared/BSML-Lite.hpp"
#include "bsml/shared/BSML/MainThreadScheduler.hpp"
#include "main.hpp"
#include "metacore/shared/events.hpp"
#include "metacore/shared/internals.hpp"
#include "metacore/shared/songs.hpp"
#include "metacore/shared/stats.hpp"
#include "metacore/shared/ui.hpp"
#include "qounters++/shared/api.hpp"
#include "qounters++/shared/events.hpp"
#include "rankmath.hpp"
#include "web-utils/shared/WebUtils.hpp"

using namespace QountersQounts;

// everything here runs on the main thread, except the json parsing in Get
namespace {
    enum Leaderboard { ScoreSaber, BeatLeader };

    DECLARE_JSON_STRUCT(Options) {
        VALUE_DEFAULT(std::string, PlayerId, "");
        VALUE_DEFAULT(bool, Label, true);
        VALUE_DEFAULT(bool, ShowBest, true);
        VALUE_DEFAULT(int, Interval, 10);
        VALUE_DEFAULT(std::string, UpArrow, "▲");
        VALUE_DEFAULT(std::string, DownArrow, "▼");
    };

    std::string const BLAPI = "https://api.beatleader.com";
    std::string const SSAPI = "https://scoresaber.com/api/leaderboard/by-hash/";
    std::string const UserAgent = MOD_ID " " VERSION;

    enum class Status { Loading, Unranked, Ranked, Failed };

    struct BLState {
        Status status = Status::Loading;
        RankMath::Board board;
    } bl;

    struct SSState {
        Status status = Status::Loading;
        RankMath::Pages pages;
        std::string url;
        bool requesting = false;
        int errors = 0;
        // last known results, shown while a new search is running
        std::optional<RankMath::Rank> live, best;
    } ss;

    // the map both states belong to. the generation makes responses for an older map get ignored
    std::string mapKey;
    int generation = 0;

    std::string requestedPlayer;
    std::string mainPlayer;

    void Broadcast() {
        MetaCore::Events::Broadcast(DataLoadedEvent());
    }

    // calls back on the main thread, with null if the request failed
    void Get(std::string url, std::function<void(rapidjson::Document*, int)> callback) {
        WebUtils::GetAsync<WebUtils::StringResponse>({url, UserAgent}, [url, callback](WebUtils::StringResponse response) {
            auto doc = std::make_shared<rapidjson::Document>();
            bool ok = response.IsSuccessful() && response.responseData;
            if (ok) {
                doc->Parse(response.responseData->c_str());
                ok = !doc->HasParseError();
            }
            int code = response.httpCode;
            if (!ok)
                logger.warn("request {} failed: {}", url, code);
            BSML::MainThreadScheduler::Schedule([doc, ok, code, callback]() {
                Guard("handling a response", [&]() { callback(ok ? doc.get() : nullptr, code); });
            });
        });
    }

    double Number(rapidjson::Value const& object, char const* name) {
        auto member = object.FindMember(name);
        return member != object.MemberEnd() && member->value.IsNumber() ? member->value.GetDouble() : 0;
    }

    std::string String(rapidjson::Value const& object, char const* name) {
        auto member = object.FindMember(name);
        return member != object.MemberEnd() && member->value.IsString() ? member->value.GetString() : "";
    }

    void ResolvePlayer(std::string id) {
        requestedPlayer = id;
        mainPlayer = id;
        if (id.empty())
            return;
        // accounts can be linked, and scores only have the main id
        Get(BLAPI + "/player/" + id + "?stats=false", [id](rapidjson::Document* doc, int) {
            if (requestedPlayer != id || !doc || !doc->IsObject())
                return;
            if (auto main = String(*doc, "id"); !main.empty())
                mainPlayer = main;
            Broadcast();
        });
    }

    void LoadBeatLeader(std::string path) {
        int current = generation;
        auto finish = [current](Status status) {
            bl.status = status;
            Broadcast();
        };
        Get(BLAPI + "/leaderboard/" + path, [current, finish](rapidjson::Document* doc, int code) {
            if (generation != current)
                return;
            if (!doc || !doc->IsObject())
                return finish(code == 404 ? Status::Unranked : Status::Failed);
            auto id = String(*doc, "id");
            auto difficulty = doc->FindMember("difficulty");
            constexpr int RankedStatus = 3;
            if (id.empty() || difficulty == doc->MemberEnd() || !difficulty->value.IsObject() ||
                Number(difficulty->value, "status") != RankedStatus)
                return finish(Status::Unranked);
            Get(BLAPI + "/leaderboard/" + id + "/scoregraph", [current, finish](rapidjson::Document* doc, int) {
                if (generation != current)
                    return;
                if (!doc || !doc->IsArray())
                    return finish(Status::Failed);
                std::vector<RankMath::Entry> entries;
                entries.reserve(doc->Size());
                for (auto& entry : doc->GetArray()) {
                    if (!entry.IsObject())
                        continue;
                    entries.push_back(
                        {String(entry, "playerId"),
                         (float) Number(entry, "accuracy") / 100,
                         (float) Number(entry, "pp"),
                         (int) Number(entry, "rank"),
                         RankMath::PPModifiers(String(entry, "modifiers"))}
                    );
                }
                logger.info("loaded {} beatleader scores", entries.size());
                bl.board = RankMath::Board(std::move(entries));
                finish(Status::Ranked);
            });
        });
    }

    void LoadScoreSaber(std::string hash, int difficulty, std::string mode) {
        int current = generation;
        std::string query = "?difficulty=" + std::to_string(difficulty) + "&gameMode=Solo" + mode;
        ss.url = SSAPI + hash + "/scores" + query + "&page=";
        Get(SSAPI + hash + "/info" + query, [current](rapidjson::Document* doc, int code) {
            if (generation != current)
                return;
            if (!doc || !doc->IsObject())
                ss.status = code == 404 ? Status::Unranked : Status::Failed;
            else {
                auto ranked = doc->FindMember("ranked");
                ss.status = ranked != doc->MemberEnd() && ranked->value.IsTrue() ? Status::Ranked : Status::Unranked;
                ss.pages.total = Number(*doc, "plays");
            }
            Broadcast();
        });
    }

    void RequestPage(int page) {
        if (ss.requesting || ss.errors >= 3)
            return;
        ss.requesting = true;
        int current = generation;
        Get(ss.url + std::to_string(page), [current, page](rapidjson::Document* doc, int) {
            if (generation != current)
                return;
            ss.requesting = false;
            auto scores = doc && doc->IsObject() ? doc->FindMember("scores") : rapidjson::Value::MemberIterator();
            if (!doc || !doc->IsObject() || scores == doc->MemberEnd() || !scores->value.IsArray())
                ss.errors++;
            else {
                std::vector<int> values;
                for (auto& score : scores->value.GetArray())
                    values.push_back(score.IsObject() ? Number(score, "modifiedScore") : 0);
                if (auto meta = doc->FindMember("metadata"); meta != doc->MemberEnd() && meta->value.IsObject())
                    ss.pages.total = Number(meta->value, "total");
                ss.pages.Add(page, std::move(values));
            }
            Broadcast();
        });
    }

    void LoadMap(bool refresh) {
        if (!MetaCore::Internals::beatmapKey.IsValid())
            return;
        auto beatmap = MetaCore::Internals::beatmapKey;
        std::string key = beatmap.SerializedName();
        if (key == mapKey && !refresh)
            return;
        mapKey = key;
        generation++;
        bl = {};
        ss = {};
        std::string hash = MetaCore::Songs::GetHash(beatmap);
        if (hash.empty()) {
            bl.status = ss.status = Status::Unranked;
            return;
        }
        std::string difficulty = GlobalNamespace::BeatmapDifficultySerializedMethods::SerializedName(beatmap.difficulty);
        std::string mode = beatmap.beatmapCharacteristic->serializedName;
        LoadBeatLeader(hash + "/" + difficulty + "/" + mode);
        // 1, 3, 5, 7, 9 from easy to expert+
        LoadScoreSaber(hash, (int) beatmap.difficulty * 2 + 1, mode);
    }

    std::set<std::string> CurrentModifiers() {
        using namespace GlobalNamespace;
        std::set<std::string> ret;
        auto mods = MetaCore::Internals::modifiers;
        if (!mods)
            return ret;
        if (mods->songSpeed == GameplayModifiers::SongSpeed::Slower)
            ret.insert("SS");
        if (mods->songSpeed == GameplayModifiers::SongSpeed::Faster)
            ret.insert("FS");
        if (mods->songSpeed == GameplayModifiers::SongSpeed::SuperFast)
            ret.insert("SF");
        if (mods->ghostNotes)
            ret.insert("GN");
        if (mods->smallCubes)
            ret.insert("SC");
        if (mods->strictAngles)
            ret.insert("SA");
        if (mods->noArrows)
            ret.insert("NA");
        if (mods->noBombs)
            ret.insert("NB");
        if (mods->enabledObstacleType == GameplayModifiers::EnabledObstacleType::NoObstacles)
            ret.insert("NO");
        return ret;
    }

    struct Ranks {
        std::optional<RankMath::Rank> live, best;
    };

    // accuracy so far, only changing once every interval of note events. empty before the first one
    std::optional<float> SteppedAccuracy(int interval) {
        using namespace MetaCore::Stats;
        static std::map<int, std::pair<int, float>> steps;
        interval = std::max(interval, 1);
        int bucket = (GetNotesCut(BothSabers) + GetNotesBadCut(BothSabers) + GetNotesMissed(BothSabers)) / interval;
        int maxScore = GetMaxScore(BothSabers);
        if (bucket == 0 || maxScore <= 0) {
            steps.erase(interval);
            return std::nullopt;
        }
        auto [step, added] = steps.try_emplace(interval, -1, 0);
        if (step->second.first != bucket)
            step->second = {bucket, GetScore(BothSabers) / (float) maxScore};
        return step->second.second;
    }

    Ranks BeatLeaderRanks(std::optional<float> acc) {
        using namespace MetaCore::Stats;
        Ranks ret;
        auto own = bl.board.Find(mainPlayer);
        int songMax = GetSongMaxScore(), bestScore = GetBestScore();
        if (!own && songMax > 0 && bestScore > 0)
            own = bl.board.FindScore(bestScore, songMax);
        if (own)
            ret.best = {own->rank, true};
        else if (songMax > 0 && bestScore > 0)
            ret.best = {bl.board.RankOf(bl.board.PP(bestScore / (float) songMax, {}).pp, nullptr), false};
        if (acc) {
            // a failed no fail run is worth nothing
            auto pp = GetHealth() <= 0 ? RankMath::PPResult{0, true} : bl.board.PP(*acc, CurrentModifiers());
            ret.live = {bl.board.RankOf(pp.pp, own), pp.exact};
        }
        return ret;
    }

    Ranks ScoreSaberRanks(std::optional<float> acc) {
        using namespace MetaCore::Stats;
        int bestScore = GetBestScore();
        auto search = [](int score, std::optional<RankMath::Rank>& last) {
            auto result = ss.pages.Search(score);
            if (result.request)
                RequestPage(*result.request);
            else
                last = result.rank;
        };
        if (bestScore > 0 && !ss.best)
            search(bestScore, ss.best);
        if (!acc)
            return {std::nullopt, ss.best};
        // positive modifiers give nothing on scoresaber
        int score = *acc * GetSongMaxScore() * GetModifierMultiplier(false, true);
        if (bestScore <= 0 || ss.best)
            search(score, ss.live);
        auto live = ss.live;
        if (live) {
            // your own score is replaced by a better one, so it doesn't count as someone above you
            if (ss.best && ss.best->exact && live->rank > ss.best->rank)
                live->rank--;
            live->exact = true;
        }
        return {live, ss.best};
    }

    std::string Format(Options const& opts, Leaderboard leaderboard, Ranks const& ranks) {
        std::string ret = opts.Label ? (leaderboard == BeatLeader ? "BL " : "SS ") : "";
        auto number = [](RankMath::Rank const& rank) { return (rank.exact ? "#" : "~#") + std::to_string(rank.rank); };
        ret += ranks.live ? number(*ranks.live) : "#-";
        if (ranks.live && ranks.best) {
            if (ranks.live->rank < ranks.best->rank)
                ret += " <color=#33ff33>" + opts.UpArrow + "</color>";
            else if (ranks.live->rank > ranks.best->rank)
                ret += " <color=#ff3333>" + opts.DownArrow + "</color>";
        }
        if (opts.ShowBest && ranks.best)
            ret += " <size=70%>(best " + number(*ranks.best) + ")</size>";
        return ret;
    }

    template <Leaderboard leaderboard>
    std::string GetText(UnparsedJSON unparsed) {
        auto opts = ParseOptions<Options>(unparsed);
        if (Qounters::API::InSettings())
            return Format(opts, leaderboard, {RankMath::Rank{42, true}, RankMath::Rank{50, true}});
        if (!MetaCore::Internals::stateValid)
            return "";

        std::string ret;
        Guard("updating the rank", [&]() {
            if (leaderboard == BeatLeader && opts.PlayerId != requestedPlayer)
                ResolvePlayer(opts.PlayerId);
            LoadMap(false);

            std::string label = opts.Label ? (leaderboard == BeatLeader ? "BL " : "SS ") : "";
            switch (leaderboard == BeatLeader ? bl.status : ss.status) {
                case Status::Unranked:
                    return;
                case Status::Loading:
                    ret = label + "#...";
                    return;
                case Status::Failed:
                    ret = label + "offline";
                    return;
                case Status::Ranked:
                    break;
            }
            auto acc = SteppedAccuracy(opts.Interval);
            ret = Format(opts, leaderboard, leaderboard == BeatLeader ? BeatLeaderRanks(acc) : ScoreSaberRanks(acc));
        });
        return ret;
    }

    template <Leaderboard leaderboard>
    void UI(UnityEngine::GameObject* parent, UnparsedJSON unparsed) {
        static Options opts;
        opts = ParseOptions<Options>(unparsed);

        if (leaderboard == BeatLeader) {
            auto id = BSML::Lite::CreateStringSetting(parent, "BeatLeader ID", opts.PlayerId, [](StringW val) {
                static int id = Qounters::API::GetActionId();
                opts.PlayerId = (std::string) val;
                Qounters::API::SetSourceOptions(id, opts);
            });
            MetaCore::UI::AddStringSettingOnClose(id, []() { Qounters::API::FinalizeAction(); });
            BSML::Lite::AddHoverHint(id, "Your BeatLeader player ID, used to find your existing rank. If empty, your local best score is looked up instead");
        }

        BSML::Lite::AddHoverHint(
            BSML::Lite::CreateToggle(parent, "Label", opts.Label, [](bool val) {
                static int id = Qounters::API::GetActionId();
                opts.Label = val;
                Qounters::API::SetSourceOptions(id, opts);
                Qounters::API::FinalizeAction();
            }),
            "Prefix the rank with the leaderboard's initials"
        );

        BSML::Lite::AddHoverHint(
            BSML::Lite::CreateToggle(parent, "Show Best", opts.ShowBest, [](bool val) {
                static int id = Qounters::API::GetActionId();
                opts.ShowBest = val;
                Qounters::API::SetSourceOptions(id, opts);
                Qounters::API::FinalizeAction();
            }),
            "Show the rank of your existing best score next to the live rank"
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
    // always refreshed, since your best may have changed since the last time
    Guard("loading leaderboards", []() { LoadMap(true); });
}

UnparsedJSON BLRank::DefaultOptions() {
    return Options();
}

UnparsedJSON SSRank::DefaultOptions() {
    return Options();
}

template <Leaderboard leaderboard>
static void RegisterRank(std::string const& name) {
    using Qounters::Types::Sources;
    Qounters::Sources::RegisterText(name, GetText<leaderboard>, UI<leaderboard>);
    for (int event : {MetaCore::Events::NoteCut, MetaCore::Events::NoteMissed, MetaCore::Events::MapStarted})
        Qounters::Events::RegisterToEvent(Sources::Text, name, event);
    Qounters::Events::RegisterToEvent(Sources::Text, name, MOD_ID, DataLoaded);
}

void BLRank::Register() {
    RegisterRank<BeatLeader>(Name);
}

void SSRank::Register() {
    RegisterRank<ScoreSaber>(Name);
}
