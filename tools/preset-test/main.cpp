// Checks src/PresetParser.h against real BodySlide folders.
// Usage: preset-test --presets <dir>... --sets <dir>... [--pair <soft> <erect> <weight>]...
#include "../../src/PresetParser.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace {
std::vector<std::filesystem::path> Files(const std::vector<std::string>& dirs, const wchar_t* extension)
{
    std::vector<std::filesystem::path> paths;
    for (const auto& dir : dirs) {
        for (const auto& entry : std::filesystem::directory_iterator(dir)) {
            if (entry.is_regular_file() && _wcsicmp(entry.path().extension().c_str(), extension) == 0) {
                paths.push_back(entry.path());
            }
        }
    }
    std::sort(paths.begin(), paths.end());
    return paths;
}

std::string Read(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (std::string_view(text).starts_with("\xEF\xBB\xBF")) text.erase(0, 3);
    return text;
}
}

int main(int argc, char** argv)
{
    using namespace SPSArousalMorphs::Presets;
    std::vector<std::string> presetDirs, setDirs;
    struct Pair { std::string soft, erect; float weight; };
    std::vector<Pair> pairs;
    std::vector<std::string>* target = nullptr;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--presets") { target = &presetDirs; continue; }
        if (arg == "--sets") { target = &setDirs; continue; }
        if (arg == "--pair" && i + 3 < argc) { pairs.push_back({ argv[i + 1], argv[i + 2], std::stof(argv[i + 3]) }); i += 3; continue; }
        if (target) target->push_back(arg);
    }
    std::map<std::string, Parser::PresetData> presets;
    for (const auto& path : Files(presetDirs, L".xml")) Parser::ParseFile(Read(path), presets);
    std::unordered_set<std::string> wanted;
    for (const auto& [name, data] : presets) if (!data.set.empty()) wanted.insert(data.set);
    std::cout << "presets " << presets.size() << ", sets named " << wanted.size() << "\n";

    const auto start = std::chrono::steady_clock::now();
    std::map<std::string, Parser::SliderSetData> sets, addOns;
    std::size_t files = 0, parsed = 0;
    std::vector<std::string> quoted;
    for (const auto& set : wanted) quoted.push_back(Parser::Quoted(set));
    for (const auto& path : Files(setDirs, L".osp")) {
        const auto text = Read(path);
        ++files;
        if (Parser::MayHold(text, quoted)) { Parser::ParseSliderSets(text, wanted, sets, addOns); ++parsed; }
    }
    std::size_t missing = 0;
    for (const auto& set : wanted) if (!sets.contains(set)) { ++missing; std::cout << "  set not found: " << set << "\n"; }
    std::size_t baseCount = 0;
    for (const auto& [name, data] : sets) baseCount += data.sliders.size();
    std::size_t addOnCount = 0;
    for (const auto& [name, data] : addOns) addOnCount += data.sliders.size();
    Parser::MergeAddOns(sets, addOns);
    std::size_t merged = 0;
    for (const auto& [name, data] : sets) merged += data.sliders.size();
    std::cout << "osp files " << files << " (parsed " << parsed << ") in "
              << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count()
              << " ms; sets found " << sets.size() - 0 << ", missing " << missing << "; definitions " << baseCount
              << " + add-on " << addOnCount << " -> " << merged << "\n";
    for (const auto& [base, data] : addOns) std::cout << "  add-on sliders for " << base << ": " << data.sliders.size() << "\n";

    for (const auto& pair : pairs) {
        const auto soft = presets.find(pair.soft), erect = presets.find(pair.erect);
        if (soft == presets.end() || erect == presets.end()) { std::cout << "pair missing: " << pair.soft << " / " << pair.erect << "\n"; continue; }
        const auto find = [&](const std::string& n) -> const Parser::SliderSetData* { const auto f = sets.find(n); return f != sets.end() ? &f->second : nullptr; };
        const auto diffs = Parser::CompareSliders(soft->second, erect->second, find(erect->second.set), find(soft->second.set));
        std::cout << "pair '" << pair.soft << "' -> '" << pair.erect << "' weight " << pair.weight << ": " << diffs.size() << " differ\n";
        for (const auto& d : diffs) {
            std::cout << "  " << d.name << (d.inverted ? " [inverted]" : "") << (d.defined ? "" : " [undefined]")
                      << " soft " << d.soft.low << "/" << d.soft.high << " erect " << d.erect.low << "/" << d.erect.high
                      << " -> offset " << Parser::OffsetFor(d, pair.weight) << "\n";
        }
    }
}
