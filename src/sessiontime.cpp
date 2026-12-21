#include "qounters++/shared/api.hpp"
#include "bsml/shared/BSML-Lite.hpp"
#include "qounters++/shared/events.hpp"
#include "main.hpp"
#include "metacore/shared/events.hpp"
#include "metacore/shared/stats.hpp"
#include "metacore/shared/strings.hpp"

using namespace QountersQounts;

namespace {
    DECLARE_JSON_STRUCT(Options) {
        VALUE_DEFAULT(bool, Label, true);
        VALUE_DEFAULT(bool, Hours, true);
    };

    // real seconds spent inside levels since the game launched (pauses excluded)
    double total = 0;
    float lastSongTime = -1;

    void Track() {
        float now = MetaCore::Stats::GetSongTime();
        if (lastSongTime >= 0) {
            float speed = MetaCore::Stats::GetSongSpeed();
            float delta = (now - lastSongTime) / (speed > 0 ? speed : 1);
            // ignore jumps from restarts / practice-mode seeks
            if (delta > 0 && delta < 1)
                total += delta;
        }
        lastSongTime = now;
    }

    std::string Get(UnparsedJSON unparsed) {
        auto opts = ParseOptions<Options>(unparsed);
        auto time = MetaCore::Strings::SecondsToString((int) total, opts.Hours);
        return opts.Label ? "Session " + time : time;
    }

    void UI(UnityEngine::GameObject* parent, UnparsedJSON unparsed) {
        static Options opts;
        opts = ParseOptions<Options>(unparsed);
        BSML::Lite::AddHoverHint(
            BSML::Lite::CreateToggle(parent, "Label", opts.Label, [](bool val) {
                static int id = Qounters::API::GetActionId();
                opts.Label = val;
                Qounters::API::SetSourceOptions(id, opts);
                Qounters::API::FinalizeAction();
            }),
            "Prefix the time with \"Session\""
        );
        BSML::Lite::AddHoverHint(
            BSML::Lite::CreateToggle(parent, "Show Hours", opts.Hours, [](bool val) {
                static int id = Qounters::API::GetActionId();
                opts.Hours = val;
                Qounters::API::SetSourceOptions(id, opts);
                Qounters::API::FinalizeAction();
            }),
            "Format as H:MM:SS instead of MM:SS"
        );
    }
}

ON_EVENT(MetaCore::Events::Update) {
    Track();
}
ON_EVENT(MetaCore::Events::MapStarted) {
    lastSongTime = -1;
}
ON_EVENT(MetaCore::Events::MapRestarted) {
    lastSongTime = -1;
}
ON_EVENT(MetaCore::Events::GameplaySceneEnded) {
    lastSongTime = -1;
}

UnparsedJSON SessionTime::DefaultOptions() {
    return Options();
}

void SessionTime::Register() {
    Qounters::Sources::RegisterText(Name, Get, UI);
    Qounters::Events::RegisterToEvent(Qounters::Types::Sources::Text, Name, MetaCore::Events::SlowUpdate);
    Qounters::Events::RegisterToEvent(Qounters::Types::Sources::Text, Name, MetaCore::Events::MapStarted);
}
