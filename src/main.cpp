#include "main.hpp"

#include "custom-types/shared/register.hpp"
#include "metacore/shared/events.hpp"
#include "scotland2/shared/modloader.h"

static modloader::ModInfo modInfo = {MOD_ID, VERSION, 0};

int QountersQounts::DataLoadedEvent() {
    static int id = MetaCore::Events::RegisterEvent(MOD_ID, DataLoaded);
    return id;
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
    QountersQounts::SessionTime::Register();
    QountersQounts::ObjectGraph::Register();
    QountersQounts::RegisterTemplates();
    logger.info("Registered qounters");
}
