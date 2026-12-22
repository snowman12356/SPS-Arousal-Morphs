#include "PCH.h"

#include "WornSliders.h"

#include "TriNames.h"

namespace SPSArousalMorphs::WornSliders {
namespace {

constexpr std::size_t kMaximumTriBytes = 64 * 1024 * 1024;
constexpr std::uint32_t kReadChunk = 64 * 1024;

std::mutex lock;
std::map<std::string, std::shared_ptr<const Result>> results;

struct CaseLess {
    bool operator()(const std::string& a, const std::string& b) const { return _stricmp(a.c_str(), b.c_str()) < 0; }
};
using NameSet = std::set<std::string, CaseLess>;

// CommonLib's get_info() is an empty stub, so the size is not known up front;
// binary_read gives the byte count that read() hides.
struct ResourceStream : RE::BSResourceNiBinaryStream {
    using RE::BSResourceNiBinaryStream::BSResourceNiBinaryStream;
    using RE::NiBinaryStream::binary_read;
};

// Through the game's resource system, so files inside a BSA work too.
std::string ReadResource(const std::string& path)
{
    ResourceStream stream(path);
    std::string data;
    if (!stream.good()) {
        return data;
    }
    std::uint32_t componentSize = 1;
    while (data.size() <= kMaximumTriBytes) {
        const auto at = data.size();
        data.resize(at + kReadChunk);
        const auto count = std::min(stream.binary_read(data.data() + at, kReadChunk, &componentSize), kReadChunk);
        data.resize(at + count);
        if (count == 0) {
            return data;
        }
    }
    return {};
}

// The slot can be on the item (TRX UBE: item 52 and 54, mesh 53 and 54) or on
// the mesh (TNG: part of the skin). With the body slot it is an armor instead.
bool IsSchlong(const RE::BIPOBJECT& object)
{
    using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
    const auto matches = [](const auto* form) {
        return form && form->HasPartOf(Slot::kModPelvisSecondary) && !form->HasPartOf(Slot::kBody);
    };
    return matches(object.addon) || matches(object.item ? object.item->As<RE::TESObjectARMO>() : nullptr);
}

// RaceMenu takes the BODYTRI of any object in the tree (usually the root node of
// the nif, not a shape) and matches that .tri's shapes to the geometry by name;
// so does this, for the geometry below the object that carries the path.
void Collect(RE::NiAVObject* root, std::map<std::string, Tri::ShapeSliders>& files,
    std::unordered_set<RE::BSGeometry*>& seen, NameSet& names, bool& unreadable)
{
    if (!root) {
        return;
    }
    RE::BSVisit::TraverseScenegraphObjects(root, [&](RE::NiAVObject* object) {
        const auto* tri = object->GetExtraData<RE::NiStringExtraData>("BODYTRI");
        if (!tri || !tri->value || !tri->value[0]) {
            return RE::BSVisit::BSVisitControl::kContinue;
        }
        const auto path = std::string("meshes\\") + tri->value;
        auto file = files.find(path);
        if (file == files.end()) {
            file = files.emplace(path, Tri::ShapeSliders{}).first;
            const auto data = ReadResource(path);
            if (!Tri::ParseNames(data, file->second)) {
                logger::warn("Could not read slider names from {} ({} bytes)", path, data.size());
                unreadable = true;
            }
        }
        RE::BSVisit::TraverseScenegraphGeometries(object, [&](RE::BSGeometry* geometry) {
            if (!seen.insert(geometry).second) {
                return RE::BSVisit::BSVisitControl::kContinue;
            }
            for (const auto& [shape, sliders] : file->second) {
                if (_stricmp(shape.c_str(), geometry->name.c_str()) == 0) {
                    names.insert(sliders.begin(), sliders.end());
                }
            }
            return RE::BSVisit::BSVisitControl::kContinue;
        });
        return RE::BSVisit::BSVisitControl::kContinue;
    });
}

Result Scan(RE::Actor* actor)
{
    Result result;
    if (!actor || !actor->Is3DLoaded() || !actor->Get3D()) {
        return result;
    }
    result.loaded = true;
    std::map<std::string, Tri::ShapeSliders> files;
    std::unordered_set<RE::BSGeometry*> seen;
    NameSet schlong;
    NameSet other;
    if (const auto& biped = actor->GetBiped(false); biped) {
        for (const auto& object : biped->objects) {
            if (IsSchlong(object)) {
                Collect(object.partClone.get(), files, seen, schlong, result.unreadable);
            }
        }
    }
    Collect(actor->Get3D(), files, seen, other, result.unreadable);
    for (const auto& name : schlong) {
        other.erase(name);
    }
    result.schlong.assign(schlong.begin(), schlong.end());
    result.other.assign(other.begin(), other.end());
    return result;
}

}

void Request(const std::string& key, const std::optional<NpcSetting>& npc)
{
    auto* tasks = SKSE::GetTaskInterface();
    if (!tasks) {
        return;
    }
    {
        std::scoped_lock guard(lock);
        results.erase(key);
    }
    tasks->AddTask([key, npc]() {
        RE::Actor* actor = nullptr;
        if (!npc) {
            actor = RE::PlayerCharacter::GetSingleton();
        } else if (npc->runtime) {
            actor = RE::TESForm::LookupByID<RE::Actor>(npc->localFormID);
        } else if (auto* data = RE::TESDataHandler::GetSingleton()) {
            actor = RE::TESForm::LookupByID<RE::Actor>(data->LookupFormID(npc->localFormID, npc->plugin));
        }
        auto result = std::make_shared<const Result>(Scan(actor));
        logger::info("Slider lookup: {} schlong slider(s), {} other", result->schlong.size(), result->other.size());
        std::scoped_lock guard(lock);
        results[key] = std::move(result);
    });
}

std::shared_ptr<const Result> Get(const std::string& key)
{
    std::scoped_lock guard(lock);
    const auto found = results.find(key);
    return found == results.end() ? nullptr : found->second;
}

}
