#pragma once

#include "beatsaber-hook/shared/utils/logging.hpp"
#include "rapidjson-macros/shared/macros.hpp"

static constexpr auto logger = Paper::ConstLoggerContext(MOD_ID);

namespace QountersQounts {
    inline std::string const ModName = "Qounters Qounts";

    // custom MetaCore event broadcast when async data (rank / graph) finishes loading
    enum ModEvents { DataLoaded };
    int DataLoadedEvent();

    namespace BLRank {
        inline std::string const Name = "BeatLeader Map Rank";
        UnparsedJSON DefaultOptions();
        void Register();
    }
    namespace SessionTime {
        inline std::string const Name = "Session Play Time";
        UnparsedJSON DefaultOptions();
        void Register();
    }
    namespace ObjectGraph {
        inline std::string const Name = "Map Object Graph";
        void Register();
    }
    void RegisterTemplates();
}
