#pragma once

#include "beatsaber-hook/shared/utils/logging.hpp"
#include "rapidjson-macros/shared/macros.hpp"

static constexpr auto logger = Paper::ConstLoggerContext(MOD_ID);

namespace QountersQounts {
    inline std::string const ModName = "Qounters Qounts";
    inline std::string const HighSaberLogo = "HighSaber.png";

    // custom MetaCore event broadcast when async data (rank / graph) finishes loading
    enum ModEvents { DataLoaded };
    int DataLoadedEvent();

    // options are json null when a component was saved without any, which Parse throws on.
    // an exception leaving a qounter's callback takes the whole game down, so fall back to the defaults instead
    template <class T>
    T ParseOptions(UnparsedJSON const& unparsed) {
        try {
            return unparsed.Parse<T>();
        } catch (std::exception const& e) {
            logger.warn("using default options: {}", e.what());
            return T();
        }
    }

    template <class F>
    void Guard(char const* what, F&& func) {
        try {
            func();
        } catch (std::exception const& e) {
            logger.error("error while {}: {}", what, e.what());
        } catch (...) {
            logger.error("unknown error while {}", what);
        }
    }

    namespace SSRank {
        inline std::string const Name = "ScoreSaber Map Rank";
        UnparsedJSON DefaultOptions();
        void Register();
    }
    namespace BLRank {
        inline std::string const Name = "BeatLeader Map Rank";
        UnparsedJSON DefaultOptions();
        void Register();
    }
    namespace HSPP {
        inline std::string const Name = "HighSaber PP";
        inline std::string const RankedName = "HighSaber Ranked";
        UnparsedJSON DefaultOptions(int decimals);
        UnparsedJSON RankedOptions();
        void Register();
    }
    namespace SessionTime {
        inline std::string const Name = "Session Play Time";
        UnparsedJSON DefaultOptions();
        void Register();
    }
    namespace ObjectGraph {
        inline std::string const Name = "Map Object Graph";
        UnparsedJSON DefaultOptions();
        void Register();
    }
    void RegisterTemplates();
}
