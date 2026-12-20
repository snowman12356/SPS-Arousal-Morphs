#pragma once

#include "SPSAPI.h"
#include "Settings.h"

namespace SPSArousalMorphs {
class MorphController;
class SPSBridge;

struct NpcStatus {
    const char* state{ "Waiting for a loaded game" };
    bool hasArousal{ false };
    float arousal{ 0.0F };
    bool inScene{ false };
    float currentExtension{ 0.0F };
    float targetExtension{ 0.0F };
    bool concealed{ false };
    float weight{ -1.0F };  // From the NPC record; -1 until the NPC was seen loaded.
};

// Drives the morphs of NPCs added through the menu. Everything except Status
// runs on the SKSE task thread. NPCs make no physics requests.
class NpcController {
public:
    NpcController(SPSBridge& sps, MorphController& morphs, SettingsStore& settings) :
        sps_(sps), morphs_(morphs), settings_(settings) {}

    void BeginGameSession();
    void EndGameSession();
    void OnSettingsChanged();
    void Tick();

    [[nodiscard]] std::optional<NpcStatus> Status(const std::string& key) const;

private:
    using Clock = std::chrono::steady_clock;

    struct State {
        bool resolved{ false };
        RE::FormID formID{ 0 };
        bool loaded{ false };
        bool snapToTarget{ true };
        bool hasArousal{ false };
        float arousal{ 0.0F };
        bool sceneKnown{ false };
        bool inScene{ false };
        SPS::API::SceneRole role{ SPS::API::SceneRole::Unknown };
        bool roleUnsupported{ false };
        float currentExtension{ 0.0F };
        float targetExtension{ 0.0F };
        std::optional<float> preSceneTarget;
        Clock::time_point loadedAt{};
        Clock::time_point nextRead{};
        std::vector<MorphSetting> appliedMorphs;
        BulgeSetting appliedBulge;
        PresetPair appliedPresets;
        std::uint64_t appliedPresetGeneration{ 0 };
        float weight{ -1.0F };
        // The morph list written last; a different one (weight changed, presets
        // read again) is written even when the extension did not move.
        std::vector<MorphSetting> writtenMorphs;
        // Whether SOS conceals this NPC; only read while its bulge is on.
        bool concealed{ false };
        bool concealedPending{ false };
        Clock::time_point nextConcealedRead{};
    };

    State& StateFor(const NpcSetting& npc);
    void Process(const NpcSetting& npc, float elapsed, Clock::time_point now);
    void Publish(const std::string& key, const State& state, const char* text);
    void ReconcileOwnedMorphs(const Settings& settings);

    SPSBridge& sps_;
    MorphController& morphs_;
    SettingsStore& settings_;
    // Settings::sceneMode from the latest Tick, read by Process on the same thread.
    int sceneMode_{ kSceneFollowRole };
    // Settings::npcReadSeconds from the latest Tick.
    std::chrono::milliseconds readInterval_{ 1000 };
    std::unordered_map<std::string, State> states_;
    Clock::time_point lastTick_{};
    std::unordered_map<std::string, std::string> lastLoggedText_;

    mutable std::mutex statusLock_;
    std::unordered_map<std::string, NpcStatus> statuses_;
};
}
