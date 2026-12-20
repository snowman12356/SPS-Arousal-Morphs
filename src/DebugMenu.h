#pragma once

#include "ClassicMenu.h"
#include "LengthController.h"
#include "Presets.h"
#include "Settings.h"
#include "menu/Catalog.h"
#include "menu/MenuPrefs.h"

namespace SPSArousalMorphs {
class NpcController;

// The framework section that holds the control panel.
inline constexpr auto kMenuSectionName = "SPS Arousal Morphs";

// The in-game menu: one framework entry, "Control panel", with its own page
// list, top strip and status bar. When SPSArousalMorphs_Menu.ini says
// Style=classic, the classic pages (ClassicMenu) are registered instead.
//   src/menu/Panel.cpp      frame, Dashboard, Settings, Help
//   src/menu/EditPages.cpp  You, NPCs and the editors they share
//   src/DebugMenu.cpp       game-side actions (add and remove NPCs)
//
// Threads: drawing happens on the framework's render thread and only reads
// copies (settings snapshot, controller and NPC status). Saving, file reads and
// anything touching the game are queued as SKSE tasks.
class DebugMenu {
public:
    DebugMenu(SettingsStore& settings, LengthController& controller, NpcController& npcs) :
        settings_(settings), controller_(controller), npcs_(npcs), classic_(settings, controller, npcs) {}

    void Register();
    // After a save is loaded or a new game starts: every draft is read again
    // from the settings, which now include that save's runtime NPCs.
    void RefreshAfterLoad();

private:
    // The settings the Dashboard saves at once.
    struct QuickValues {
        bool enabled{ false };
        bool smpHold{ true };
        int sceneMode{ kSceneFollowRole };

        bool operator==(const QuickValues&) const = default;
    };

    // Edits to one NPC, waiting for Apply. `committed` is the draft as it was
    // when no control was last held: the state Undo goes back to.
    struct NpcDraft {
        NpcSetting draft;
        NpcSetting committed;
        std::array<char, 128> newMorphName{};
    };

    // ---- Game-side actions (src/DebugMenu.cpp), task thread ----
    void AddCrosshairNpc();
    void RemoveNpc(const std::string& key);
    void SetNpcMessage(std::string message);

    // ---- Panel frame and simple pages (src/menu/Panel.cpp) ----
    static void __stdcall RenderPanel();
    void DrawPanelFrame();
    void DrawPanel();
    void DrawTopStrip(const Settings& saved, const LengthStatus& status);
    void DrawPageButton(Menu::Page page, bool active, bool iconsOnly, bool warn);
    void DrawSearchResults();
    void DrawStatusStrip(const Settings& saved, const std::vector<std::string>& warnings, Menu::Page page);
    void DrawDashboard(const Settings& saved, const LengthStatus& status, const std::vector<std::string>& warnings);
    void DrawMenuSettings(const Settings& saved);
    void DrawHelp();
    void DrawAddNpcButton();
    void DrawReloadButton();
    void DrawEmergencyButton(const Settings& saved);
    // A collapsible card that remembers whether it was open. Draw its content,
    // then call EndSection, only when this returns true.
    bool BeginSection(Menu::Page owner, const char* title, bool openAtFirst = true, const char* entry = nullptr);
    void EndSection();
    void OpenPage(Menu::Page page);
    void JumpTo(const Menu::Entry& entry);
    [[nodiscard]] std::vector<std::string> CollectWarnings(const Settings& saved, const LengthStatus& status) const;
    [[nodiscard]] std::vector<std::string> UnsavedPages(const Settings& saved) const;
    [[nodiscard]] QuickValues ShownQuick(const Settings& saved) const;
    void SubmitQuick(const QuickValues& next, std::string action, bool undoable = true);
    void QueueReload();
    void SetLastAction(std::string action);
    void SavePrefsIfChanged();
    void SetUndo(std::string what, std::function<void()> action);

    // ---- You and NPCs (src/menu/EditPages.cpp) ----
    void SyncDrafts(const Settings& saved);
    void TrackDraftUndo(Menu::Page page);
    void DrawPlayer(const Settings& saved, const LengthStatus& status);
    void DrawNpcs(const Settings& saved);
    void DrawNpcDetail(const NpcSetting& saved, NpcDraft& entry);
    // Arousal and length bars. `erect` 0 means not known.
    void DrawLiveBars(const char* id, bool arousalKnown, float arousal, float start, float full, float erect,
        bool lengthKnown, float current, float target);
    void DrawTimingSections(Menu::Page owner, float& start, float& full, float& extend, float& retract, float erect);
    void DrawMorphSection(Menu::Page owner, std::vector<MorphSetting>& morphs, std::array<char, 128>& newName);
    void DrawBulgeSection(Menu::Page owner, BulgeSetting& bulge, const std::vector<MorphSetting>& morphs,
        bool savedEnabled, bool concealed);
    [[nodiscard]] bool PlayerDirty(const Settings& saved) const;
    [[nodiscard]] const NpcSetting* SelectedNpc(const Settings& saved) const;
    [[nodiscard]] bool NpcDirty(const Settings& saved, const std::string& key) const;
    void ApplyPlayer();
    void DiscardPlayer(const Settings& saved);
    void ApplyNpc(const std::string& key);
    void DiscardNpc(const Settings& saved, const std::string& key);

    // ---- Presets (src/menu/PresetPage.cpp) ----
    void DrawPresets(const Settings& saved);
    bool DrawPresetChoice(const char* id, std::string& value);
    void RefreshPresetList();
    // The NPC the Presets page edits, or null for you.
    [[nodiscard]] const NpcSetting* PresetNpc(const Settings& saved) const;

    static inline DebugMenu* instance_{ nullptr };

    SettingsStore& settings_;
    LengthController& controller_;
    NpcController& npcs_;
    ClassicMenu classic_;
    bool registered_{ false };
    bool classicActive_{ false };  // The style chosen when the game started.

    // Render thread only.
    std::string version_;
    Menu::Prefs prefs_;
    Menu::Prefs savedPrefs_;
    std::array<char, 64> searchText_{};
    std::string shownContent_;
    float shownScale_{ 100.0F };
    bool scaleEditing_{ false };
    std::function<void()> undo_;
    std::string undoWhat_;
    Settings draft_;            // The You page: timing, morphs and bulge are edited here.
    Settings committedDraft_;
    std::array<char, 128> newMorphName_{};
    bool draftReady_{ false };
    std::unordered_map<std::string, NpcDraft> npcDrafts_;  // By NpcSetting::Key().
    std::string selectedNpc_;
    std::string presetTarget_;  // Empty for you, else an NpcSetting::Key().
    std::uint64_t presetListGeneration_{ ~0ULL };
    std::vector<Presets::PresetInfo> presetList_;
    std::vector<std::string> presetLabels_;
    struct PresetComparisonCache {
        std::string soft;
        std::string erect;
        std::uint64_t generation{ ~0ULL };
        Presets::Comparison result;
    } presetComparison_;

    // Shared with the task thread.
    mutable std::mutex quickLock_;
    std::optional<QuickValues> quickPending_;
    std::uint64_t quickTicket_{ 0 };
    std::atomic<int> savesPending_{ 0 };
    std::atomic<bool> draftStale_{ false };     // Read the You draft again.
    std::atomic<bool> npcDraftsStale_{ false }; // Read every NPC draft again.
    std::atomic<bool> undoStale_{ false };
    std::atomic<bool> saveFailed_{ false };
    mutable std::mutex sharedLock_;
    std::vector<std::string> staleNpcKeys_;  // Applied NPCs whose draft is read again.
    std::string selectNpc_;                  // An NPC just added: show it.
    std::string lastAction_;
    std::string npcMessage_;
};
}
