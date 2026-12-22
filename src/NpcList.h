#pragma once

#include "Settings.h"

namespace SPSArousalMorphs {
struct NpcListChange {
    bool saved{ false };
    std::string key;
    std::string message;
};

// Game thread only. The caller runs OnSettingsChanged when `saved` is true.
NpcListChange AddCrosshairNpc(SettingsStore& store);
NpcListChange RemoveNpc(SettingsStore& store, const std::string& key);
}
