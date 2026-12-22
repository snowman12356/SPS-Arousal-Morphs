#include "PCH.h"

#include "LengthController.h"

#include "Concealment.h"
#include "MorphController.h"
#include "NpcController.h"
#include "Presets.h"
#include "SPSBridge.h"

namespace SPSArousalMorphs {
namespace {
using namespace std::chrono_literals;
constexpr auto kTickInterval = 50ms;
constexpr float kExtensionEpsilon = 0.001F;
// Every write makes RaceMenu replace the mesh data, and Soft Body Physics then
// builds its whole body again (about a second, seen as a twitch). Arousal that
// creeps by a fraction of a point must not cause that every few seconds.
constexpr float kMinimumMove = 0.05F;
constexpr float kFullyRetracted = 0.0F;
constexpr float kFullyExtended = 1.0F;
constexpr auto kSMPReleaseSettleDelay = 200ms;
constexpr auto kConcealedReadInterval = 500ms;
}

void LengthController::StartWorker()
{
    if (workerStarted_.exchange(true)) {
        return;
    }
    worker_ = std::jthread([this](std::stop_token stop) { Run(stop); });
}

void LengthController::BeginGameSession()
{
    sps_.ReleaseSMPHold();
    ++generation_;
    taskQueued_ = false;
    gameReady_ = true;
    currentExtension_ = kFullyExtended;
    targetExtension_ = kFullyExtended;
    preSceneTarget_.reset();
    concealed_ = false;
    concealedPending_ = false;
    nextConcealedRead_ = {};
    lastTick_ = std::chrono::steady_clock::now();
    fullyExtendedSince_.reset();
    lastLoggedState_ = LengthState::Disabled;
    drivesShape_ = false;
    moving_ = false;
    morphs_.ClearOwnedMorphs();
    npcs_.BeginGameSession();

    const auto settings = settings_.Snapshot();
    Publish(settings.enabled ? LengthState::WaitingForSPS : LengthState::Disabled,
        false, 0.0F);
    if (settings.enabled) {
        logger::info("Addon enabled for the new game session; waiting for SPS live data");
    }
}

void LengthController::EndGameSession()
{
    gameReady_ = false;
    ++generation_;
    taskQueued_ = false;
    sps_.ReleaseSMPHold();
    fullyExtendedSince_.reset();
    morphs_.ClearOwnedMorphs();
    npcs_.EndGameSession();
    currentExtension_ = kFullyExtended;
    targetExtension_ = kFullyExtended;
    preSceneTarget_.reset();
    Publish(settings_.Snapshot().enabled ? LengthState::WaitingForGame : LengthState::Disabled,
        false, 0.0F);
}

void LengthController::OnSettingsChanged()
{
    const auto settings = settings_.Snapshot();
    morphs_.ClearOwnedMorphs();
    npcs_.OnSettingsChanged();
    fullyExtendedSince_.reset();
    if (!settings.enabled) {
        ++generation_;
        sps_.ReleaseSMPHold();
        currentExtension_ = kFullyExtended;
        targetExtension_ = kFullyExtended;
        preSceneTarget_.reset();
        lastLoggedState_ = LengthState::Disabled;
        Publish(LengthState::Disabled, false, 0.0F);
        logger::info("Addon disabled; its BodyMorph source was cleared");
        return;
    }

    lastTick_ = std::chrono::steady_clock::now();
    logger::info(
        "Addon enabled/settings applied: starts growing at {:.0f}, fully extended at {:.0f}, extension {:.1f}s, retraction {:.1f}s, morphs={}",
        settings.startGrowingArousal, settings.fullyExtendedArousal,
        settings.extensionSeconds, settings.retractionSeconds, settings.morphs.size());
    if (!gameReady_) {
        Publish(LengthState::WaitingForGame, false, 0.0F);
    }
}

void LengthController::ConnectEvents()
{
    if (!eventsConnected_) {
        eventsConnected_ = sps_.RegisterActorEvents(&LengthController::OnSPSEvent, this);
    }
}

void __cdecl LengthController::OnSPSEvent(const SPS::API::ActorEvent* event, void* userData)
{
    if (!event || !userData || event->size < sizeof(SPS::API::ActorEvent) ||
        event->actorFormID != SPS::API::kPlayerFormID ||
        event->kind != SPS::API::ActorEventKind::ArousalChanged || !event->arousalValid) {
        return;
    }
    static_cast<LengthController*>(userData)->HandleArousalEvent(event->arousal, event->inScene != 0);
}

void LengthController::HandleArousalEvent(float arousal, bool inScene)
{
    // Runs on the game thread before SPS evaluates this arousal value, so an
    // SMP hold taken here is in place before SPS could start its CBPC rise.
    // Tick handles everything else, including the release.
    if (!gameReady_.load() || inScene) {
        return;
    }
    const auto settings = settings_.Snapshot();
    if (!settings.enabled || !settings.smpHold || !drivesShape_) {
        return;
    }
    float erectThreshold = 0.0F;
    if (sps_.ReadErectThreshold(erectThreshold) != SPS::API::Result::Success ||
        arousal < erectThreshold) {
        return;
    }
    if (currentExtension_ < kFullyExtended - kExtensionEpsilon) {
        sps_.HoldSMP();
    }
}

void LengthController::QueueSettingsChanged()
{
    auto* tasks = SKSE::GetTaskInterface();
    if (!tasks) {
        logger::warn("SKSE task interface unavailable; applying settings change directly");
        OnSettingsChanged();
        return;
    }
    tasks->AddTask([this]() { OnSettingsChanged(); });
}

void LengthController::ScanPresets()
{
    Presets::ScanAsync([this](const Presets::ScanResult& result) {
        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([this, result]() {
                logger::info("Read {} BodySlide preset(s) and {} slider set(s); {} slider set(s) named by presets "
                             "were not found",
                    result.presets, result.sets, result.missingSets);
                // Clears and rewrites every morph, so sliders that no longer
                // differ between the presets lose their old value. Nothing to
                // rewrite when no preset pair is on.
                if (Presets::AnyEnabled(settings_.Snapshot())) {
                    OnSettingsChanged();
                }
            });
        }
    });
}

bool LengthController::SpsApiFound() const
{
    return sps_.IsFound();
}

LengthStatus LengthController::Status() const
{
    std::scoped_lock guard(statusLock_);
    return status_;
}

const char* LengthController::StateName(LengthState state)
{
    switch (state) {
    case LengthState::Disabled: return "Disabled";
    case LengthState::WaitingForGame: return "Waiting for a loaded game";
    case LengthState::WaitingForSPS: return "Waiting for SPS live data";
    case LengthState::WaitingForPlayer: return "Waiting for the player body";
    case LengthState::NoMorphs: return "No valid morphs configured";
    case LengthState::Retracted: return "Retracted - waiting to grow";
    case LengthState::GrowthRange: return "Progressive growth";
    case LengthState::FullLength: return "Fully extended arousal reached";
    case LengthState::SceneExtended: return "Scene active - held fully extended";
    case LengthState::SceneFollowingArousal: return "Scene active - not penetrating, holding pre-scene length";
    default: return "Unknown";
    }
}

void LengthController::Run(std::stop_token stop)
{
    std::chrono::milliseconds interval = kTickInterval;
    while (!stop.stop_requested()) {
        std::this_thread::sleep_for(interval);
        if (stop.stop_requested()) {
            return;
        }
        const auto settings = settings_.Snapshot();
        interval = std::chrono::milliseconds(
            static_cast<std::int64_t>(settings.playerUpdateSeconds * 1000.0F));
        if (gameReady_.load() && settings.enabled) {
            QueueTick();
        }
    }
}

void LengthController::QueueTick()
{
    if (taskQueued_.exchange(true)) {
        return;
    }
    const auto generation = generation_.load();
    auto* tasks = SKSE::GetTaskInterface();
    if (!tasks) {
        taskQueued_ = false;
        return;
    }
    tasks->AddTask([this, generation]() {
        if (generation == generation_.load()) {
            Tick(generation);
            if (gameReady_.load() && settings_.Snapshot().enabled) {
                npcs_.Tick();
            }
        }
        taskQueued_ = false;
    });
}

void LengthController::UpdateConcealed(
    const BulgeSetting& bulge, std::chrono::steady_clock::time_point now)
{
    if (!bulge.enabled) {
        concealed_ = false;
        concealedPending_ = false;
        nextConcealedRead_ = {};
        return;
    }
    if (now < nextConcealedRead_) {
        return;
    }
    nextConcealedRead_ = now + kConcealedReadInterval;
    const bool concealed = IsConcealed(RE::PlayerCharacter::GetSingleton());
    if (concealed != concealed_) {
        concealed_ = concealed;
        concealedPending_ = true;
        logger::info("Outfit is now {}; bulge {}", concealed ? "concealing" : "not concealing",
            concealed ? "shown" : "hidden");
    }
}

void LengthController::Tick(std::uint64_t generation)
{
    if (generation != generation_.load() || !gameReady_.load()) {
        return;
    }
    const auto settings = settings_.Snapshot();
    if (!settings.enabled) {
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    UpdateConcealed(settings.bulge, now);
    // RaceMenu keeps the body weight in the NPC record (PresetInterface sets
    // npc->weight). Read every tick, so a change made in RaceMenu re-blends the
    // preset sliders: a different morph list is written below.
    weight_ = Presets::WeightOf(RE::PlayerCharacter::GetSingleton());
    const auto presetMorphs = Presets::MorphsFor(settings.presets, weight_);
    const auto morphs = EffectiveMorphs(
        settings.morphs, presetMorphs, settings.presets.replaceList, settings.bulge, concealed_);
    const auto& bones = settings.bones;
    const bool hasBones = bones.Active();
    // A bulge on the outfit needs no physics hold.
    drivesShape_ = hasBones || std::any_of(morphs.begin(), morphs.end(), [&settings](const MorphSetting& morph) {
        return morph.enabled && !(settings.bulge.enabled && SameName(morph.name, settings.bulge.name));
    });
    if (morphs.empty() && !hasBones) {
        morphs_.ApplyPlayerBones(bones, currentExtension_, weight_ / 100.0F);
        sps_.ReleaseSMPHold();
        fullyExtendedSince_.reset();
        lastTick_ = std::chrono::steady_clock::now();
        Publish(LengthState::NoMorphs, false, 0.0F);
        LogStateChange(LengthState::NoMorphs, 0.0F, targetExtension_);
        return;
    }

    float arousal = 0.0F;
    float erectThreshold = 0.0F;
    if (!sps_.IsConnected() ||
        sps_.ReadArousal(arousal) != SPS::API::Result::Success ||
        sps_.ReadErectThreshold(erectThreshold) != SPS::API::Result::Success) {
        sps_.ReleaseSMPHold();
        fullyExtendedSince_.reset();
        lastTick_ = std::chrono::steady_clock::now();
        Publish(LengthState::WaitingForSPS, false, 0.0F);
        LogStateChange(LengthState::WaitingForSPS, 0.0F, targetExtension_);
        return;
    }

    arousal = std::clamp(arousal, 0.0F, 100.0F);
    erectThreshold = std::clamp(erectThreshold, 0.0F, 100.0F);
    LengthState state = LengthState::Retracted;

    const bool sceneActive = sps_.IsSceneControllingPlayer();
    // With SPS V4 a scene holds full extension only while the player
    // penetrates. In any other scene stage (receiving, or no role) the morph
    // stays at the length it had before the scene. Older SPS reports no role,
    // so every scene holds full extension.
    // Settings::sceneMode can override that: always full, or always the
    // pre-scene length.
    const bool sceneHoldsFull = sceneActive &&
        (settings.sceneMode == kSceneAlwaysExtended ||
            (settings.sceneMode == kSceneFollowRole &&
                (!sps_.HasSceneRole() ||
                    sps_.ReadPlayerSceneRole() == SPS::API::SceneRole::Penetrating ||
                    // Classic SexLab reports no role at all: hold full, as with older SPS.
                    sps_.IsRoleUnsupported(SPS::API::kPlayerFormID))));
    float arousalTarget = kFullyRetracted;
    if (arousal >= settings.fullyExtendedArousal) {
        arousalTarget = kFullyExtended;
        state = LengthState::FullLength;
    } else if (arousal <= settings.startGrowingArousal) {
        state = LengthState::Retracted;
    } else {
        arousalTarget = std::clamp(
            (arousal - settings.startGrowingArousal) /
                (settings.fullyExtendedArousal - settings.startGrowingArousal),
            0.0F, 1.0F);
        state = LengthState::GrowthRange;
    }
    if (!sceneActive) {
        preSceneTarget_ = arousalTarget;
    }
    if (sceneHoldsFull) {
        targetExtension_ = kFullyExtended;
        state = LengthState::SceneExtended;
    } else if (sceneActive) {
        // No pre-scene value (scene already running when the game loaded):
        // follow arousal until one exists.
        targetExtension_ = preSceneTarget_.value_or(arousalTarget);
        state = LengthState::SceneFollowingArousal;
    } else {
        targetExtension_ = arousalTarget;
    }

    // Rest at the current length until a real step is due. Both ends are always
    // reached, and a move that has started runs to its target.
    const float distance = std::abs(targetExtension_ - currentExtension_);
    const bool toEnd = targetExtension_ <= kFullyRetracted || targetExtension_ >= kFullyExtended;
    moving_ = distance > kExtensionEpsilon && (moving_ || toEnd || distance >= kMinimumMove);
    if (!moving_) {
        targetExtension_ = currentExtension_;
    }

    const bool spsWantsErectPhysics = arousal >= erectThreshold;
    const bool extensionWasIncomplete =
        targetExtension_ < kFullyExtended - kExtensionEpsilon ||
        currentExtension_ < kFullyExtended - kExtensionEpsilon;
    if (sceneActive || !settings.smpHold || !drivesShape_) {
        // SPS's scene decision owns physics; never request SMP over it.
        sps_.ReleaseSMPHold();
        fullyExtendedSince_.reset();
    } else if (spsWantsErectPhysics && extensionWasIncomplete) {
        sps_.HoldSMP();
        sps_.RefreshRiseHold();
    } else if (!spsWantsErectPhysics) {
        sps_.ReleaseSMPHold();
        fullyExtendedSince_.reset();
    }

    float elapsed = std::chrono::duration<float>(now - lastTick_).count();
    lastTick_ = now;
    elapsed = std::clamp(elapsed, 0.0F, 0.25F);

    const float difference = targetExtension_ - currentExtension_;
    if (std::abs(difference) > kExtensionEpsilon) {
        const float duration = difference > 0.0F ? settings.extensionSeconds : settings.retractionSeconds;
        const float step = elapsed / duration;
        float next = currentExtension_ +
            std::copysign(std::min(std::abs(difference), step), difference);
        if (std::abs(targetExtension_ - next) <= kExtensionEpsilon) {
            next = targetExtension_;
        }
        if (morphs_.ApplyMorphs(morphs, next)) {
            currentExtension_ = next;
            concealedPending_ = false;
            appliedMorphs_ = morphs;
        } else {
            state = LengthState::WaitingForPlayer;
        }
    } else {
        currentExtension_ = targetExtension_;
        if (!morphs_.IsApplied() || concealedPending_ || morphs != appliedMorphs_) {
            if (morphs_.ApplyMorphs(morphs, currentExtension_)) {
                concealedPending_ = false;
                appliedMorphs_ = morphs;
            } else {
                state = LengthState::WaitingForPlayer;
            }
        }
    }

    morphs_.ApplyPlayerBones(bones, currentExtension_, weight_ / 100.0F);

    const bool fullyExtended =
        targetExtension_ >= kFullyExtended - kExtensionEpsilon &&
        currentExtension_ >= kFullyExtended - kExtensionEpsilon;
    if (spsWantsErectPhysics && sps_.IsHoldingSMP()) {
        if (fullyExtended) {
            if (!fullyExtendedSince_) {
                fullyExtendedSince_ = now;
                logger::info("Full extension reached; holding SMP for {} ms before release",
                    kSMPReleaseSettleDelay.count());
            } else if (now - *fullyExtendedSince_ >= kSMPReleaseSettleDelay) {
                sps_.ReleaseSMPHold();
                fullyExtendedSince_.reset();
            }
        } else {
            fullyExtendedSince_.reset();
        }
    } else if (!sps_.IsHoldingSMP()) {
        fullyExtendedSince_.reset();
    }

    Publish(state, true, arousal, erectThreshold);
    LogStateChange(state, arousal, targetExtension_);
}

void LengthController::Publish(
    LengthState state, bool dataReady, float arousal, float erectThreshold)
{
    std::scoped_lock guard(statusLock_);
    status_.state = state;
    status_.dataReady = dataReady;
    status_.arousal = arousal;
    status_.erectThreshold = erectThreshold;
    status_.holdingSMP = sps_.IsHoldingSMP();
    status_.settlingBeforeRelease = fullyExtendedSince_.has_value();
    status_.currentExtension = currentExtension_;
    status_.targetExtension = targetExtension_;
    status_.concealed = concealed_;
    status_.weight = weight_;
}

void LengthController::LogStateChange(LengthState state, float arousal, float target)
{
    if (state == lastLoggedState_) {
        return;
    }
    lastLoggedState_ = state;
    if (state == LengthState::WaitingForSPS) {
        logger::info("Waiting for SPS live arousal and erect-threshold data");
    } else if (state == LengthState::WaitingForPlayer) {
        logger::info("Waiting for the player body before applying configured morphs");
    } else {
        logger::info("Extension state changed: {} (arousal {:.1f}, target {:.0f}%)",
            StateName(state), arousal, target * 100.0F);
    }
}
}
