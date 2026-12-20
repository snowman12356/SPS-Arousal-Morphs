#pragma once

#include "Settings.h"

namespace SPSArousalMorphs {
class LengthController;
class NpcController;

// The menu of 1.3.x/1.4.0 before the control panel: framework pages Overview,
// You, NPCs and one page per NPC. Shown instead of the control panel when
// SPSArousalMorphs_Menu.ini says Style=classic. Kept as it was; the only
// addition is the menu-style switch on the Overview page.
class ClassicMenu {
public:
    ClassicMenu(SettingsStore& settings, LengthController& controller, NpcController& npcs) :
        settings_(settings), controller_(controller), npcs_(npcs) {}

    // The caller has checked that the framework and its exports are there.
    void Register(const char* sectionName);
    void DrawNpcSlot(std::size_t slot);
    // Rebuilds the NPC pages on the SKSE task thread (after a save is loaded).
    void QueueSyncNpcPages();

private:
    // The framework's render callback carries no context, so each NPC page is
    // bound to one fixed slot and the slot says which NPC it shows.
    struct NpcPage {
        bool used{ false };
        std::string key;
        std::string title;
        NpcSetting draft;
        bool draftReady{ false };
        std::array<char, 128> newMorphName{};
    };

    static void __stdcall Render();
    static void __stdcall RenderPlayer();
    static void __stdcall RenderNpcList();
    void EnsureDraft();
    [[nodiscard]] bool PlayerDraftDirty(const Settings& saved) const;
    void DrawOverview();
    void DrawMenuStyleSwitch();
    void DrawPlayer();
    void DrawNpcList();
    void DrawNpcPage(NpcPage& page);
    void DrawMorphEditor(std::vector<MorphSetting>& morphs, std::array<char, 128>& newName);
    void DrawBulgeEditor(BulgeSetting& bulge, const std::vector<MorphSetting>& morphs,
        const BulgeSetting& saved, bool concealed);
    void SavePlayerDraft();
    void SyncNpcPages();
    void AddCrosshairNpc();
    void RemoveNpc(const std::string& key);
    void SetNpcMessage(std::string message);

    SettingsStore& settings_;
    LengthController& controller_;
    NpcController& npcs_;
    std::string sectionName_;
    Settings draft_;
    bool draftReady_{ false };
    bool registered_{ false };

    std::array<char, 128> newMorphName_{};

    // Pages are written by SKSE tasks and read by the render callback.
    std::mutex pagesLock_;
    std::array<NpcPage, kMaximumNpcs> pages_;
    std::mutex npcMessageLock_;
    std::string npcMessage_;
    std::atomic<bool> styleSwitched_{ false };
};
}
