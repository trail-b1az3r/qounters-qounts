#include "main.hpp"

#include <filesystem>
#include <fstream>

#include "assets.hpp"

#include "custom-types/shared/register.hpp"
#include "metacore/shared/events.hpp"
#include "scotland2/shared/modloader.h"

static modloader::ModInfo modInfo = {MOD_ID, VERSION, 0};

int QountersQounts::DataLoadedEvent() {
    static int id = MetaCore::Events::RegisterEvent(MOD_ID, DataLoaded);
    return id;
}

// Qounters++ only shows images from its own folder, which already has the BeatLeader and ScoreSaber logos
static void WriteLogo() {
    std::filesystem::path folder = "/sdcard/ModData/com.beatgames.beatsaber/Mods/qounters++";
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    std::string_view logo = IncludedAssets::HighSaber_png;
    std::ofstream file(folder / QountersQounts::HighSaberLogo, std::ios::binary);
    file.write(logo.data(), logo.size());
    if (!file.flush())
        logger.error("could not write the HighSaber logo");
}

extern "C" __attribute__((visibility("default"))) void setup(CModInfo* info) {
    Paper::Logger::RegisterFileContextId(MOD_ID);
    *info = modInfo.to_c();
}

extern "C" __attribute__((visibility("default"))) void late_load() {
    il2cpp_functions::Init();
    custom_types::Register::AutoRegister();

    QountersQounts::DataLoadedEvent();
    QountersQounts::BLRank::Register();
    QountersQounts::SSRank::Register();
    QountersQounts::HSPP::Register();
    QountersQounts::SessionTime::Register();
    QountersQounts::ObjectGraph::Register();
    QountersQounts::RegisterTemplates();
    WriteLogo();
    logger.info("Registered qounters");
}
