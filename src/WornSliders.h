#pragma once

#include "Settings.h"

namespace SPSArousalMorphs::WornSliders {

struct Result {
    bool loaded{ false };
    bool unreadable{ false };           // A mesh names a .tri that could not be read.
    std::vector<std::string> schlong;   // Slot 52 on the item or its mesh, the SOS/TNG schlong.
    std::vector<std::string> other;
};

// Reads the meshes on the SKSE task thread. `npc` null means the player. Safe
// to call from the render thread.
void Request(const std::string& key, const std::optional<NpcSetting>& npc);
[[nodiscard]] std::shared_ptr<const Result> Get(const std::string& key);

}
