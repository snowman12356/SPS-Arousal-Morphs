#pragma once

namespace SPSArousalMorphs {
inline bool IsBlank(std::string_view value)
{
    return value.find_first_not_of(" \t\r\n") == std::string_view::npos;
}

// RaceMenu compares slider names without case.
inline bool SameName(const std::string& a, const std::string& b)
{
    return _stricmp(a.c_str(), b.c_str()) == 0;
}

struct MorphSetting {
    std::string name{ "Penis_Length" };
    float retractedValue{ -0.50F };
    float extendedValue{ 0.0F };
    bool enabled{ true };
    bool overridesPresets{ false };
    float startAt{ 0.0F };
    float endAt{ 100.0F };

    bool operator==(const MorphSetting&) const = default;
};

// The genital bones, shaped the way SOS Grower - Extended does it: each part
// has a value reached at full arousal and one reached at full weight. Scales are
// multiplied together and 1 is normal; length and angles are added and 0 is
// normal.
struct BoneValues {
    float size{ 1.0F };
    float thickness{ 1.0F };
    float length{ 0.0F };
    float yaw{ 0.0F };
    float pitch{ 0.0F };
    float roll{ 0.0F };

    bool operator==(const BoneValues&) const = default;
};

struct BonePart {
    BoneValues low;
    BoneValues high;    // Reached at or above the end of growth. INI keys "Arousal*", as before.
    BoneValues weight;
    float startAt{ 0.0F };
    float endAt{ 100.0F };

    bool operator==(const BonePart&) const = default;
};

struct BonePartInfo {
    const char* key;
    const char* label;
    const char* node;
    const char* cme;
};

inline constexpr std::array<BonePartInfo, 10> kBoneParts{ {
    { "Base", "Genitals base", "NPC GenitalsBase [GenBase]", nullptr },
    { "Scrotum", "Scrotum", "NPC GenitalsScrotum [GenScrot]", nullptr },
    { "LeftScrotum", "Left scrotum", "NPC L GenitalsScrotum [LGenScrot]", nullptr },
    { "RightScrotum", "Right scrotum", "NPC R GenitalsScrotum [RGenScrot]", nullptr },
    { "Genitals1", "Genitals 1", "NPC Genitals01 [Gen01]", "CME Genitals01 [Gen01]" },
    { "Genitals2", "Genitals 2", "NPC Genitals02 [Gen02]", "CME Genitals02 [Gen02]" },
    { "Genitals3", "Genitals 3", "NPC Genitals03 [Gen03]", "CME Genitals03 [Gen03]" },
    { "Genitals4", "Genitals 4", "NPC Genitals04 [Gen04]", "CME Genitals04 [Gen04]" },
    { "Genitals5", "Genitals 5", "NPC Genitals05 [Gen05]", "CME Genitals05 [Gen05]" },
    { "Genitals6", "Genitals 6", "NPC Genitals06 [Gen06]", nullptr },
} };

struct GenitalBones {
    bool enabled{ true };
    float weightLimit{ 100.0F };
    std::array<BonePart, kBoneParts.size()> parts{};

    bool operator==(const GenitalBones&) const = default;
    [[nodiscard]] bool Active() const
    {
        if (!enabled) {
            return false;
        }
        for (const auto& part : parts) {
            if (part.low != BoneValues{} || part.high != BoneValues{} || part.weight != BoneValues{}) {
                return true;
            }
        }
        return false;
    }
};

inline constexpr float kMinimumBoneScale = 0.05F;
inline constexpr float kMaximumBoneScale = 5.0F;
inline constexpr float kMaximumBoneOffset = 10.0F;
inline constexpr float kMaximumBoneAngle = 90.0F;
inline constexpr float kMinimumWeightLimit = 50.0F;

// A bulge slider on the outfit, driven only while SOS conceals the penis. Kept
// apart from the morph list because those are driven whatever is worn.
struct BulgeSetting {
    bool enabled{ false };
    std::string name{ "Penis_Bulge" };
    float softValue{ 0.20F };
    float erectValue{ 0.80F };

    bool operator==(const BulgeSetting&) const = default;
};

struct PresetPair {
    bool enabled{ false };
    std::string soft;
    std::string erect;
    std::vector<std::string> ignored;
    bool replaceList{ false };

    bool operator==(const PresetPair&) const = default;
};

inline constexpr std::size_t kMaximumIgnoredSliders = 128;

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
    [[nodiscard]] std::string DisplayName() const { return name.empty() ? std::string("Unnamed") : name; }
    bool operator==(const NpcSetting&) const = default;
};

inline constexpr std::size_t kMaximumNpcs = 32;
inline constexpr std::size_t kMaximumMorphs = 32;
inline constexpr float kMaximumStartAt = 90.0F;
inline constexpr float kMinimumStartEndGap = 5.0F;

enum SceneMode : int {
    kSceneFollowRole = 0,
    kSceneAlwaysExtended = 1,
    kSceneKeepLength = 2        // keep the length from just before the scene
};

struct Settings {
    bool enabled{ false };
    bool smpHold{ true };
    int sceneMode{ kSceneFollowRole };
    float npcReadSeconds{ 1.0F };
    float playerUpdateSeconds{ 0.05F };
    float startGrowingArousal{ 20.0F };
    float fullyExtendedArousal{ 60.0F };
    float extensionSeconds{ 3.0F };
    float retractionSeconds{ 3.0F };
    std::vector<MorphSetting> morphs{ MorphSetting{} };
    BulgeSetting bulge;
    PresetPair presets;
    GenitalBones bones;
    std::vector<NpcSetting> npcs;

    bool operator==(const Settings&) const = default;
};

[[nodiscard]] inline const NpcSetting* FindNpc(const Settings& settings, std::string_view key)
{
    const auto found = std::find_if(settings.npcs.begin(), settings.npcs.end(),
        [key](const NpcSetting& npc) { return npc.Key() == key; });
    return found == settings.npcs.end() ? nullptr : &*found;
}

class SettingsStore {
public:
    void Load();
    bool UpdateAndSave(Settings value);
    [[nodiscard]] Settings Snapshot() const;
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
