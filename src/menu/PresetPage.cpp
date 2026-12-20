#include "PCH.h"

#include "DebugMenu.h"

#include "NpcController.h"

#include "menu/PageHelpers.h"
#include "menu/Theme.h"

// The Presets page: a soft and an erect BodySlide preset for you or an NPC.
// It edits the same drafts as the You and NPC pages, so Apply, Discard and
// Undo in the status bar work the same way.
namespace SPSArousalMorphs {

using namespace ImGuiMCP;
using Menu::Page;
using Menu::RowFor;
namespace Theme = Menu::Theme;
namespace Ui = Menu::Ui;

namespace {

std::string ShowValue(const Presets::SliderValue& value)
{
    return std::abs(value.low - value.high) < 0.5F ? std::format("{:.0f}", value.low) :
                                                       std::format("{:.0f} / {:.0f}", value.low, value.high);
}

bool IsIgnored(const PresetPair& pair, const std::string& name)
{
    return std::any_of(pair.ignored.begin(), pair.ignored.end(),
        [&name](const std::string& ignored) { return _stricmp(ignored.c_str(), name.c_str()) == 0; });
}

}

const NpcSetting* DebugMenu::PresetNpc(const Settings& saved) const
{
    if (presetTarget_.empty()) {
        return nullptr;
    }
    const auto found = std::find_if(saved.npcs.begin(), saved.npcs.end(),
        [this](const NpcSetting& npc) { return !npc.runtime && npc.Key() == presetTarget_; });
    return found == saved.npcs.end() ? nullptr : &*found;
}

void DebugMenu::RefreshPresetList()
{
    const auto generation = Presets::Generation();
    if (generation == presetListGeneration_) {
        return;
    }
    presetListGeneration_ = generation;
    presetList_ = Presets::List();
    presetLabels_.clear();
    presetLabels_.reserve(presetList_.size());
    for (const auto& preset : presetList_) {
        // The set tells apart presets with the same name for different bodies,
        // and the filter box finds it too.
        presetLabels_.push_back(preset.set.empty() ? preset.name : std::format("{}   [{}]", preset.name, preset.set));
    }
}

// A dropdown of every preset, with "None" first. A chosen preset that no longer
// exists stays selected and says so, instead of quietly changing.
bool DebugMenu::DrawPresetChoice(const char* id, std::string& value)
{
    std::vector<const char*> labels{ "None" };
    std::vector<const std::string*> names{ nullptr };
    std::string missing;
    const bool known = value.empty() || std::any_of(presetList_.begin(), presetList_.end(),
                                            [&value](const Presets::PresetInfo& info) { return info.name == value; });
    if (!known) {
        missing = value + " (not found)";
        labels.push_back(missing.c_str());
        names.push_back(&value);
    }
    int index = 0;
    for (std::size_t i = 0; i < presetList_.size(); ++i) {
        if (presetList_[i].name == value) {
            index = static_cast<int>(labels.size());
        }
        labels.push_back(presetLabels_[i].c_str());
        names.push_back(&presetList_[i].name);
    }
    if (!known) {
        index = 1;
    }
    if (!Ui::Dropdown(id, index, labels)) {
        return false;
    }
    const auto* chosen = names[static_cast<std::size_t>(index)];
    value = chosen ? *chosen : std::string();
    return true;
}

void DebugMenu::DrawPresets(const Settings& saved)
{
    Ui::Heading("Presets",
        "Grow from a soft BodySlide preset to an erect one with arousal. Edits wait for Apply in the bottom bar.");
    if (!Presets::Scanned() && !Presets::Scanning()) {
        controller_.ScanPresets();
    }
    RefreshPresetList();

    // Who: you, or an NPC from the INI. Runtime NPCs keep their settings in the
    // save, whose record has no room for presets yet.
    std::vector<std::string> targetNames{ "You" };
    std::vector<std::string> targetKeys{ std::string() };
    bool runtimeLeftOut = false;
    for (const auto& npc : saved.npcs) {
        if (npc.runtime) {
            runtimeLeftOut = true;
            continue;
        }
        targetNames.push_back(npc.name.empty() ? std::string("Unnamed") : npc.name);
        targetKeys.push_back(npc.Key());
    }
    auto targetIndex = static_cast<int>(
        std::distance(targetKeys.begin(), std::find(targetKeys.begin(), targetKeys.end(), presetTarget_)));
    if (targetIndex >= static_cast<int>(targetKeys.size()) || !(presetTarget_.empty() || npcDrafts_.contains(presetTarget_))) {
        targetIndex = 0;
        presetTarget_.clear();
    }
    PresetPair* pair = &draft_.presets;
    const std::vector<MorphSetting>* listed = &draft_.morphs;
    if (!presetTarget_.empty()) {
        auto& entry = npcDrafts_.at(presetTarget_);
        pair = &entry.draft.presets;
        listed = &entry.draft.morphs;
    }

    PushID(presetTarget_.empty() ? "you" : presetTarget_.c_str());
    if (BeginSection(Page::presets, "Presets")) {
        if (Ui::BeginRows("##choice")) {
            {
                const auto row = RowFor("presets-for", targetIndex != 0);
                Ui::BeginRow(row);
                std::vector<const char*> labels;
                for (const auto& name : targetNames) {
                    labels.push_back(name.c_str());
                }
                if (Ui::Dropdown("##value", targetIndex, labels)) {
                    presetTarget_ = targetKeys[static_cast<std::size_t>(targetIndex)];
                }
                if (Ui::EndRow(row)) {
                    presetTarget_.clear();
                }
            }
            {
                const auto row = RowFor("presets-enabled", pair->enabled);
                Ui::BeginRow(row);
                (void)Ui::Toggle("##value", pair->enabled);
                if (Ui::EndRow(row)) {
                    pair->enabled = false;
                }
            }
            const char* off = pair->enabled ? nullptr : "Presets are off for this character.";
            {
                const auto row = RowFor("preset-replace", pair->replaceList, off);
                Ui::BeginRow(row);
                (void)Ui::Toggle("##value", pair->replaceList);
                if (Ui::EndRow(row)) {
                    pair->replaceList = false;
                }
            }
            {
                const auto row = RowFor("preset-soft", !pair->soft.empty(), off);
                Ui::BeginRow(row);
                (void)DrawPresetChoice("##value", pair->soft);
                if (Ui::EndRow(row)) {
                    pair->soft.clear();
                }
            }
            {
                const auto row = RowFor("preset-erect", !pair->erect.empty(), off);
                Ui::BeginRow(row);
                (void)DrawPresetChoice("##value", pair->erect);
                if (Ui::EndRow(row)) {
                    pair->erect.clear();
                }
            }
            Ui::EndRows();
        }

        const auto& refresh = Menu::Find("preset-refresh");
        BeginDisabled(Presets::Scanning());
        if (Ui::Button("refresh", refresh.label, Theme::kIconReload, Ui::ButtonKind::quiet)) {
            controller_.ScanPresets();
        }
        EndDisabled();
        Ui::Tooltip(refresh.tip);
        Ui::HighlightTarget(refresh.id);
        SameLine();
        AlignTextToFramePadding();
        if (Presets::Scanning()) {
            Ui::Label("Reading presets...", Theme::kTextMuted);
        } else {
            Ui::Label(std::format("{} presets found", presetList_.size()), Theme::kTextMuted);
        }
        if (Presets::Scanned() && !Presets::Scanning() && presetList_.empty()) {
            Ui::Note("No presets found in CalienteTools/BodySlide/SliderPresets.", Ui::Tone::warn);
        }
        if (runtimeLeftOut) {
            Ui::Note("NPCs added during play are not listed: their settings live in the save, which cannot hold "
                     "presets yet.");
        }
        // The weight the mod blends Low and High weight by, from the status the
        // task thread published (the render thread never reads game data).
        float weight = -1.0F;
        if (presetTarget_.empty()) {
            weight = controller_.Status().weight;
        } else if (const auto status = npcs_.Status(presetTarget_)) {
            weight = status->weight;
        }
        AlignTextToFramePadding();
        if (weight >= 0.0F) {
            Ui::Label(std::format("Weight: {:.0f} of 100", weight), Theme::kText);
            Ui::Tooltip(std::format("Read from the character's NPC record, where RaceMenu keeps the weight slider. "
                                    "Each slider uses {:.0f}% of the way from its Low weight value to its High weight "
                                    "value, like the mesh BodySlide built. A change in RaceMenu is picked up at once.",
                weight));
        } else {
            Ui::Label("Weight: not read yet", Theme::kTextMuted);
            Ui::Tooltip("Read while the mod is on and the character is loaded nearby.");
        }
        Ui::HighlightTarget("preset-weight");
        Ui::Note("Build your body in BodySlide with the erect preset. The mod adds the soft shape on top of the built "
                 "mesh, so at full arousal you see the mesh as built.");
        EndSection();
    }

    if (BeginSection(Page::presets, "Sliders that change", true, "preset-sliders")) {
        if (pair->soft.empty() || pair->erect.empty()) {
            Ui::Note("Choose a soft and an erect preset.");
        } else {
            auto& cache = presetComparison_;
            if (cache.soft != pair->soft || cache.erect != pair->erect || cache.generation != presetListGeneration_) {
                cache.soft = pair->soft;
                cache.erect = pair->erect;
                cache.generation = presetListGeneration_;
                cache.result = Presets::Compare(pair->soft, pair->erect);
            }
            const auto& result = cache.result;
            if (!result.softFound || !result.erectFound) {
                Ui::Note(std::format("Preset '{}' was not found. Nothing moves until it is back or another preset is "
                                     "chosen.",
                             result.softFound ? pair->erect : pair->soft),
                    Ui::Tone::warn);
            } else if (pair->soft == pair->erect) {
                Ui::Note("Soft and erect are the same preset, so nothing changes.", Ui::Tone::warn);
            } else if (result.sliders.empty()) {
                Ui::Note("These two presets have no sliders that differ.", Ui::Tone::warn);
            } else {
                if (result.setFound) {
                    Ui::Note(std::format("Slider definitions (inverted sliders, defaults) from the slider set '{}' and "
                                         "its add-ons.",
                        result.set));
                } else {
                    Ui::Note(std::format("Slider set '{}' was not found in CalienteTools/BodySlide/SliderSets, so "
                                         "inverted sliders and defaults cannot be read: every slider counts as normal "
                                         "with default 0.",
                                 result.set.empty() ? std::string("(none named)") : result.set),
                        Ui::Tone::warn);
                }
            }
            if (result.softFound && result.erectFound && pair->soft != pair->erect && !result.sliders.empty() &&
                BeginTable("##preset-sliders", 4, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
                TableSetupColumn("Slider", 0, Theme::kPresetNameColumn);
                TableSetupColumn("Soft", 0, Theme::kPresetValueColumn);
                TableSetupColumn("Erect", 0, Theme::kPresetValueColumn);
                TableSetupColumn("Use", 0, Theme::kPresetValueColumn);
                TableNextRow();
                for (int column = 0; column < 3; ++column) {
                    TableSetColumnIndex(column);
                    AlignTextToFramePadding();
                    constexpr std::array headers{ "Slider", "Soft", "Erect" };
                    Ui::Label(headers[static_cast<std::size_t>(column)], Theme::kTextMuted);
                }
                const auto takenByList = [pair, listed](const std::string& name) {
                    return std::any_of(listed->begin(), listed->end(), [pair, &name](const MorphSetting& morph) {
                        return morph.enabled && (!pair->replaceList || morph.overridesPresets) &&
                            _stricmp(morph.name.c_str(), name.c_str()) == 0;
                    });
                };
                // One switch for every slider not taken over by the slider list.
                std::vector<std::string> switchable;
                for (const auto& slider : result.sliders) {
                    if (!takenByList(slider.name)) {
                        switchable.push_back(slider.name);
                    }
                }
                TableSetColumnIndex(3);
                bool all = std::none_of(switchable.begin(), switchable.end(),
                    [pair](const std::string& name) { return IsIgnored(*pair, name); });
                BeginDisabled(!pair->enabled || switchable.empty());
                const bool allToggled = Ui::Toggle("##all", all);
                EndDisabled();
                Ui::Tooltip(Menu::Find("preset-all").tip);
                Ui::HighlightTarget("preset-all");
                if (allToggled) {
                    for (const auto& name : switchable) {
                        std::erase_if(pair->ignored,
                            [&name](const std::string& ignored) { return _stricmp(ignored.c_str(), name.c_str()) == 0; });
                        if (!all && pair->ignored.size() < kMaximumIgnoredSliders) {
                            pair->ignored.push_back(name);
                        }
                    }
                }
                std::size_t moving = 0;
                std::optional<std::pair<std::string, bool>> toggled;
                for (const auto& slider : result.sliders) {
                    PushID(slider.name.c_str());
                    TableNextRow();
                    TableSetColumnIndex(0);
                    AlignTextToFramePadding();
                    const char* mark = slider.inverted ? " (inverted)" : !slider.defined ? " (?)" : "";
                    const float markWidth = CalcTextSize(mark).x;
                    Ui::Label(Ui::Fit(slider.name, GetContentRegionAvail().x - markWidth), Theme::kText);
                    if (mark[0]) {
                        SameLine(0.0F, 0.0F);
                        Ui::Label(mark, slider.defined ? Theme::kTextMuted : Theme::kWarn);
                    }
                    Ui::Tooltip(slider.inverted ?
                            slider.name + "\nInverted in BodySlide: a higher value means less of the shape. The mod "
                                          "takes that into account." :
                        !slider.defined ?
                            slider.name + "\nNot defined in the slider set or its add-ons, so it counts as normal with "
                                          "default 0. Check that the erect preset is for the body you build." :
                            slider.name);
                    TableSetColumnIndex(1);
                    AlignTextToFramePadding();
                    Ui::Label(ShowValue(slider.soft), Theme::kText);
                    Ui::Tooltip("Low weight / High weight, in BodySlide's percent.");
                    TableSetColumnIndex(2);
                    AlignTextToFramePadding();
                    Ui::Label(ShowValue(slider.erect), Theme::kText);
                    Ui::Tooltip("Low weight / High weight, in BodySlide's percent.");
                    TableSetColumnIndex(3);
                    if (takenByList(slider.name)) {
                        AlignTextToFramePadding();
                        Ui::Label("your list", Theme::kTextMuted);
                        Ui::Tooltip("Your slider list entry is used for this one. To use the presets, turn on Turn off my slider "
                                    "list above and leave Override presets off on that slider.");
                    } else {
                        bool use = !IsIgnored(*pair, slider.name);
                        BeginDisabled(!pair->enabled);
                        if (Ui::Toggle("##use", use)) {
                            toggled = std::pair{ slider.name, use };
                        }
                        EndDisabled();
                        Ui::Tooltip(use ? "Moves with arousal. Turn off to leave this slider alone." :
                                          "Left alone. Turn on to move it with arousal.");
                        moving += use ? 1 : 0;
                    }
                    PopID();
                }
                EndTable();
                if (toggled) {
                    const auto& [name, use] = *toggled;
                    if (use) {
                        std::erase_if(pair->ignored,
                            [&name](const std::string& ignored) { return _stricmp(ignored.c_str(), name.c_str()) == 0; });
                    } else if (pair->ignored.size() < kMaximumIgnoredSliders) {
                        pair->ignored.push_back(name);
                    }
                }
                Ui::Note(std::format("{} of {} sliders move with arousal.", moving, result.sliders.size()));
            }
        }
        EndSection();
    }
    PopID();
}

}
