#include "PCH.h"

#include "DebugMenu.h"

#include "LengthController.h"
#include "NpcController.h"

// Game-side menu actions. Everything here runs on the SKSE task thread.
namespace SPSArousalMorphs {

void DebugMenu::RefreshAfterLoad()
{
    if (classicActive_) {
        classic_.QueueSyncNpcPages();
        return;
    }
    draftStale_ = true;
    npcDraftsStale_ = true;
    undoStale_ = true;
}

void DebugMenu::SetNpcMessage(std::string message)
{
    std::scoped_lock guard(sharedLock_);
    lastAction_ = message;
    npcMessage_ = std::move(message);
}

void DebugMenu::AddCrosshairNpc()
{
    auto* pick = RE::CrosshairPickData::GetSingleton();
    const auto target = pick ? pick->GetActiveTarget().get() : RE::NiPointer<RE::TESObjectREFR>{};
    auto* actor = target ? target->As<RE::Actor>() : nullptr;
    if (!actor || actor->IsPlayerRef()) {
        SetNpcMessage("No NPC in the crosshair.");
        return;
    }
    // A game-created reference has a different ID in every save, so it cannot
    // go in the shared INI; it is kept in this save's cosave instead.
    const bool runtime = actor->IsDynamicForm();
    const auto* file = runtime ? nullptr : actor->GetFile(0);
    if (!runtime && !file) {
        SetNpcMessage(std::format("{} has no source plugin and can't be added.", actor->GetName()));
        return;
    }

    auto settings = settings_.Snapshot();
    if (settings.npcs.size() >= kMaximumNpcs) {
        SetNpcMessage("NPC limit reached; remove one first.");
        return;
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
    // A new NPC starts with no morphs; the player's list is not copied.
    added.morphs.clear();

    const auto key = added.Key();
    if (std::any_of(settings.npcs.begin(), settings.npcs.end(),
            [&key](const NpcSetting& npc) { return npc.Key() == key; })) {
        SetNpcMessage(std::format("{} is already added.", added.name));
        std::scoped_lock guard(sharedLock_);
        selectNpc_ = key;
        return;
    }

    const auto name = added.name;
    settings.npcs.push_back(std::move(added));
    if (!settings_.UpdateAndSave(std::move(settings))) {
        SetNpcMessage("Could not write the INI.");
        return;
    }
    controller_.OnSettingsChanged();
    SetNpcMessage(runtime
            ? std::format("Added {} (runtime-created: kept in this save's cosave, written when you save).", name)
            : std::format("Added {}.", name));
    {
        std::scoped_lock guard(sharedLock_);
        selectNpc_ = key;
    }
    logger::info("Added NPC {} ({})", name, key);
}

void DebugMenu::RemoveNpc(const std::string& key)
{
    auto settings = settings_.Snapshot();
    std::string name;
    const auto removed = std::erase_if(settings.npcs, [&key, &name](const NpcSetting& npc) {
        if (npc.Key() != key) {
            return false;
        }
        name = npc.name;
        return true;
    });
    if (removed == 0) {
        return;
    }
    if (!settings_.UpdateAndSave(std::move(settings))) {
        SetNpcMessage("Could not write the INI.");
        return;
    }
    controller_.OnSettingsChanged();
    SetNpcMessage(std::format("Removed {}.", name.empty() ? std::string("the NPC") : name));
    logger::info("Removed NPC {}", key);
}
}
