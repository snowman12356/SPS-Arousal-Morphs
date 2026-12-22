#include "PCH.h"

#include "NpcController.h"

#include "Concealment.h"
#include "MorphController.h"
#include "Presets.h"
#include "SPSBridge.h"

namespace SPSArousalMorphs {
namespace {
using namespace std::chrono_literals;
constexpr auto kTickInterval = 100ms;
// The first scene answer for an actor takes about a second. If SPS still has
// none after this, carry on from arousal instead of waiting indefinitely.
constexpr auto kSceneAnswerTimeout = 5s;
constexpr auto kConcealedReadInterval = 500ms;
constexpr float kExtensionEpsilon = 0.001F;

RE::FormID ResolveFormID(const NpcSetting& npc)
{
    if (npc.runtime) {
        // Full form ID of a game-created reference, valid in this save only.
        return npc.localFormID;
    }
    auto* data = RE::TESDataHandler::GetSingleton();
    return data ? data->LookupFormID(npc.localFormID, npc.plugin) : 0;
}
}

NpcController::State& NpcController::StateFor(const NpcSetting& npc)
{
    auto& state = states_[npc.Key()];
    if (!state.resolved) {
        state.resolved = true;
        state.formID = ResolveFormID(npc);
        if (state.formID == 0) {
            logger::warn("NPC {} ({}:{:08X}) was not found in this load order",
                npc.name, npc.plugin, npc.localFormID);
        }
    }
    return state;
}

void NpcController::BeginGameSession()
{
    states_.clear();
    lastLoggedText_.clear();
    {
        std::scoped_lock guard(statusLock_);
        statuses_.clear();
    }
    lastTick_ = Clock::now();
    ReconcileOwnedMorphs(settings_.Snapshot());
}

void NpcController::EndGameSession()
{
    // SKEE keeps NPC morphs in the save, so there is nothing to clear here.
    states_.clear();
    std::scoped_lock guard(statusLock_);
    statuses_.clear();
}

void NpcController::OnSettingsChanged()
{
    ReconcileOwnedMorphs(settings_.Snapshot());
}

void NpcController::ReconcileOwnedMorphs(const Settings& settings)
{
    std::unordered_set<RE::FormID> keep;
    std::unordered_set<std::string> configured;
    const auto presetGeneration = Presets::Generation();
    if (settings.enabled) {
        for (const auto& npc : settings.npcs) {
            if (!npc.enabled) {
                continue;
            }
            auto& state = StateFor(npc);
            configured.insert(npc.Key());
            if (state.formID != 0 && (!npc.morphs.empty() || npc.bulge.enabled || npc.presets.enabled)) {
                keep.insert(state.formID);
            }
            const bool presetsChanged = state.appliedPresets != npc.presets ||
                (npc.presets.enabled && state.appliedPresetGeneration != presetGeneration);
            if (state.appliedMorphs != npc.morphs || state.appliedBulge != npc.bulge || presetsChanged) {
                if ((!state.appliedMorphs.empty() || state.appliedBulge.enabled || state.appliedPresets.enabled) &&
                    state.formID != 0) {
                    morphs_.ClearActorMorphs(state.formID);
                }
                state.appliedMorphs = npc.morphs;
                state.appliedBulge = npc.bulge;
                state.appliedPresets = npc.presets;
                state.appliedPresetGeneration = presetGeneration;
                state.nextConcealedRead = {};
                state.snapToTarget = true;
            }
        }
    }
    morphs_.ClearOwnedMorphsExcept(keep);
    const auto notConfigured = [&configured](const auto& item) {
        return !configured.contains(item.first);
    };
    std::erase_if(states_, notConfigured);
    std::erase_if(lastLoggedText_, notConfigured);

    std::scoped_lock guard(statusLock_);
    std::erase_if(statuses_, notConfigured);
    if (!settings.enabled) {
        for (const auto& npc : settings.npcs) {
            statuses_[npc.Key()].state = "The mod is off";
        }
    }
}

void NpcController::Tick()
{
    const auto now = Clock::now();
    if (now - lastTick_ < kTickInterval) {
        return;
    }
    const float elapsed = std::clamp(std::chrono::duration<float>(now - lastTick_).count(), 0.0F, 0.25F);
    lastTick_ = now;

    const auto settings = settings_.Snapshot();
    sceneMode_ = settings.sceneMode;
    readInterval_ = std::chrono::milliseconds(static_cast<std::int64_t>(settings.npcReadSeconds * 1000.0F));
    for (const auto& npc : settings.npcs) {
        Process(npc, elapsed, now);
    }
}

void NpcController::Process(const NpcSetting& npc, float elapsed, Clock::time_point now)
{
    const auto key = npc.Key();
    if (!npc.enabled) {
        Publish(key, State{}, "Disabled");
        return;
    }
    auto& state = StateFor(npc);
    if (!sps_.HasActorReadback()) {
        Publish(key, state, "Needs SPS with API V3");
        return;
    }
    if (state.formID == 0) {
        Publish(key, state, "Not found in this load order");
        return;
    }
    if (npc.morphs.empty() && !npc.bulge.enabled && !npc.presets.enabled) {
        Publish(key, state, "No valid morphs configured");
        return;
    }

    auto* actor = RE::TESForm::LookupByID<RE::Actor>(state.formID);
    if (!actor || !actor->Is3DLoaded() || !actor->Get3D()) {
        state.loaded = false;
        state.snapToTarget = true;
        state.preSceneTarget.reset();
        state.hasArousal = false;
        state.sceneKnown = false;
        state.role = SPS::API::SceneRole::Unknown;
        state.roleUnsupported = false;
        Publish(key, state, "Not loaded nearby");
        return;
    }
    if (!state.loaded) {
        state.loaded = true;
        state.loadedAt = now;
        state.nextRead = now;
    }

    if (now >= state.nextRead) {
        state.nextRead = now + readInterval_;
        float arousal = 0.0F;
        if (sps_.ReadActorArousal(state.formID, arousal) == SPS::API::Result::Success) {
            state.arousal = std::clamp(arousal, 0.0F, 100.0F);
            state.hasArousal = true;
        }
        bool inScene = false;
        if (sps_.ReadActorInScene(state.formID, inScene) == SPS::API::Result::Success) {
            state.inScene = inScene;
            state.sceneKnown = true;
        }
        // NotReady while SPS is still asking; keep the last answer until then.
        auto role = SPS::API::SceneRole::Unknown;
        if (state.inScene &&
            sps_.ReadActorSceneRole(state.formID, role) == SPS::API::Result::Success) {
            state.role = role;
        } else if (!state.inScene) {
            state.role = SPS::API::SceneRole::Unknown;
        }
        state.roleUnsupported = state.inScene && sps_.IsRoleUnsupported(state.formID);
    }

    const bool inScene = state.sceneKnown && state.inScene;
    const bool sceneSettled = state.sceneKnown || now - state.loadedAt >= kSceneAnswerTimeout;
    if (!inScene && !state.hasArousal) {
        Publish(key, state, "Waiting for arousal from SPS");
        return;
    }
    if (!sceneSettled) {
        Publish(key, state, "Waiting for scene status from SPS");
        return;
    }

    const char* text = "Retracted";
    // With SPS V5 a scene holds full extension only while this NPC penetrates;
    // in any other stage it keeps the length it had before the scene. Older SPS
    // reports no NPC role, so every scene holds full extension.
    // Settings::sceneMode can override that (always full, or always pre-scene length).
    const bool sceneHoldsFull = inScene &&
        (sceneMode_ == kSceneAlwaysExtended ||
            (sceneMode_ == kSceneFollowRole &&
                (!sps_.HasActorSceneRole() || state.role == SPS::API::SceneRole::Penetrating ||
                    state.roleUnsupported)));
    if (inScene && !sceneHoldsFull && !state.hasArousal && !state.preSceneTarget) {
        Publish(key, state, "Waiting for arousal from SPS");
        return;
    }
    float arousalTarget = 0.0F;
    if (state.hasArousal) {
        if (state.arousal >= npc.fullyExtendedArousal) {
            arousalTarget = 1.0F;
            text = "Fully extended";
        } else if (state.arousal <= npc.startGrowingArousal) {
            arousalTarget = 0.0F;
        } else {
            arousalTarget = std::clamp(
                (state.arousal - npc.startGrowingArousal) /
                    (npc.fullyExtendedArousal - npc.startGrowingArousal),
                0.0F, 1.0F);
            text = "Progressive growth";
        }
    }
    if (!inScene) {
        state.preSceneTarget = arousalTarget;
    }
    if (sceneHoldsFull) {
        state.targetExtension = 1.0F;
        text = "Scene active - held fully extended";
    } else if (inScene) {
        state.targetExtension = state.preSceneTarget.value_or(arousalTarget);
        text = "Scene active - not penetrating, holding pre-scene length";
    } else {
        state.targetExtension = arousalTarget;
    }

    if (!npc.bulge.enabled) {
        state.concealed = false;
        state.concealedPending = false;
    } else if (now >= state.nextConcealedRead) {
        state.nextConcealedRead = now + kConcealedReadInterval;
        const bool concealed = IsConcealed(actor);
        state.concealedPending |= concealed != state.concealed;
        state.concealed = concealed;
    }
    state.weight = Presets::WeightOf(actor);
    const auto presetMorphs = Presets::MorphsFor(npc.presets, state.weight);
    const auto morphs = EffectiveMorphs(
        npc.morphs, presetMorphs, npc.presets.replaceList, npc.bulge, state.concealed);

    if (state.snapToTarget) {
        // The save can hold sliders that have left the list since it was made, so
        // the first write replaces everything under the addon's key.
        if (morphs_.ReplaceActorMorphs(actor, morphs, state.targetExtension)) {
            state.currentExtension = state.targetExtension;
            state.concealedPending = false;
            state.snapToTarget = false;
            state.writtenMorphs = morphs;
            logger::info("NPC {} morphs written at {:.0f}% extension (arousal {:.1f}, in scene {})",
                npc.name, state.targetExtension * 100.0F, state.arousal, inScene);
            morphs_.LogActorDiagnostics(actor, morphs);
        } else {
            logger::warn("NPC {}: RaceMenu rejected the morph write", npc.name);
        }
    } else {
        const float difference = state.targetExtension - state.currentExtension;
        if (std::abs(difference) > kExtensionEpsilon) {
            const float duration = difference > 0.0F ? npc.extensionSeconds : npc.retractionSeconds;
            float next = state.currentExtension +
                std::copysign(std::min(std::abs(difference), elapsed / duration), difference);
            if (std::abs(state.targetExtension - next) <= kExtensionEpsilon) {
                next = state.targetExtension;
            }
            if (morphs_.ApplyActorMorphs(actor, morphs, next)) {
                state.currentExtension = next;
                state.concealedPending = false;
                state.writtenMorphs = morphs;
            }
        } else if ((state.concealedPending || morphs != state.writtenMorphs) &&
            morphs_.ApplyActorMorphs(actor, morphs, state.currentExtension)) {
            state.concealedPending = false;
            state.writtenMorphs = morphs;
        }
    }
    Publish(key, state, text);
}

void NpcController::Publish(const std::string& key, const State& state, const char* text)
{
    if (auto& logged = lastLoggedText_[key]; logged != text) {
        logged = text;
        logger::info("NPC {} state: {}", key, text);
    }

    NpcStatus status;
    status.state = text;
    status.hasArousal = state.hasArousal;
    status.arousal = state.arousal;
    status.inScene = state.sceneKnown && state.inScene;
    status.currentExtension = state.currentExtension;
    status.targetExtension = state.targetExtension;
    status.concealed = state.concealed;
    status.weight = state.weight;
    std::scoped_lock guard(statusLock_);
    statuses_[key] = status;
}

std::optional<NpcStatus> NpcController::Status(const std::string& key) const
{
    std::scoped_lock guard(statusLock_);
    const auto found = statuses_.find(key);
    return found != statuses_.end() ? std::optional<NpcStatus>(found->second) : std::nullopt;
}
}
