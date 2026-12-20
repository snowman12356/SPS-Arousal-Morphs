#pragma once

namespace SPSArousalMorphs {
struct MorphSetting {
    std::string name{ "Penis_Length" };
    float retractedValue{ -0.50F };
    float extendedValue{ 0.0F };
    bool enabled{ true };
    bool overridesPresets{ false };  // Still drives when presets turn the list off.

    bool operator==(const MorphSetting&) const = default;
};

// A bulge slider on the outfit, driven only while SOS conceals the penis. Kept
// apart from the morph list because those are driven whatever is worn.
struct BulgeSetting {
    bool enabled{ false };
    std::string name{ "Penis_Bulge" };
    float softValue{ 0.20F };
    float erectValue{ 0.80F };

    bool operator==(const BulgeSetting&) const = default;
};

// Two BodySlide presets, soft and erect, whose differing sliders are driven
// by arousal (see Presets.h). Names are preset names, not file names.
struct PresetPair {
    bool enabled{ false };
    std::string soft;
    std::string erect;
    std::vector<std::string> ignored;  // Slider names left alone.
    bool replaceList{ false };         // The slider list is off; only the presets drive.

    bool operator==(const PresetPair&) const = default;
};

inline constexpr std::size_t kMaximumIgnoredSliders = 128;

// The morphs to write now: the list, then the preset sliders whose names are not
// switched on in the list (with replaceList the whole list is off), then, when the bulge is on, its slider. The bulge entry is
// disabled while not concealed, which makes the writer clear it. It replaces an
// entry of the same name.
[[nodiscard]] std::vector<MorphSetting> EffectiveMorphs(const std::vector<MorphSetting>& morphs,
    const std::vector<MorphSetting>& presetMorphs, bool replaceList, const BulgeSetting& bulge, bool concealed);

// Stored as plugin plus local form ID because the INI is shared by every save
// and raw form IDs change with the load order. A runtime-created reference
// (form ID 0xFF......) has no plugin; its full form ID is only valid in the save
// that created it, so it is kept in that save's SKSE cosave and never in the INI.
struct NpcSetting {
    std::string plugin;
    std::uint32_t localFormID{ 0 };
    bool runtime{ false };
    std::string name;
    bool enabled{ true };
    float startGrowingArousal{ 20.0F };
    float fullyExtendedArousal{ 60.0F };
    float extensionSeconds{ 3.0F };
    float retractionSeconds{ 3.0F };
    std::vector<MorphSetting> morphs;
    BulgeSetting bulge;
    // Not stored for runtime NPCs: their cosave records predate presets.
    PresetPair presets;

    [[nodiscard]] std::string Key() const
    {
        return runtime ? std::format("runtime|{:08X}", localFormID)
                       : std::format("{}|{:08X}", plugin, localFormID);
    }
    bool operator==(const NpcSetting&) const = default;
};

inline constexpr std::size_t kMaximumNpcs = 32;
inline constexpr std::size_t kMaximumMorphs = 32;

// What the sliders do while SexLab/OStim has an actor in a scene. Stored as an
// int in the INI ([General] SceneMode) so the menu can bind it to radio buttons.
enum SceneMode : int {
    kSceneFollowRole = 0,       // full only while penetrating (default; old SPS: always full)
    kSceneAlwaysExtended = 1,   // full for the whole scene
    kSceneKeepLength = 2        // keep the length from just before the scene
};

struct Settings {
    bool enabled{ false };
    bool smpHold{ true };
    int sceneMode{ kSceneFollowRole };
    // How often NPC arousal is read from SPS. INI only ([General] NpcReadSeconds).
    float npcReadSeconds{ 1.0F };
    // How often your own morphs are updated. INI only ([General] PlayerUpdateSeconds).
    float playerUpdateSeconds{ 0.05F };
    float startGrowingArousal{ 20.0F };
    float fullyExtendedArousal{ 60.0F };
    float extensionSeconds{ 3.0F };
    float retractionSeconds{ 3.0F };
    std::vector<MorphSetting> morphs{ MorphSetting{} };
    BulgeSetting bulge;
    PresetPair presets;
    std::vector<NpcSetting> npcs;

    bool operator==(const Settings&) const = default;
};

class SettingsStore {
public:
    void Load();
    bool UpdateAndSave(Settings value);
    [[nodiscard]] Settings Snapshot() const;
    // Runtime-created NPCs live in the per-save cosave, not the INI. Save writes
    // nothing when there are none.
    void SaveCosave(const SKSE::SerializationInterface* intfc) const;
    void LoadCosave(const SKSE::SerializationInterface* intfc);
    void RevertCosave();

private:
    static Settings Normalize(Settings value);
    bool Save(const Settings& value) const;

    mutable std::mutex lock_;
    Settings value_;
};
}
