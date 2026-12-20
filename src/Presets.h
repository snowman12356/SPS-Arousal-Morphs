#pragma once

#include "PresetParser.h"
#include "Settings.h"

// BodySlide slider presets as a soft and an erect shape. The mod reads the
// preset files (CalienteTools/BodySlide/SliderPresets/*.xml) and drives every
// slider that differs between the two presets: at low arousal the body has the
// soft preset's value, at full arousal the erect preset's. The body must be
// built with the erect preset, because the mod adds offsets to the built mesh.
namespace SPSArousalMorphs::Presets {

struct PresetInfo {
    std::string name;
    std::string set;  // BodySlide slider set the preset was saved for.
};

using Parser::Difference;

struct Comparison {
    bool softFound{ false };
    bool erectFound{ false };
    // The slider set whose definitions (inverted, defaults) were used: the
    // erect preset's, else the soft preset's.
    std::string set;
    bool setFound{ false };
    std::vector<Difference> sliders;  // Sorted by name.
};

struct ScanResult {
    std::size_t presets{ 0 };
    std::size_t sets{ 0 };         // Slider sets found for those presets.
    std::size_t missingSets{ 0 };  // Named by a preset but not found.
};

// Starts reading the presets, and the slider sets they name, on a worker thread
// (file reads only). Calls `done` on that thread when finished; a scan already
// running is not restarted.
void ScanAsync(std::function<void(const ScanResult& result)> done);
[[nodiscard]] bool Scanned();
[[nodiscard]] bool Scanning();
// Changes whenever a scan finished, so cached results can be dropped.
[[nodiscard]] std::uint64_t Generation();
// Every preset found, sorted by name. Empty before the first scan.
[[nodiscard]] std::vector<PresetInfo> List();
[[nodiscard]] Comparison Compare(const std::string& soft, const std::string& erect);

// Morph entries for the pair at an actor's weight (0 to 100): Retracted is the
// soft preset's offset from the erect one, Extended is 0. Ignored sliders and
// missing presets give nothing. Cheap enough to call every tick: the
// comparison is cached per pair until the next scan.
[[nodiscard]] std::vector<MorphSetting> MorphsFor(const PresetPair& pair, float weight);

// Whether the player or any NPC has a preset pair turned on.
[[nodiscard]] bool AnyEnabled(const Settings& settings);

// The weight of an actor's NPC record (0 to 100), which decides how far
// BodySlide blended its Low and High values into the mesh. Game thread only.
[[nodiscard]] float WeightOf(RE::Actor* actor);

}
