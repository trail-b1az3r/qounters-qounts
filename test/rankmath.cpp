// g++ -std=c++20 -Iinclude test/rankmath.cpp -o /tmp/rankmath && /tmp/rankmath
#include "rankmath.hpp"

#include <cstdio>
#include <cstdlib>
#include <random>

#define CHECK(cond) \
    if (!(cond)) { \
        std::printf("failed at line %d: %s\n", __LINE__, #cond); \
        std::exit(1); \
    }

using namespace RankMath;

int main() {
    CHECK(PPModifiers("").empty());
    CHECK((PPModifiers("DA,FS,PM") == std::set<std::string>{"FS"}));
    CHECK((PPModifiers("SC,OP") == std::set<std::string>{"OP", "SC"}));

    std::vector<Entry> entries;
    for (int i = 0; i < 100; i++) {
        float acc = 0.99 - i * 0.002;
        entries.push_back({std::to_string(i), acc, acc * acc * 400, i + 1, {}});
    }
    entries.push_back({"fs", 0.9, 0.9 * 0.9 * 480, 0, {"FS"}});
    entries.push_back({"failed", 0.98, 0, 102, {"NF"}});
    Board board(entries);

    auto mid = board.PP(0.9511, {});
    CHECK(mid.exact && std::abs(mid.pp - 0.9511 * 0.9511 * 400) < 0.01);
    // too few scores with the modifier: scaled from the plain curve, and marked as a guess
    auto fast = board.PP(0.95, {"FS"});
    CHECK(!fast.exact && std::abs(fast.pp - 0.95 * 0.95 * 480) < 0.5);
    CHECK(board.PP(1, {}).pp >= entries[0].pp);
    CHECK(board.RankOf(1000, nullptr) == 1);
    CHECK(board.RankOf(0, nullptr) == 102);
    // the player's own score is not someone above them
    auto own = board.Find("10");
    CHECK(own && board.RankOf(own->pp, own) == board.RankOf(own->pp, nullptr));
    CHECK(board.RankOf(own->pp - 0.01, own) == board.RankOf(own->pp - 0.01, nullptr) - 1);
    CHECK(!board.Find("") && !board.Find("nobody"));
    CHECK(board.FindScore(std::lround(entries[20].acc * 1000000), 1000000)->player == "20");
    CHECK(!board.FindScore(5, 1000000));
    CHECK(Board().PP(0.9, {}).pp == 0 && Board().RankOf(5, nullptr) == 1);

    std::mt19937 random(1);
    for (int total : {0, 1, 12, 13, 5000, 53498}) {
        std::vector<int> scores(total);
        for (auto& score : scores)
            score = random() % 400000;
        std::sort(scores.rbegin(), scores.rend());
        for (int test = 0; test < 200; test++) {
            Pages pages;
            pages.total = total;
            int score = total && test % 2 ? scores[random() % total] : random() % 400000;
            int expected = std::count_if(scores.begin(), scores.end(), [&](int other) { return other > score; }) + 1;
            int requests = 0;
            auto result = pages.Search(score);
            for (; result.request; result = pages.Search(score)) {
                int page = *result.request;
                CHECK(++requests <= 14 && page >= 1 && (page - 1) * 12 < total);
                pages.Add(page, {scores.begin() + (page - 1) * 12, scores.begin() + std::min(page * 12, total)});
            }
            CHECK(result.rank.rank == expected);
        }
    }
    std::puts("ok");
}
