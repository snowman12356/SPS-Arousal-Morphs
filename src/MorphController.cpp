#include "PCH.h"

#include "MorphController.h"

namespace SPSArousalMorphs {
namespace {
constexpr auto kMorphKey = "SPSArousalMorphs";
// Source key used before the rename to SPS Arousal Morphs. SKEE keeps morph
// values in the save, so contributions under this key are cleared whenever the
// addon clears its own, which includes every game load.
constexpr auto kLegacyMorphKey = "SPSRetractableAddon";
constexpr auto kBoneRecheckInterval = std::chrono::seconds(1);

RE::PlayerCharacter* ReadyPlayer()
{
    auto* player = RE::PlayerCharacter::GetSingleton();
    return player && player->Is3DLoaded() && player->Get3D() ? player : nullptr;
}

float GrowthProgress(float extension, float startAt, float endAt)
{
    const float start = std::clamp(startAt, 0.0F, kMaximumStartAt) / 100.0F;
    const float end = std::clamp(endAt / 100.0F, start + kMinimumStartEndGap / 100.0F, 1.0F);
    return std::clamp((extension - start) / (end - start), 0.0F, 1.0F);
}

struct NodeTarget {
    const char* node{ nullptr };
    // Posed by the animation and moved by SMP or CBPC; only its scale is ours.
    bool posed{ false };
    float scale{ 1.0F };
    float length{ 0.0F };
    std::array<float, 3> angles{};
};

// The values every part's nodes should have now, as SOS Grower - Extended
// works them out. Thickness scales the bone and counter-scales its CME child, so
// the rest of the shaft keeps its size.
std::vector<NodeTarget> BoneTargets(const GenitalBones* bones, float growth, float weight)
{
    std::vector<NodeTarget> targets;
    targets.reserve(kBoneParts.size() * 2);
    const float heft = bones ? std::clamp(weight * 100.0F / bones->weightLimit, 0.0F, 1.0F) : 0.0F;
    for (std::size_t index = 0; index < kBoneParts.size(); ++index) {
        const auto& info = kBoneParts[index];
        NodeTarget main{ info.node, true };
        NodeTarget cme{ info.cme };
        if (bones && bones->enabled) {
            const auto& part = bones->parts[index];
            const float a = GrowthProgress(growth, part.startAt, part.endAt);
            const auto times = [&part, a, heft](float BoneValues::*value) {
                return ((1.0F - a) * (part.low.*value) + a * (part.high.*value)) * ((1.0F - heft) + heft * (part.weight.*value));
            };
            const auto plus = [&part, a, heft](float BoneValues::*value) {
                return (1.0F - a) * (part.low.*value) + a * (part.high.*value) + heft * (part.weight.*value);
            };
            main.scale = times(&BoneValues::size);
            if (info.cme) {
                const float thickness = times(&BoneValues::thickness);
                main.scale *= thickness;
                cme.scale = 1.0F / std::max(thickness, kMinimumBoneScale);
                cme.length = plus(&BoneValues::length);
                cme.angles = { plus(&BoneValues::yaw), plus(&BoneValues::pitch), plus(&BoneValues::roll) };
            }
        }
        targets.push_back(main);
        if (info.cme) {
            targets.push_back(cme);
        }
    }
    return targets;
}

// RaceMenu rebuilds a changed bone from the skeleton's rest pose. The animation
// poses the genital bones every frame and SMP and CBPC hang the shaft from them,
// so for a frame the shaft would jump: a twitch on every step of growth. Keeps
// the new scale and puts the pose back, after RaceMenu's queued world update too.
void RestorePose(RE::NiAVObject* bone, const RE::NiTransform& local, const RE::NiTransform& world)
{
    bone->local.rotate = local.rotate;
    bone->local.translate = local.translate;
    if (auto* tasks = SKSE::GetTaskInterface()) {
        tasks->AddTask([bone = RE::NiPointer<RE::NiAVObject>(bone), world]() {
            bone->world.rotate = world.rotate;
            bone->world.translate = world.translate;
        });
    }
}

void UpdateWorldBelow(RE::NiAVObject* object)
{
    RE::NiUpdateData data{};
    object->UpdateWorldData(&data);
    if (auto* node = object->AsNode()) {
        for (const auto& child : node->GetChildren()) {
            if (child) {
                UpdateWorldBelow(child.get());
            }
        }
    }
}

// RaceMenu recalculates only the bone it changed; the bones below follow with
// the next animation update, which never comes while an open menu freezes the
// game. Queued, so it runs after RaceMenu's own queued updates.
void RefreshFrozenBones(RE::Actor* actor)
{
    const auto* main = RE::Main::GetSingleton();
    auto* ui = RE::UI::GetSingleton();
    const bool frozen = (main && main->GetRuntimeData().freezeTime) || (ui && ui->GameIsPaused());
    auto* tasks = SKSE::GetTaskInterface();
    if (!frozen || !tasks) {
        return;
    }
    tasks->AddTask([handle = actor->CreateRefHandle()]() {
        const auto refr = handle.get();
        if (!refr || !refr->Is3DLoaded()) {
            return;
        }
        for (const bool first : { false, true }) {
            auto* root = refr->Get3D(first);
            if (!root) {
                continue;
            }
            for (const auto& part : kBoneParts) {
                if (auto* bone = root->GetObjectByName(part.node)) {
                    UpdateWorldBelow(bone);
                }
            }
        }
    });
}

class ScaledNodes final : public SKEE::INiTransformInterface::NodeVisitor {
public:
    using Interface = SKEE::INiTransformInterface;
    bool VisitPosition(const char* node, const char* key, Interface::Position&) override { return Add(node, key); }
    bool VisitRotation(const char* node, const char* key, Interface::Rotation&) override { return Add(node, key); }
    bool VisitScale(const char* node, const char* key, float) override { return Add(node, key); }
    bool VisitScaleMode(const char*, const char*, SKEE::skee_u32) override { return false; }

    std::vector<std::string> nodes;

private:
    bool Add(const char* node, const char* key)
    {
        if (node && key && _stricmp(key, kMorphKey) == 0 &&
            std::none_of(nodes.begin(), nodes.end(),
                [node](const std::string& known) { return _stricmp(known.c_str(), node) == 0; })) {
            nodes.emplace_back(node);
        }
        return false;
    }
};

class ActorCollector final : public SKEE::IBodyMorphInterface::ActorVisitor {
public:
    void Visit(RE::TESObjectREFR* refr) override
    {
        if (refr) {
            actors_.push_back(refr);
        }
    }

    std::vector<RE::TESObjectREFR*>& Actors() { return actors_; }

private:
    std::vector<RE::TESObjectREFR*> actors_;
};
}

void MorphController::Connect(SKEE::IInterfaceMap* interfaceMap)
{
    if (bodyMorph_) {
        return;
    }
    if (!interfaceMap) {
        logger::error("RaceMenu/SKEE connection failed: interface map is null");
        return;
    }

    auto* pluginInterface = interfaceMap->QueryInterface("BodyMorph");
    if (!pluginInterface) {
        logger::error("RaceMenu/SKEE BodyMorph interface was not found");
        return;
    }

    const auto interfaceVersion = pluginInterface->GetVersion();
    if (interfaceVersion < SKEE::IBodyMorphInterface::kMinimumPluginVersion) {
        logger::error("RaceMenu/SKEE BodyMorph interface V{} is incompatible; V{} or newer is required",
            interfaceVersion, SKEE::IBodyMorphInterface::kMinimumPluginVersion);
        return;
    }

    bodyMorph_ = static_cast<SKEE::IBodyMorphInterface*>(pluginInterface);
    auto* transforms = interfaceMap->QueryInterface("NiTransform");
    if (transforms && transforms->GetVersion() >= SKEE::INiTransformInterface::kMinimumPluginVersion) {
        transforms_ = static_cast<SKEE::INiTransformInterface*>(transforms);
    } else {
        logger::warn("RaceMenu/SKEE NiTransform V{} or newer not found; bone scaling is off",
            SKEE::INiTransformInterface::kMinimumPluginVersion);
    }
    logger::info("RaceMenu/SKEE BodyMorph interface V{} detected", interfaceVersion);
}

bool MorphController::ApplyMorphs(const std::vector<MorphSetting>& morphs, float extension)
{
    auto* player = ReadyPlayer();
    if (!bodyMorph_) {
        if (!applicationErrorLogged_.exchange(true))
            logger::error("Morph application rejected: RaceMenu/SKEE BodyMorph is unavailable");
        return false;
    }
    if (!player) {
        if (!applicationErrorLogged_.exchange(true))
            logger::warn("Morph application deferred: player 3D is not ready");
        return false;
    }
    if (!WriteMorphs(player, morphs, extension)) {
        return false;
    }

    applied_ = true;
    applicationErrorLogged_ = false;
    return true;
}

bool MorphController::WriteMorphs(RE::Actor* actor, const std::vector<MorphSetting>& morphs, float extension)
{
    extension = std::clamp(extension, 0.0F, 1.0F);
    bool succeeded = true;
    for (const auto& morph : morphs) {
        if (morph.name.empty()) {
            continue;
        }
        if (!morph.enabled) {
            if (bodyMorph_->HasBodyMorph(actor, morph.name.c_str(), kMorphKey)) {
                bodyMorph_->ClearMorph(actor, morph.name.c_str(), kMorphKey);
            }
            continue;
        }
        const float progress = GrowthProgress(extension, morph.startAt, morph.endAt);
        const auto target = morph.retractedValue +
            (morph.extendedValue - morph.retractedValue) * progress;
        const auto previousOwned = bodyMorph_->GetMorph(actor, morph.name.c_str(), kMorphKey);
        const auto otherSources = bodyMorph_->GetBodyMorphs(actor, morph.name.c_str()) - previousOwned;
        const auto ownedValue = target - otherSources;

        bodyMorph_->SetMorph(actor, morph.name.c_str(), kMorphKey, ownedValue);
        const auto stored = bodyMorph_->GetMorph(actor, morph.name.c_str(), kMorphKey);
        if (std::abs(stored - ownedValue) > 0.0001F) {
            succeeded = false;
            if (!applicationErrorLogged_.exchange(true))
                logger::error("RaceMenu/SKEE did not retain {} contribution {:.2f}; read back {:.2f}",
                    morph.name, ownedValue, stored);
        }
    }

    // This runs on the SKSE game task. Apply each interpolated value now so
    // RaceMenu cannot coalesce the transition into a single final update.
    bodyMorph_->ApplyBodyMorphs(actor, false);
    return succeeded;
}

bool MorphController::ApplyActorMorphs(RE::Actor* actor, const std::vector<MorphSetting>& morphs, float extension)
{
    return bodyMorph_ && actor && WriteMorphs(actor, morphs, extension);
}

bool MorphController::ReplaceActorMorphs(RE::Actor* actor, const std::vector<MorphSetting>& morphs, float extension)
{
    if (!bodyMorph_ || !actor) {
        return false;
    }
    bodyMorph_->ClearBodyMorphKeys(actor, kMorphKey);
    return WriteMorphs(actor, morphs, extension);
}

void MorphController::LogActorDiagnostics(RE::Actor* actor, const std::vector<MorphSetting>& morphs)
{
    if (!bodyMorph_ || !actor) {
        return;
    }
    for (const auto& morph : morphs) {
        logger::info("  morph {}: addon value {:.2f}, total from all sources {:.2f}", morph.name,
            bodyMorph_->GetMorph(actor, morph.name.c_str(), kMorphKey),
            bodyMorph_->GetBodyMorphs(actor, morph.name.c_str()));
    }
    // RaceMenu takes the BODYTRI of any object in the tree, usually a root node
    // rather than a shape.
    std::size_t found = 0;
    RE::BSVisit::TraverseScenegraphObjects(actor->Get3D(), [&](RE::NiAVObject* object) {
        const auto* tri = object->GetExtraData<RE::NiStringExtraData>("BODYTRI");
        if (tri && tri->value) {
            ++found;
            logger::info("  object {}: BODYTRI {}", object->name.c_str(), tri->value);
        }
        return RE::BSVisit::BSVisitControl::kContinue;
    });
    logger::info("  {} loaded object(s) have a BODYTRI", found);
}

void MorphController::ApplyPlayerBones(const GenitalBones& bones, float growth, float weight)
{
    auto* player = ReadyPlayer();
    if (!transforms_ || !player) {
        return;
    }
    const auto* base = player->GetActorBase();
    const BoneWrite request{ bones, std::clamp(growth, 0.0F, 1.0F), std::clamp(weight, 0.0F, 1.0F),
        base && base->GetSex() == RE::SEX::kFemale };
    // Unchanged bones are still checked now and then, in case something else
    // removed the addon's values.
    const auto now = std::chrono::steady_clock::now();
    if (lastBones_ == request && now - lastBonesAt_ < kBoneRecheckInterval) {
        return;
    }
    WriteBones(player, &request.bones, request.growth, request.weight);
    lastBones_ = request;
    lastBonesAt_ = now;
}

// RaceMenu multiplies the scales of every source, so no compensation is needed:
// the addon only ever owns the value under its own key. A null `bones` removes
// everything.
void MorphController::WriteBones(RE::Actor* actor, const GenitalBones* bones, float growth, float weight)
{
    const auto* base = actor->GetActorBase();
    const bool female = base && base->GetSex() == RE::SEX::kFemale;
    const auto targets = BoneTargets(bones, growth, weight);
    const auto differs = [](float a, float b) { return std::abs(a - b) > 0.0005F; };
    bool anyChanged = false;
    for (const bool first : { false, true }) {
        // Nodes under this key that are no longer driven, such as ones an
        // earlier build's bone list added.
        ScaledNodes changedNodes;
        transforms_->VisitNodes(actor, first, female, changedNodes);
        for (const auto& node : changedNodes.nodes) {
            const auto* name = node.c_str();
            const auto target = std::find_if(targets.begin(), targets.end(),
                [name](const NodeTarget& item) { return _stricmp(item.node, name) == 0; });
            if (target != targets.end()) {
                continue;
            }
            transforms_->RemoveNodeTransform(actor, first, female, name, kMorphKey);
            transforms_->UpdateNodeTransforms(actor, first, female, name);
            anyChanged = true;
        }
        auto* root = actor->Get3D(first);
        for (const auto& target : targets) {
            const auto* node = target.node;
            auto* posed = root && target.posed ? root->GetObjectByName(node) : nullptr;
            const auto local = posed ? posed->local : RE::NiTransform{};
            const auto world = posed ? posed->world : RE::NiTransform{};
            const bool hasScale = transforms_->HasNodeTransformScale(actor, first, female, node, kMorphKey);
            const bool hasPosition = transforms_->HasNodeTransformPosition(actor, first, female, node, kMorphKey);
            const bool hasRotation = transforms_->HasNodeTransformRotation(actor, first, female, node, kMorphKey);
            const bool wantScale = differs(target.scale, 1.0F);
            const bool wantPosition = differs(target.length, 0.0F);
            const bool wantRotation = target.angles != std::array<float, 3>{};
            bool changed = false;

            // A normal value is stored as no override at all. It is written
            // once before removal, or the skeleton can keep the last one.
            if (wantScale) {
                if (!hasScale ||
                    differs(transforms_->GetNodeTransformScale(actor, first, female, node, kMorphKey), target.scale)) {
                    transforms_->AddNodeTransformScale(actor, first, female, node, kMorphKey, target.scale);
                    changed = true;
                }
            } else if (hasScale) {
                transforms_->AddNodeTransformScale(actor, first, female, node, kMorphKey, 1.0F);
                transforms_->UpdateNodeTransforms(actor, first, female, node);
                transforms_->RemoveNodeTransformScale(actor, first, female, node, kMorphKey);
                changed = true;
            }

            SKEE::INiTransformInterface::Position position{ 0.0F, target.length, 0.0F };
            if (wantPosition) {
                if (!hasPosition ||
                    differs(transforms_->GetNodeTransformPosition(actor, first, female, node, kMorphKey).y,
                        target.length)) {
                    transforms_->AddNodeTransformPosition(actor, first, female, node, kMorphKey, position);
                    changed = true;
                }
            } else if (hasPosition) {
                transforms_->AddNodeTransformPosition(actor, first, female, node, kMorphKey, position);
                transforms_->UpdateNodeTransforms(actor, first, female, node);
                transforms_->RemoveNodeTransformPosition(actor, first, female, node, kMorphKey);
                changed = true;
            }

            // Degrees. RaceMenu converts the struct it is given to radians in
            // place, so it is built fresh for the call.
            SKEE::INiTransformInterface::Rotation rotation{ target.angles[0], target.angles[1], target.angles[2] };
            const auto key = std::pair{ first, std::string(node) };
            if (wantRotation) {
                const auto written = writtenAngles_.find(key);
                if (!hasRotation || written == writtenAngles_.end() || written->second != target.angles) {
                    transforms_->AddNodeTransformRotation(actor, first, female, node, kMorphKey, rotation);
                    writtenAngles_[key] = target.angles;
                    changed = true;
                }
            } else if (hasRotation) {
                transforms_->AddNodeTransformRotation(actor, first, female, node, kMorphKey, rotation);
                transforms_->UpdateNodeTransforms(actor, first, female, node);
                transforms_->RemoveNodeTransformRotation(actor, first, female, node, kMorphKey);
                writtenAngles_.erase(key);
                changed = true;
            }

            if (changed) {
                transforms_->UpdateNodeTransforms(actor, first, female, node);
                if (posed) {
                    RestorePose(posed, local, world);
                }
                anyChanged = true;
            }
        }
    }
    if (anyChanged) {
        RefreshFrozenBones(actor);
    }
}

void MorphController::ClearKeyFrom(RE::TESObjectREFR* actor)
{
    bodyMorph_->ClearBodyMorphKeys(actor, kMorphKey);
    if (actor->Is3DLoaded() && actor->Get3D()) {
        bodyMorph_->ApplyBodyMorphs(actor, true);
    }
}

void MorphController::ClearActorMorphs(RE::FormID formID)
{
    if (!bodyMorph_) {
        return;
    }
    if (auto* actor = RE::TESForm::LookupByID<RE::TESObjectREFR>(formID);
        actor && bodyMorph_->HasBodyMorphKey(actor, kMorphKey)) {
        ClearKeyFrom(actor);
    }
}

void MorphController::ClearOwnedMorphsExcept(const std::unordered_set<RE::FormID>& keep)
{
    if (!bodyMorph_) {
        return;
    }
    // Collected first: SKEE holds its actor-morph lock while visiting.
    ActorCollector actors;
    bodyMorph_->VisitActors(actors);
    std::size_t cleared = 0;
    for (auto* actor : actors.Actors()) {
        if (actor->IsPlayerRef() || keep.contains(actor->GetFormID()) ||
            !bodyMorph_->HasBodyMorphKey(actor, kMorphKey)) {
            continue;
        }
        ClearKeyFrom(actor);
        ++cleared;
    }
    if (cleared != 0) {
        logger::info("Cleared addon morphs from {} NPC(s) with nothing configured", cleared);
    }
}

void MorphController::ClearOwnedMorphs()
{
    if (!bodyMorph_) {
        logger::warn("Could not clear addon morph: RaceMenu/SKEE BodyMorph is unavailable");
        return;
    }

    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!player) {
        logger::warn("Could not clear addon morph: player is unavailable");
        return;
    }
    if (transforms_) {
        WriteBones(player, nullptr, 0.0F, 0.0F);
        writtenAngles_.clear();
        lastBones_.reset();
    }
    const bool hasLegacy = bodyMorph_->HasBodyMorphKey(player, kLegacyMorphKey);
    if (!bodyMorph_->HasBodyMorphKey(player, kMorphKey) && !hasLegacy) {
        applied_ = false;
        return;
    }

    bodyMorph_->ClearBodyMorphKeys(player, kMorphKey);
    if (hasLegacy) {
        bodyMorph_->ClearBodyMorphKeys(player, kLegacyMorphKey);
        logger::info("Cleared morphs left by the pre-rename source key {}", kLegacyMorphKey);
    }
    applied_ = false;
    if (player->Is3DLoaded() && player->Get3D()) {
        bodyMorph_->ApplyBodyMorphs(player, true);
        logger::info("Cleared all addon-owned morphs for source {}", kMorphKey);
        return;
    }

    logger::info("Cleared addon-owned morph source {}; player 3D was not ready for a visual update",
        kMorphKey);
}
}
