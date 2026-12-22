#pragma once

#include "ClassicMenu.h"
#include "LengthController.h"
#include "Presets.h"
#include "Settings.h"
#include "menu/Catalog.h"
#include "menu/MenuPrefs.h"

namespace SPSArousalMorphs {
class NpcController;
struct NpcListChange;

inline constexpr auto kMenuSectionName = "SPS Arousal Morphs";

// Threads: drawing happens on the framework's render thread and only reads
// copies (settings snapshot, controller and NPC status). Saving, file reads and
// anything touching the game are queued as SKSE tasks.
class DebugMenu {
public:
    DebugMenu(SettingsStore& settings, LengthController& controller, NpcController& npcs) :
        settings_(settings), controller_(controller), npcs_(npcs), classic_(settings, controller, npcs) {}

    void Register();
    void RefreshAfterLoad();

private:
    struct QuickValues {
        bool enabled{ false };
        bool smpHold{ true };
        int sceneMode{ kSceneFollowRole };

        bool operator==(const QuickValues&) const = default;
    };

    struct NpcDraft {
        NpcSetting draft;
        NpcSetting committed;
        std::array<char, 128> newMorphName{};
    };

    void AcceptNpcChange(NpcListChange change, bool select);
    void SetNpcMessage(std::string message);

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

    void SyncDrafts(const Settings& saved);
    void TrackDraftUndo(Menu::Page page);
    void DrawPlayer(const Settings& saved, const LengthStatus& status);
    void DrawNpcs(const Settings& saved);
    void DrawNpcDetail(const NpcSetting& saved, NpcDraft& entry);
    void DrawLiveBars(const char* id, bool arousalKnown, float arousal, float start, float full, float erect,
        bool lengthKnown, float current, float target);
    void DrawTimingSections(Menu::Page owner, float& start, float& full, float& extend, float& retract, float erect);
    void DrawBoneSection(GenitalBones& bones);
    int bonePart_{ 0 };
    int boneSet_{ 1 };
    void DrawMorphSection(
        Menu::Page owner, std::vector<MorphSetting>& morphs, std::array<char, 128>& newName, const NpcSetting* npc);
    void DrawSliderPicker(const NpcSetting* npc, std::vector<MorphSetting>& morphs);
    std::optional<std::string> browseKey_;
    std::string browseFilter_;
    void DrawBulgeSection(Menu::Page owner, BulgeSetting& bulge, const std::vector<MorphSetting>& morphs,
        bool savedEnabled, bool concealed);
    [[nodiscard]] bool PlayerDirty(const Settings& saved) const;
    [[nodiscard]] const NpcSetting* SelectedNpc(const Settings& saved) const;
    [[nodiscard]] bool NpcDirty(const Settings& saved, const std::string& key) const;
    // Edits one character's settings: `bones` is null for an NPC.
    using SwitchChange = std::function<void(std::vector<MorphSetting>& morphs, GenitalBones* bones)>;
    // For the switches that work without Apply. Other unsaved edits stay unsaved.
    void ApplySwitch(const std::string& npcKey, SwitchChange toDraft, SwitchChange toSaved, std::string action);
    void SwitchBones(bool on);
    void SwitchAllMorphs(const std::string& npcKey, bool on);
    void ApplyPlayer();
    void DiscardPlayer(const Settings& saved);
    void ApplyNpc(const std::string& key);
    void DiscardNpc(const Settings& saved, const std::string& key);

    void DrawPresets(const Settings& saved);
    bool DrawPresetChoice(const char* id, std::string& value);
    void RefreshPresetList();
    [[nodiscard]] const NpcSetting* PresetNpc(const Settings& saved) const;

    static inline DebugMenu* instance_{ nullptr };

    SettingsStore& settings_;
    LengthController& controller_;
    NpcController& npcs_;
    ClassicMenu classic_;
    bool registered_{ false };
    bool classicActive_{ false };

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
    Settings draft_;
    Settings committedDraft_;
    std::array<char, 128> newMorphName_{};
    bool draftReady_{ false };
    std::unordered_map<std::string, NpcDraft> npcDrafts_;
    std::string selectedNpc_;
    std::string presetTarget_;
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
    std::atomic<bool> draftStale_{ false };
    std::atomic<bool> npcDraftsStale_{ false };
    std::atomic<bool> undoStale_{ false };
    std::atomic<bool> saveFailed_{ false };
    mutable std::mutex sharedLock_;
    std::vector<std::string> staleNpcKeys_;
    std::string selectNpc_;
    std::string lastAction_;
    std::string npcMessage_;
};
}
