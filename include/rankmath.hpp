#pragma once

// game independent leaderboard math, so it can be tested on a computer (see test/rankmath.cpp)

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace RankMath {
    struct Rank {
        int rank;
        bool exact;
    };
    struct PPResult {
        float pp;
        bool exact;
    };
    struct Entry {
        std::string player;
        float acc;  // 0 - 1
        float pp;
        int rank;
        std::set<std::string> modifiers;
    };

    // the modifiers that can change how much pp an accuracy is worth, including tags only BeatLeader itself adds
    inline std::set<std::string> PPModifiers(std::string const& list) {
        static std::set<std::string> const neutral = {"DA", "PM", "BE", "IF"};
        std::set<std::string> ret;
        std::stringstream stream(list);
        for (std::string mod; std::getline(stream, mod, ',');) {
            if (!mod.empty() && !neutral.contains(mod))
                ret.insert(mod);
        }
        return ret;
    }

    // a full BeatLeader leaderboard. pp for an accuracy is read from the scores already on it instead of from a
    // copy of the pp formula, so it always follows the pp version the server is using
    class Board {
        using Curve = std::vector<std::pair<float, float>>;  // sorted accuracy, pp
        static constexpr int MinSamples = 8;

        std::vector<Entry> entries;
        std::vector<float> sortedPP;
        std::map<std::set<std::string>, Curve> curves;

        static float Interpolate(Curve const& curve, float acc) {
            if (curve.empty())
                return 0;
            auto above = std::lower_bound(curve.begin(), curve.end(), acc, [](auto& point, float val) { return point.first < val; });
            if (above == curve.end())
                return curve.back().second;
            if (above == curve.begin())
                return above->first > 0 ? above->second * acc / above->first : above->second;
            auto below = std::prev(above);
            float t = (acc - below->first) / (above->first - below->first);
            return below->second + (above->second - below->second) * t;
        }

       public:
        Board() = default;
        Board(std::vector<Entry> scores) : entries(std::move(scores)) {
            for (auto& entry : entries) {
                sortedPP.push_back(entry.pp);
                if (entry.pp > 0 && !entry.modifiers.contains("NF"))
                    curves[entry.modifiers].emplace_back(entry.acc, entry.pp);
            }
            std::sort(sortedPP.begin(), sortedPP.end());
            for (auto& [_, curve] : curves)
                std::sort(curve.begin(), curve.end());
        }

        PPResult PP(float acc, std::set<std::string> const& modifiers) const {
            static Curve const empty;
            auto plainIter = curves.find({});
            auto& plain = plainIter == curves.end() ? empty : plainIter->second;
            auto found = curves.find(modifiers);
            if (modifiers.empty() || plain.empty())
                return {Interpolate(found == curves.end() ? plain : found->second, acc), plain.size() >= MinSamples};
            if (found == curves.end())
                return {Interpolate(plain, acc), false};

            auto& curve = found->second;
            if (curve.size() >= MinSamples && acc >= curve.front().first && acc <= curve.back().first)
                return {Interpolate(curve, acc), true};
            // outside of the known scores, scale the unmodified curve by how it compares at the closest one
            auto& closest = acc < curve.front().first  ? curve.front()
                            : acc > curve.back().first ? curve.back()
                                                       : *std::lower_bound(curve.begin(), curve.end(), std::make_pair(acc, 0.f));
            float reference = Interpolate(plain, closest.first);
            return {reference > 0 ? Interpolate(plain, acc) * closest.second / reference : closest.second, false};
        }

        // where a new score would land. own is the score it would replace, if any
        int RankOf(float pp, Entry const* own) const {
            int above = sortedPP.end() - std::upper_bound(sortedPP.begin(), sortedPP.end(), pp);
            return above + (own && own->pp > pp ? 0 : 1);
        }

        Entry const* Find(std::string const& player) const {
            if (player.empty())
                return nullptr;
            auto found = std::find_if(entries.begin(), entries.end(), [&](auto& entry) { return entry.player == player; });
            return found == entries.end() ? nullptr : &*found;
        }

        Entry const* FindScore(int score, int maxScore) const {
            Entry const* best = nullptr;
            float bestDiff = 1.5;
            for (auto& entry : entries) {
                float diff = std::abs((double) entry.acc * maxScore - score);
                if (diff < bestDiff) {
                    bestDiff = diff;
                    best = &entry;
                }
            }
            return best;
        }
    };

    // a ScoreSaber leaderboard, which can only be read a page at a time, searched with as few pages as possible
    class Pages {
        static constexpr int PageSize = 12;
        std::map<int, std::vector<int>> pages;  // scores, highest first

       public:
        struct Result {
            Rank rank;
            std::optional<int> request;  // the page needed to continue, if the rank is not known yet
        };

        int total = 0;

        void Add(int page, std::vector<int> scores) { pages[page] = std::move(scores); }

        Result Search(int score) const {
            int last = (total + PageSize - 1) / PageSize;
            // the page the score belongs on is in [low, high], with last + 1 meaning below everyone
            int low = 1, high = last + 1;
            for (auto& [page, scores] : pages) {
                if (scores.empty() || scores.front() <= score)
                    high = std::min(high, page);
                if (!scores.empty() && scores.back() > score)
                    low = std::max(low, page + 1);
                else if (!scores.empty() && scores.front() > score) {
                    int above = std::count_if(scores.begin(), scores.end(), [&](int other) { return other > score; });
                    return {{(page - 1) * PageSize + above + 1, Contains(scores, score)}, std::nullopt};
                }
            }
            if (low > last)
                return {{total + 1, false}, std::nullopt};
            if (low >= high) {
                auto found = pages.find(high);
                return {{(high - 1) * PageSize + 1, found != pages.end() && Contains(found->second, score)}, std::nullopt};
            }
            return {{0, false}, (low + high) / 2};
        }

       private:
        static bool Contains(std::vector<int> const& scores, int score) {
            return std::find(scores.begin(), scores.end(), score) != scores.end();
        }
    };
}
