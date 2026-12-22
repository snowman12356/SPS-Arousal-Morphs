#include "PCH.h"

#include "Presets.h"

#include "PresetParser.h"

namespace SPSArousalMorphs::Presets {
namespace {

// Where BodySlide keeps presets and slider sets. Under MO2 the game sees every
// mod's copy.
constexpr auto kPresetFolder = L"Data/CalienteTools/BodySlide/SliderPresets";
constexpr auto kSliderSetFolder = L"Data/CalienteTools/BodySlide/SliderSets";
constexpr std::uintmax_t kMaximumFileSize = 8 * 1024 * 1024;
constexpr std::size_t kMaximumCachedPairs = 64;

using Parser::CompareSliders;
using Parser::MergeAddOns;
using Parser::OffsetFor;
using Parser::ParseFile;
using Parser::ParseSliderSets;
using Parser::PresetData;
using Parser::SliderSetData;

struct CachedPair {
    std::string soft;
    std::string erect;
    Comparison comparison;
};

std::mutex dataLock;
std::map<std::string, PresetData> presets;
std::map<std::string, SliderSetData> sliderSets;
std::vector<CachedPair> cache;
std::uint64_t generation{ 0 };
std::atomic<bool> scanned{ false };
std::atomic<bool> scanning{ false };
std::mutex workerLock;
std::jthread worker;

std::optional<std::string> ReadText(const std::filesystem::path& path)
{
    std::error_code error;
    if (std::filesystem::file_size(path, error) > kMaximumFileSize || error) {
        return std::nullopt;
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return std::nullopt;
    }
    std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (std::string_view(text).starts_with("\xEF\xBB\xBF")) {
        text.erase(0, 3);
    }
    return text;
}

std::vector<std::filesystem::path> ListFiles(const wchar_t* folder, const wchar_t* extension)
{
    std::vector<std::filesystem::path> paths;
    std::error_code error;
    std::filesystem::directory_iterator files(std::filesystem::path(folder), error);
    if (error) {
        return paths;
    }
    for (const std::filesystem::directory_iterator end; files != end; files.increment(error)) {
        std::error_code entryError;
        if (files->is_regular_file(entryError) &&
            _wcsicmp(files->path().extension().c_str(), extension) == 0) {
            paths.push_back(files->path());
        }
    }
    std::sort(paths.begin(), paths.end());
    return paths;
}

std::size_t ReadPresets(std::map<std::string, PresetData>& out)
{
    // A fixed order, so the same preset wins every time when two files share a name.
    for (const auto& path : ListFiles(kPresetFolder, L".xml")) {
        if (const auto text = ReadText(path)) {
            ParseFile(*text, out);
        }
    }
    return out.size();
}

// Empty when the text is not valid UTF-8: std::filesystem::path throws on it.
std::filesystem::path FromUtf8(const std::string& text)
{
    try {
        return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(text.data()), text.size()));
    } catch (const std::system_error&) {
        return {};
    }
}

// The slider sets the presets name, with their add-ons. A set usually lives in
// "<set name>.osp", which is read first. Add-ons can be in any file, so every
// slider set file is then read once; only files that contain a wanted set or
// an add-on are parsed.
void ReadSliderSets(const std::map<std::string, PresetData>& found, std::map<std::string, SliderSetData>& out,
    std::size_t& missing)
{
    std::unordered_set<std::string> wanted;
    for (const auto& [name, data] : found) {
        if (!data.set.empty()) {
            wanted.insert(data.set);
        }
    }
    if (wanted.empty()) {
        missing = 0;
        return;
    }
    std::map<std::string, SliderSetData> addOns;
    std::unordered_set<std::wstring> readFirst;
    const std::string forbidden = "<>:\"/\\|?*";
    for (const auto& set : wanted) {
        if (set.find_first_of(forbidden) != std::string::npos) {
            continue;
        }
        const auto fileName = FromUtf8(set + ".osp");
        if (fileName.empty()) {
            continue;
        }
        const auto path = std::filesystem::path(kSliderSetFolder) / fileName;
        if (const auto text = ReadText(path)) {
            ParseSliderSets(*text, wanted, out, addOns);
            readFirst.insert(path.filename().wstring());
        }
    }
    std::vector<std::string> quotedMissing;
    for (const auto& set : wanted) {
        if (!out.contains(set)) {
            quotedMissing.push_back(Parser::Quoted(set));
        }
    }
    for (const auto& path : ListFiles(kSliderSetFolder, L".osp")) {
        if (readFirst.contains(path.filename().wstring())) {
            continue;
        }
        const auto text = ReadText(path);
        if (text && Parser::MayHold(*text, quotedMissing)) {
            ParseSliderSets(*text, wanted, out, addOns);
        }
    }
    missing = static_cast<std::size_t>(std::count_if(wanted.begin(), wanted.end(),
        [&out](const std::string& set) { return !out.contains(set); }));
    MergeAddOns(out, addOns);
}

Comparison CompareLocked(const std::string& soft, const std::string& erect)
{
    Comparison result;
    const auto softFound = presets.find(soft);
    const auto erectFound = presets.find(erect);
    result.softFound = softFound != presets.end();
    result.erectFound = erectFound != presets.end();
    if (!result.softFound || !result.erectFound) {
        return result;
    }
    // The body is built from the erect preset, so its slider set decides first
    // which sliders are inverted and what an unlisted slider's value is; the
    // soft preset's set fills in sliders it does not define.
    const auto findSet = [](const std::string& name) -> const SliderSetData* {
        const auto set = sliderSets.find(name);
        return set != sliderSets.end() ? &set->second : nullptr;
    };
    result.set = !erectFound->second.set.empty() ? erectFound->second.set : softFound->second.set;
    const auto* primary = findSet(erectFound->second.set);
    const auto* secondary = softFound->second.set != erectFound->second.set ? findSet(softFound->second.set) : nullptr;
    result.setFound = primary || secondary;
    result.sliders = CompareSliders(softFound->second, erectFound->second, primary, secondary);
    return result;
}

}

void ScanAsync(std::function<void(const ScanResult& result)> done)
{
    if (scanning.exchange(true)) {
        return;
    }
    std::scoped_lock guard(workerLock);
    if (worker.joinable()) {
        worker.join();
    }
    worker = std::jthread([done = std::move(done)]() {
        std::map<std::string, PresetData> found;
        std::map<std::string, SliderSetData> sets;
        ScanResult result;
        try {
            result.presets = ReadPresets(found);
            ReadSliderSets(found, sets, result.missingSets);
        } catch (const std::exception& error) {
            // An exception that leaves this thread ends the game. `scanned` is
            // set so the Presets page does not start a new scan every frame.
            logger::error("Reading the BodySlide presets failed: {}", error.what());
            scanned = true;
            scanning = false;
            return;
        }
        result.sets = sets.size();
        {
            std::scoped_lock lock(dataLock);
            presets = std::move(found);
            sliderSets = std::move(sets);
            cache.clear();
            ++generation;
        }
        scanned = true;
        scanning = false;
        if (done) {
            done(result);
        }
    });
}

bool Scanned()
{
    return scanned;
}

bool Scanning()
{
    return scanning;
}

std::uint64_t Generation()
{
    std::scoped_lock lock(dataLock);
    return generation;
}

std::vector<PresetInfo> List()
{
    std::scoped_lock lock(dataLock);
    std::vector<PresetInfo> list;
    list.reserve(presets.size());
    for (const auto& [name, data] : presets) {
        list.push_back({ name, data.set });
    }
    return list;
}

Comparison Compare(const std::string& soft, const std::string& erect)
{
    std::scoped_lock lock(dataLock);
    return CompareLocked(soft, erect);
}

std::vector<MorphSetting> MorphsFor(const PresetPair& pair, float weight)
{
    if (!pair.enabled || pair.soft.empty() || pair.erect.empty()) {
        return {};
    }
    std::vector<Difference> sliders;
    {
        std::scoped_lock lock(dataLock);
        auto found = std::find_if(cache.begin(), cache.end(),
            [&pair](const CachedPair& item) { return item.soft == pair.soft && item.erect == pair.erect; });
        if (found == cache.end()) {
            if (cache.size() >= kMaximumCachedPairs) {
                cache.erase(cache.begin());
            }
            cache.push_back({ pair.soft, pair.erect, CompareLocked(pair.soft, pair.erect) });
            found = std::prev(cache.end());
        }
        sliders = found->comparison.sliders;
    }

    std::vector<MorphSetting> morphs;
    morphs.reserve(sliders.size());
    for (const auto& slider : sliders) {
        if (std::any_of(pair.ignored.begin(), pair.ignored.end(),
                [&slider](const std::string& name) { return SameName(name, slider.name); })) {
            continue;
        }
        morphs.push_back({ slider.name, OffsetFor(slider, weight), 0.0F, true });
    }
    return morphs;
}

bool AnyEnabled(const Settings& settings)
{
    return settings.presets.enabled || std::any_of(settings.npcs.begin(), settings.npcs.end(),
                                           [](const NpcSetting& npc) { return npc.presets.enabled; });
}

float WeightOf(RE::Actor* actor)
{
    const auto* base = actor ? actor->GetActorBase() : nullptr;
    return base && std::isfinite(base->weight) ? std::clamp(base->weight, 0.0F, 100.0F) : 50.0F;
}

}
