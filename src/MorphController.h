#pragma once

#include "SKEEAPI.h"
#include "Settings.h"

namespace SPSArousalMorphs {
class MorphController {
public:
    void Connect(SKEE::IInterfaceMap* interfaceMap);
    bool ApplyMorphs(const std::vector<MorphSetting>& morphs, float extension);
    void ClearOwnedMorphs();
    void ApplyPlayerBones(const GenitalBones& bones, float growth, float weight);

    // NPC variants. Game thread only, like everything that writes morphs.
    bool ApplyActorMorphs(RE::Actor* actor, const std::vector<MorphSetting>& morphs, float extension);
    bool ReplaceActorMorphs(RE::Actor* actor, const std::vector<MorphSetting>& morphs, float extension);
    void ClearActorMorphs(RE::FormID formID);
    void LogActorDiagnostics(RE::Actor* actor, const std::vector<MorphSetting>& morphs);
    void ClearOwnedMorphsExcept(const std::unordered_set<RE::FormID>& keep);

    [[nodiscard]] bool IsApplied() const { return applied_.load(); }

private:
    struct BoneWrite {
        GenitalBones bones;
        float growth{ 0.0F };
        float weight{ 0.0F };
        bool female{ false };

        bool operator==(const BoneWrite&) const = default;
    };

    bool WriteMorphs(RE::Actor* actor, const std::vector<MorphSetting>& morphs, float extension);
    void ClearKeyFrom(RE::TESObjectREFR* actor);

    SKEE::IBodyMorphInterface* bodyMorph_{ nullptr };
    SKEE::INiTransformInterface* transforms_{ nullptr };
    void WriteBones(RE::Actor* actor, const GenitalBones* bones, float growth, float weight);
    // Angles last written per view and node. RaceMenu's readback is not exact
    // near 90 degrees, so changes are detected against these.
    std::map<std::pair<bool, std::string>, std::array<float, 3>> writtenAngles_;
    std::optional<BoneWrite> lastBones_;
    std::chrono::steady_clock::time_point lastBonesAt_{};
    std::atomic<bool> applied_{ false };
    std::atomic<bool> applicationErrorLogged_{ false };
};
}
