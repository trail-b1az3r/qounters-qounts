#include "bsml/shared/BSML-Lite.hpp"
#include "main.hpp"
#include "metacore/shared/ui.hpp"
#include "qounters++/shared/api.hpp"

using namespace QountersQounts;
using namespace Qounters;

namespace {
    Options::Component TextComponent(std::string source, UnparsedJSON options, UnityEngine::Vector2 pos, float size) {
        Options::Text text;
        text.Align = (int) Options::Text::Aligns::Center;
        text.Size = size;
        text.TextSource = source;
        text.SourceOptions = options;
        Options::Component component;
        component.Position = pos;
        component.Type = (int) Options::Component::Types::Text;
        component.Options = text;
        return component;
    }

    Options::Component LogoComponent(Sources::Enable::Ranked::Leaderboards leaderboard) {
        bool beatleader = leaderboard == Sources::Enable::Ranked::Leaderboards::BeatLeader;
        // installed by Qounters++ itself
        Options::Image image;
        image.Path = beatleader ? "Beatleader.png" : "Scoresaber.png";
        Sources::Enable::Ranked ranked;
        ranked.Leaderboard = (int) leaderboard;
        Options::Component component;
        component.Position = UnityEngine::Vector2(0, 10);
        component.Scale = UnityEngine::Vector2(0.35, 0.35);
        component.Type = (int) Options::Component::Types::Image;
        component.Options = image;
        component.EnableSource = Sources::Enable::RankedName;
        component.EnableOptions = ranked;
        return component;
    }

    void AddRank(int anchor, Sources::Enable::Ranked::Leaderboards leaderboard) {
        bool beatleader = leaderboard == Sources::Enable::Ranked::Leaderboards::BeatLeader;
        Options::Group group;
        group.Anchor = anchor;
        group.Position = UnityEngine::Vector2(0, 0);
        group.Components.emplace_back(LogoComponent(leaderboard));
        group.Components.emplace_back(TextComponent(
            beatleader ? BLRank::Name : SSRank::Name, beatleader ? BLRank::DefaultOptions() : SSRank::DefaultOptions(), {0, 0}, 12
        ));
        API::AddGroup(group);
    }

    void FinishUI(UnityEngine::GameObject* parent, int& anchor, void (*create)()) {
        MetaCore::UI::CreateDropdownEnum(parent, "Anchor", anchor, Options::AnchorStrings, [&anchor](int val) { anchor = val; });
        BSML::Lite::CreateUIButton(parent, "Create", [create]() {
            create();
            API::CloseTemplateModal();
        });
    }

    struct PPRow {
        std::string logo;
        std::string source;
        UnparsedJSON options;
        std::string enable;
        UnparsedJSON enableOptions;
    };

    PPRow QountersRow(std::string logo, Sources::Text::PP::Leaderboards pp, Sources::Enable::Ranked::Leaderboards ranked, int decimals) {
        Sources::Text::PP opts;
        opts.Leaderboard = (int) pp;
        opts.Decimals = decimals;
        Sources::Enable::Ranked enable;
        enable.Leaderboard = (int) ranked;
        return {logo, Sources::Text::PPName, opts, Sources::Enable::RankedName, enable};
    }

    // laid out like the pp template of Qounters++, with a row for HighSaber
    void AddPP(int anchor, bool beatleader, bool scoresaber, bool highsaber, bool hideUnranked, int decimals) {
        std::vector<PPRow> rows;
        if (beatleader)
            rows.emplace_back(QountersRow(
                "Beatleader.png", Sources::Text::PP::Leaderboards::BeatLeader, Sources::Enable::Ranked::Leaderboards::BeatLeader, decimals
            ));
        if (scoresaber)
            rows.emplace_back(QountersRow(
                "Scoresaber.png", Sources::Text::PP::Leaderboards::ScoreSaber, Sources::Enable::Ranked::Leaderboards::ScoreSaber, decimals
            ));
        if (highsaber)
            rows.push_back({HighSaberLogo, HSPP::Name, HSPP::DefaultOptions(decimals), HSPP::RankedName, HSPP::RankedOptions()});
        if (rows.empty())
            return;

        Options::Group group;
        group.Anchor = anchor;
        group.Position = UnityEngine::Vector2(0, 0);
        float y = 0;
        for (auto& row : rows) {
            auto text = TextComponent(row.source, row.options, {0, y}, 12);
            auto options = text.Options.GetValue<Options::Text>().value();
            options.Align = (int) Options::Text::Aligns::Left;
            text.Options = options;
            Options::Image image;
            image.Path = row.logo;
            Options::Component logo;
            logo.Position = UnityEngine::Vector2(-10, y + 1);
            logo.Scale = UnityEngine::Vector2(0.5, 0.5);
            logo.Type = (int) Options::Component::Types::Image;
            logo.Options = image;
            if (hideUnranked) {
                text.EnableSource = logo.EnableSource = row.enable;
                text.EnableOptions = logo.EnableOptions = row.enableOptions;
            }
            group.Components.emplace_back(text);
            group.Components.emplace_back(logo);
            y += 15;
        }
        API::AddGroup(group);
    }

    void PPTemplate(UnityEngine::GameObject* parent) {
        static int anchor = (int) Options::Group::Anchors::Right;
        static bool beatleader = true, scoresaber = true, highsaber = true, hideUnranked = true;
        static int decimals = 2;
        auto toggle = [parent](char const* name, bool& value, char const* hint) {
            BSML::Lite::AddHoverHint(BSML::Lite::CreateToggle(parent, name, value, [&value](bool val) { value = val; }), hint);
        };
        toggle("Show HighSaber", highsaber, "Show the HighSaber PP value. Needs the HighSaber mod, linked to your server");
        toggle("Show ScoreSaber", scoresaber, "Show the ScoreSaber PP value");
        toggle("Show BeatLeader", beatleader, "Show the BeatLeader PP value");
        toggle("Hide When Unranked", hideUnranked, "Hide each leaderboard on maps that are not ranked on it");
        BSML::Lite::AddHoverHint(
            BSML::Lite::CreateIncrementSetting(parent, "Decimals", 0, 1, decimals, 0, 10, [](float val) { decimals = val; }),
            "The number of decimals in the PP values"
        );
        FinishUI(parent, anchor, []() { AddPP(anchor, beatleader, scoresaber, highsaber, hideUnranked, decimals); });
    }

    void AddText(int anchor, std::string source, UnparsedJSON options) {
        Options::Group group;
        group.Anchor = anchor;
        group.Position = UnityEngine::Vector2(0, 0);
        group.Components.emplace_back(TextComponent(source, options, {0, 0}, 12));
        API::AddGroup(group);
    }

    void AddGraph(int anchor) {
        Options::Premade premade;
        premade.SourceMod = ModName;
        premade.Name = ObjectGraph::Name;
        premade.Options = ObjectGraph::DefaultOptions();
        Options::Component component;
        component.Type = (int) Options::Component::Types::Premade;
        component.Options = premade;
        Options::Group group;
        group.Anchor = anchor;
        group.Position = UnityEngine::Vector2(0, 0);
        group.Components.emplace_back(component);
        API::AddGroup(group);
    }

    template <int Default>
    void TextTemplate(UnityEngine::GameObject* parent, std::string source, UnparsedJSON (*options)()) {
        static int anchor = Default;
        static std::string current;
        static UnparsedJSON (*currentOptions)();
        current = source;
        currentOptions = options;
        FinishUI(parent, anchor, []() { AddText(anchor, current, currentOptions()); });
    }
}

void QountersQounts::RegisterTemplates() {
    using Anchors = Options::Group::Anchors;
    API::RegisterTemplate(ModName, "PP", PPTemplate);
    API::RegisterTemplate(ModName, BLRank::Name, [](UnityEngine::GameObject* parent) {
        static int anchor = (int) Anchors::Right;
        FinishUI(parent, anchor, []() { AddRank(anchor, Sources::Enable::Ranked::Leaderboards::BeatLeader); });
    });
    API::RegisterTemplate(ModName, SSRank::Name, [](UnityEngine::GameObject* parent) {
        static int anchor = (int) Anchors::Right;
        FinishUI(parent, anchor, []() { AddRank(anchor, Sources::Enable::Ranked::Leaderboards::ScoreSaber); });
    });
    API::RegisterTemplate(ModName, SessionTime::Name, [](UnityEngine::GameObject* parent) {
        TextTemplate<(int) Anchors::Left>(parent, SessionTime::Name, SessionTime::DefaultOptions);
    });
    API::RegisterTemplate(ModName, ObjectGraph::Name, [](UnityEngine::GameObject* parent) {
        static int anchor = (int) Anchors::Bottom;
        FinishUI(parent, anchor, []() { AddGraph(anchor); });
    });
}
