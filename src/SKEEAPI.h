#pragma once

#include <cstdint>

namespace RE {
class TESObjectREFR;
class NiAVObject;
class BSGeometry;
class NiTransform;
class NiSkinPartition;
class NiBinaryExtraData;
}

// ABI-compatible subset of RaceMenu 0.4.20.0's installed
// ModderResource/IPluginInterface.h. Method order must remain unchanged.
namespace SKEE {
using skee_u64 = std::uint64_t;
using skee_u32 = std::uint32_t;

class IPluginInterface {
public:
    virtual ~IPluginInterface() = default;
    virtual skee_u32 GetVersion() = 0;
    virtual void Revert() = 0;
};

class IInterfaceMap {
public:
    virtual IPluginInterface* QueryInterface(const char* name) = 0;
    virtual bool AddInterface(const char* name, IPluginInterface* pluginInterface) = 0;
    virtual IPluginInterface* RemoveInterface(const char* name) = 0;
};

struct InterfaceExchangeMessage {
    static constexpr std::uint32_t kMessage_ExchangeInterface = 0x9E3779B9;
    IInterfaceMap* interfaceMap{ nullptr };
};

class IBodyMorphInterface : public IPluginInterface {
public:
    // V4 is RaceMenu for Skyrim 1.5.97. V5 only adds AddMorphShapeCallback at the
    // end, which this addon does not use; never call it without checking for V5.
    static constexpr skee_u32 kMinimumPluginVersion = 4;

    class MorphKeyVisitor {
    public:
        virtual void Visit(const char*, float) = 0;
    };
    class StringVisitor {
    public:
        virtual void Visit(const char*) = 0;
    };
    class ActorVisitor {
    public:
        virtual void Visit(RE::TESObjectREFR*) = 0;
    };
    class MorphValueVisitor {
    public:
        virtual void Visit(RE::TESObjectREFR*, const char*, const char*, float) = 0;
    };
    class MorphVisitor {
    public:
        virtual void Visit(RE::TESObjectREFR*, const char*) = 0;
    };

    virtual void SetMorph(RE::TESObjectREFR* actor, const char* morphName, const char* morphKey, float relative) = 0;
    virtual float GetMorph(RE::TESObjectREFR* actor, const char* morphName, const char* morphKey) = 0;
    virtual void ClearMorph(RE::TESObjectREFR* actor, const char* morphName, const char* morphKey) = 0;
    virtual float GetBodyMorphs(RE::TESObjectREFR* actor, const char* morphName) = 0;
    virtual void ClearBodyMorphNames(RE::TESObjectREFR* actor, const char* morphName) = 0;
    virtual void VisitMorphs(RE::TESObjectREFR* actor, MorphVisitor& visitor) = 0;
    virtual void VisitKeys(RE::TESObjectREFR* actor, const char* name, MorphKeyVisitor& visitor) = 0;
    virtual void VisitMorphValues(RE::TESObjectREFR* actor, MorphValueVisitor& visitor) = 0;
    virtual void ClearMorphs(RE::TESObjectREFR* actor) = 0;
    virtual void ApplyVertexDiff(RE::TESObjectREFR* refr, RE::NiAVObject* rootNode, bool erase = false) = 0;
    virtual void ApplyBodyMorphs(RE::TESObjectREFR* refr, bool deferUpdate = true) = 0;
    virtual void UpdateModelWeight(RE::TESObjectREFR* refr, bool immediate = false) = 0;
    virtual void SetCacheLimit(skee_u64 limit) = 0;
    virtual bool HasMorphs(RE::TESObjectREFR* actor) = 0;
    virtual skee_u32 EvaluateBodyMorphs(RE::TESObjectREFR* actor) = 0;
    virtual bool HasBodyMorph(RE::TESObjectREFR* actor, const char* morphName, const char* morphKey) = 0;
    virtual bool HasBodyMorphName(RE::TESObjectREFR* actor, const char* morphName) = 0;
    virtual bool HasBodyMorphKey(RE::TESObjectREFR* actor, const char* morphKey) = 0;
    virtual void ClearBodyMorphKeys(RE::TESObjectREFR* actor, const char* morphKey) = 0;
    virtual void VisitStrings(StringVisitor& visitor) = 0;
    virtual void VisitActors(ActorVisitor& visitor) = 0;
    virtual skee_u64 ClearMorphCache() = 0;

    using MorphShapeCallback = void (*)(RE::TESObjectREFR*, RE::NiAVObject*, RE::BSGeometry*, RE::NiSkinPartition*, RE::NiBinaryExtraData*);
    virtual void AddMorphShapeCallback(MorphShapeCallback cb, skee_u64 order = 0) = 0;
};

// Node overrides, stored per key and multiplied together by RaceMenu.
class INiTransformInterface : public IPluginInterface {
public:
    static constexpr skee_u32 kMinimumPluginVersion = 3;

    struct Position { float x, y, z; };
    struct Rotation { float heading, attitude, bank; };

    class NodeVisitor {
    public:
        virtual bool VisitPosition(const char* node, const char* key, Position& position) = 0;
        virtual bool VisitRotation(const char* node, const char* key, Rotation& rotation) = 0;
        virtual bool VisitScale(const char* node, const char* key, float scale) = 0;
        virtual bool VisitScaleMode(const char* node, const char* key, skee_u32 scaleMode) = 0;
    };

    virtual bool HasNodeTransformPosition(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale, const char* node, const char* name) = 0;
    virtual bool HasNodeTransformRotation(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale, const char* node, const char* name) = 0;
    virtual bool HasNodeTransformScale(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale, const char* node, const char* name) = 0;
    virtual bool HasNodeTransformScaleMode(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale, const char* node, const char* name) = 0;

    virtual void AddNodeTransformPosition(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale, const char* node, const char* name, Position& position) = 0;
    virtual void AddNodeTransformRotation(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale, const char* node, const char* name, Rotation& rotation) = 0;
    virtual void AddNodeTransformScale(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale, const char* node, const char* name, float scale) = 0;
    virtual void AddNodeTransformScaleMode(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale, const char* node, const char* name, skee_u32 scaleMode) = 0;

    virtual Position GetNodeTransformPosition(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale, const char* node, const char* name) = 0;
    virtual Rotation GetNodeTransformRotation(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale, const char* node, const char* name) = 0;
    virtual float GetNodeTransformScale(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale, const char* node, const char* name) = 0;
    virtual skee_u32 GetNodeTransformScaleMode(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale, const char* node, const char* name) = 0;

    virtual bool RemoveNodeTransformPosition(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale, const char* node, const char* name) = 0;
    virtual bool RemoveNodeTransformRotation(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale, const char* node, const char* name) = 0;
    virtual bool RemoveNodeTransformScale(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale, const char* node, const char* name) = 0;
    virtual bool RemoveNodeTransformScaleMode(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale, const char* node, const char* name) = 0;

    virtual bool RemoveNodeTransform(RE::TESObjectREFR* refr, bool firstPerson, bool isFemale, const char* node, const char* name) = 0;
    virtual void RemoveAllReferenceTransforms(RE::TESObjectREFR* refr) = 0;

    virtual bool GetOverrideNodeTransform(RE::TESObjectREFR* refr, bool firstPerson, bool isFemale, const char* node, const char* name, std::uint16_t key, RE::NiTransform* result) = 0;

    virtual void UpdateNodeAllTransforms(RE::TESObjectREFR* ref) = 0;

    virtual void VisitNodes(RE::TESObjectREFR* refr, bool firstPerson, bool isFemale, NodeVisitor& visitor) = 0;
    virtual void UpdateNodeTransforms(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale, const char* node) = 0;
};
}
