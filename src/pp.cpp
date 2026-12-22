#include <optional>

#include "bsml/shared/BSML-Lite.hpp"
#include "conditional-dependencies/shared/main.hpp"
#include "main.hpp"
#include "metacore/shared/events.hpp"
#include "metacore/shared/internals.hpp"
#include "metacore/shared/stats.hpp"
#include "qounters++/shared/api.hpp"
#include "qounters++/shared/events.hpp"

using namespace QountersQounts;

// HighSaber works out its own pp: the mod gets it from the player's server, so there is no formula here
namespace {
    DECLARE_JSON_STRUCT(Options) {
        VALUE_DEFAULT(int, Decimals, 2);
    };

    DECLARE_JSON_STRUCT(NoOptions) {};

    enum class State { None, Loading, Ranked };

    struct HighSaber {
        std::optional<int (*)()> state;
        std::optional<float (*)(float, bool)> pp;
    };

    void Changed() {
        Guard("updating the HighSaber pp", []() { MetaCore::Events::Broadcast(DataLoadedEvent()); });
    }

    // looked up on first use, since mods load in any order
    HighSaber const& Mod() {
        static HighSaber const mod = []() {
            HighSaber found{CondDeps::Find<int>("highsaber", "HighSaberMapState"), CondDeps::Find<float, float, bool>("highsaber", "HighSaberPp")};
            auto listen = CondDeps::Find<void, void (*)()>("highsaber", "HighSaberOnPpChange");
            if (!found.state || !found.pp || !listen) {
                logger.info("no HighSaber with live pp installed");
                return HighSaber{};
            }
            (*listen)(Changed);
            return found;
        }();
        return mod;
    }

    State MapState() {
        return Mod().state ? (State) (*Mod().state)() : State::None;
    }

    std::string GetText(UnparsedJSON unparsed) {
        auto opts = ParseOptions<Options>(unparsed);
        int decimals = std::clamp(opts.Decimals, 0, 10);
        std::string ret;
        Guard("updating the HighSaber pp", [&]() {
            if (Qounters::API::InSettings()) {
                ret = fmt::format("{:.{}f} PP", 321.45, decimals);
                return;
            }
            if (MapState() == State::Loading) {
                ret = "... PP";
                return;
            }
            using namespace MetaCore::Stats;
            int max = GetMaxScore(BothSabers);
            // the same start as the pp source of Qounters++
            float acc = max > 0 ? GetScore(BothSabers) / (float) max : 0.95;
            float pp = Mod().pp ? (*Mod().pp)(acc, GetHealth() <= 0) : 0;
            ret = fmt::format("{:.{}f} PP", pp, decimals);
        });
        return ret;
    }

    void TextUI(UnityEngine::GameObject* parent, UnparsedJSON unparsed) {
        static Options opts;
        opts = ParseOptions<Options>(unparsed);
        BSML::Lite::AddHoverHint(
            BSML::Lite::CreateIncrementSetting(parent, "Decimals", 0, 1, opts.Decimals, 0, 10, [](float val) {
                static int id = Qounters::API::GetActionId();
                opts.Decimals = val;
                Qounters::API::SetSourceOptions(id, opts);
                Qounters::API::FinalizeAction();
            }),
            "The number of decimals to show"
        );
    }

    bool GetRanked(UnparsedJSON) {
        bool ret = false;
        // shown while loading too, so it doesn't pop in during the first notes
        Guard("checking the HighSaber status", [&]() { ret = Qounters::API::InSettings() || MapState() != State::None; });
        return ret;
    }
}

UnparsedJSON HSPP::DefaultOptions(int decimals) {
    Options opts;
    opts.Decimals = decimals;
    return opts;
}

UnparsedJSON HSPP::RankedOptions() {
    return NoOptions();
}

void HSPP::Register() {
    using Qounters::Types::Sources;
    Qounters::Sources::RegisterText(Name, GetText, TextUI);
    Qounters::Sources::RegisterEnable(RankedName, GetRanked, [](UnityEngine::GameObject*, UnparsedJSON) {});
    for (int event : {MetaCore::Events::ScoreChanged, MetaCore::Events::HealthChanged, MetaCore::Events::GameplaySceneStarted})
        Qounters::Events::RegisterToEvent(Sources::Text, Name, event);
    Qounters::Events::RegisterToEvent(Sources::Text, Name, MOD_ID, DataLoaded);
    Qounters::Events::RegisterToEvent(Sources::Enable, RankedName, MOD_ID, DataLoaded);
}
