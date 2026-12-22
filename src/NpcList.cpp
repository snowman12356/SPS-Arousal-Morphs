#include "PCH.h"

#include "NpcList.h"

namespace SPSArousalMorphs {

NpcListChange AddCrosshairNpc(SettingsStore& store)
{
    auto* pick = RE::CrosshairPickData::GetSingleton();
    const auto target = pick ? pick->GetActiveTarget().get() : RE::NiPointer<RE::TESObjectREFR>{};
    auto* actor = target ? target->As<RE::Actor>() : nullptr;
    if (!actor || actor->IsPlayerRef()) {
        return { false, {}, "No NPC in the crosshair." };
    }
    // A game-created reference has a different ID in every save, so it cannot
    // go in the shared INI; it is kept in this save's cosave instead.
    const bool runtime = actor->IsDynamicForm();
    const auto* file = runtime ? nullptr : actor->GetFile(0);
    if (!runtime && !file) {
        return { false, {}, std::format("{} has no source plugin and can't be added.", actor->GetName()) };
    }

    auto settings = store.Snapshot();
    if (settings.npcs.size() >= kMaximumNpcs) {
        return { false, {}, "NPC limit reached; remove one first." };
    }

    NpcSetting added;
    if (runtime) {
        added.runtime = true;
        added.localFormID = actor->GetFormID();
    } else {
        added.plugin = file->GetFilename();
        added.localFormID = actor->GetLocalFormID();
    }
    added.name = actor->GetName();
    added.startGrowingArousal = settings.startGrowingArousal;
    added.fullyExtendedArousal = settings.fullyExtendedArousal;
    added.extensionSeconds = settings.extensionSeconds;
    added.retractionSeconds = settings.retractionSeconds;

    const auto key = added.Key();
    const auto name = added.name;
    if (FindNpc(settings, key)) {
        return { false, key, std::format("{} is already added.", name) };
    }
    settings.npcs.push_back(std::move(added));
    if (!store.UpdateAndSave(std::move(settings))) {
        return { false, {}, "Could not write the INI." };
    }
    logger::info("Added NPC {} ({})", name, key);
    return { true, key, runtime
            ? std::format("Added {} (runtime-created: kept in this save's cosave, written when you save).", name)
            : std::format("Added {}.", name) };
}

NpcListChange RemoveNpc(SettingsStore& store, const std::string& key)
{
    auto settings = store.Snapshot();
    const auto* npc = FindNpc(settings, key);
    if (!npc) {
        return {};
    }
    const auto name = npc->name.empty() ? std::string("the NPC") : npc->name;
    std::erase_if(settings.npcs, [&key](const NpcSetting& item) { return item.Key() == key; });
    if (!store.UpdateAndSave(std::move(settings))) {
        return { false, key, "Could not write the INI." };
    }
    logger::info("Removed NPC {}", key);
    return { true, key, std::format("Removed {}.", name) };
}
}
