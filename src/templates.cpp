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

    void FinishUI(UnityEngine::GameObject* parent, int& anchor, void (*create)()) {
        MetaCore::UI::CreateDropdownEnum(parent, "Anchor", anchor, Options::AnchorStrings, [&anchor](int val) { anchor = val; });
        BSML::Lite::CreateUIButton(parent, "Create", [create]() {
            create();
            API::CloseTemplateModal();
        });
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
