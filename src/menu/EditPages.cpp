#include "PCH.h"

#include "DebugMenu.h"

#include "NpcController.h"
#include "NpcList.h"
#include "WornSliders.h"
#include "menu/PageHelpers.h"
#include "menu/Theme.h"

namespace SPSArousalMorphs {

using namespace ImGuiMCP;
using Menu::Page;
using Menu::Percent;
using Menu::RowFor;
namespace Draw = ImGuiMCP::ImDrawListManager;
namespace Theme = Menu::Theme;
namespace Ui = Menu::Ui;

namespace {

bool Differs(float a, float b)
{
    return std::abs(a - b) > 0.0001F;
}

bool SamePlayerFields(const Settings& a, const Settings& b)
{
    return a.startGrowingArousal == b.startGrowingArousal && a.fullyExtendedArousal == b.fullyExtendedArousal &&
        a.extensionSeconds == b.extensionSeconds && a.retractionSeconds == b.retractionSeconds &&
        a.morphs == b.morphs && a.bulge == b.bulge && a.presets == b.presets && a.bones == b.bones;
}

void CopyPlayerFields(Settings& to, const Settings& from)
{
    to.startGrowingArousal = from.startGrowingArousal;
    to.fullyExtendedArousal = from.fullyExtendedArousal;
    to.extensionSeconds = from.extensionSeconds;
    to.retractionSeconds = from.retractionSeconds;
    to.morphs = from.morphs;
    to.bulge = from.bulge;
    to.presets = from.presets;
    to.bones = from.bones;
}

}

void DebugMenu::SyncDrafts(const Settings& saved)
{
    if (!draftReady_ || draftStale_.exchange(false)) {
        CopyPlayerFields(draft_, saved);
        committedDraft_ = draft_;
        draftReady_ = true;
    }

    std::vector<std::string> stale;
    std::string select;
    {
        std::scoped_lock guard(sharedLock_);
        stale.swap(staleNpcKeys_);
        select.swap(selectNpc_);
    }
    if (npcDraftsStale_.exchange(false)) {
        npcDrafts_.clear();
    }
    for (const auto& key : stale) {
        npcDrafts_.erase(key);
    }
    std::erase_if(npcDrafts_, [&saved](const auto& item) { return FindNpc(saved, item.first) == nullptr; });
    for (const auto& npc : saved.npcs) {
        auto key = npc.Key();
        if (!npcDrafts_.contains(key)) {
            NpcDraft entry;
            entry.draft = npc;
            entry.committed = npc;
            npcDrafts_.emplace(std::move(key), std::move(entry));
        }
    }
    if (!select.empty()) {
        selectedNpc_ = std::move(select);
    }
}

void DebugMenu::TrackDraftUndo(Page page)
{
    if (IsAnyItemActive()) {
        return;
    }
    const bool player = page == Page::you || (page == Page::presets && presetTarget_.empty());
    const std::string npcKey = page == Page::npcs ? selectedNpc_ : page == Page::presets ? presetTarget_ : std::string();
    if (player && draftReady_ && !SamePlayerFields(draft_, committedDraft_)) {
        auto before = committedDraft_;
        committedDraft_ = draft_;
        SetUndo("your last edit on the You page", [this, before = std::move(before)]() {
            CopyPlayerFields(draft_, before);
            committedDraft_ = draft_;
        });
    }
    if (!player && !npcKey.empty()) {
        const auto found = npcDrafts_.find(npcKey);
        if (found != npcDrafts_.end() && !(found->second.draft == found->second.committed)) {
            auto before = found->second.committed;
            found->second.committed = found->second.draft;
            SetUndo("your last edit to " + before.DisplayName(), [this, key = found->first, before = std::move(before)]() {
                if (const auto entry = npcDrafts_.find(key); entry != npcDrafts_.end()) {
                    entry->second.draft = before;
                    entry->second.committed = before;
                }
            });
        }
    }
}

bool DebugMenu::PlayerDirty(const Settings& saved) const
{
    return draftReady_ && !SamePlayerFields(draft_, saved);
}

bool DebugMenu::NpcDirty(const Settings& saved, const std::string& key) const
{
    const auto found = npcDrafts_.find(key);
    const auto* npc = FindNpc(saved, key);
    return found != npcDrafts_.end() && npc && !(found->second.draft == *npc);
}

const NpcSetting* DebugMenu::SelectedNpc(const Settings& saved) const
{
    if (const auto* npc = FindNpc(saved, selectedNpc_)) {
        return npc;
    }
    return saved.npcs.empty() ? nullptr : &saved.npcs.front();
}

void DebugMenu::ApplySwitch(
    const std::string& npcKey, SwitchChange toDraft, SwitchChange toSaved, std::string action)
{
    auto* tasks = SKSE::GetTaskInterface();
    if (!tasks) {
        return;
    }
    if (npcKey.empty()) {
        for (auto* settings : { &draft_, &committedDraft_ }) {
            toDraft(settings->morphs, &settings->bones);
        }
    } else if (const auto found = npcDrafts_.find(npcKey); found != npcDrafts_.end()) {
        for (auto* npc : { &found->second.draft, &found->second.committed }) {
            toDraft(npc->morphs, nullptr);
        }
    }
    ++savesPending_;
    tasks->AddTask([this, npcKey, toSaved = std::move(toSaved), action = std::move(action)]() {
        auto updated = settings_.Snapshot();
        if (npcKey.empty()) {
            toSaved(updated.morphs, &updated.bones);
        } else {
            const auto npc = std::find_if(updated.npcs.begin(), updated.npcs.end(),
                [&npcKey](const NpcSetting& item) { return item.Key() == npcKey; });
            if (npc == updated.npcs.end()) {
                SetLastAction("That NPC is no longer in the list");
                --savesPending_;
                return;
            }
            toSaved(npc->morphs, nullptr);
        }
        const bool saved = settings_.UpdateAndSave(std::move(updated));
        if (saved) {
            controller_.OnSettingsChanged();
        }
        saveFailed_ = !saved;
        SetLastAction(saved ? action : std::string("Could not write SPSArousalMorphs.ini"));
        --savesPending_;
    });
}

void DebugMenu::SwitchBones(bool on)
{
    const auto set = [](bool value) {
        return [value](std::vector<MorphSetting>&, GenitalBones* bones) {
            if (bones) {
                bones->enabled = value;
            }
        };
    };
    ApplySwitch({}, set(on), set(on), on ? "Bones turned on" : "Bones turned off");
    SetUndo("the bones switch",
        [this, set, on]() { ApplySwitch({}, set(!on), set(!on), "Undid the last change"); });
}

void DebugMenu::SwitchAllMorphs(const std::string& npcKey, bool on)
{
    // Undo gives each slider back its own state, for the edits and the saved
    // list separately, so it does not save an edit that is still waiting.
    const auto restore = [](std::vector<MorphSetting> before) {
        return [before = std::move(before)](std::vector<MorphSetting>& morphs, GenitalBones*) {
            for (auto& morph : morphs) {
                const auto old = std::find_if(before.begin(), before.end(),
                    [&morph](const MorphSetting& item) { return SameName(item.name, morph.name); });
                if (old != before.end()) {
                    morph.enabled = old->enabled;
                }
            }
        };
    };
    const auto saved = settings_.Snapshot();
    const auto* npc = npcKey.empty() ? nullptr : FindNpc(saved, npcKey);
    const auto entry = npcDrafts_.find(npcKey);
    if (!npcKey.empty() && (!npc || entry == npcDrafts_.end())) {
        return;
    }
    auto draftBefore = restore(npc ? entry->second.draft.morphs : draft_.morphs);
    auto savedBefore = restore(npc ? npc->morphs : saved.morphs);

    const auto all = [on](std::vector<MorphSetting>& morphs, GenitalBones*) {
        for (auto& morph : morphs) {
            morph.enabled = on;
        }
    };
    ApplySwitch(npcKey, all, all, on ? "All sliders turned on" : "All sliders turned off");
    SetUndo("the all-sliders switch",
        [this, npcKey, draftBefore = std::move(draftBefore), savedBefore = std::move(savedBefore)]() {
            ApplySwitch(npcKey, draftBefore, savedBefore, "Undid the last change");
        });
}

void DebugMenu::ApplyPlayer()
{
    auto* tasks = SKSE::GetTaskInterface();
    if (!tasks) {
        return;
    }
    ++savesPending_;
    tasks->AddTask([this, copy = draft_]() {
        auto updated = settings_.Snapshot();
        CopyPlayerFields(updated, copy);
        const bool saved = settings_.UpdateAndSave(std::move(updated));
        if (saved) {
            controller_.OnSettingsChanged();
            // Read back what was stored: the INI writer trims names and drops
            // blank or duplicate sliders.
            draftStale_ = true;
        }
        saveFailed_ = !saved;
        SetLastAction(saved ? "Your settings applied" : "Could not write SPSArousalMorphs.ini");
        --savesPending_;
    });
}

void DebugMenu::DiscardPlayer(const Settings& saved)
{
    CopyPlayerFields(draft_, saved);
}

void DebugMenu::ApplyNpc(const std::string& key)
{
    auto* tasks = SKSE::GetTaskInterface();
    const auto found = npcDrafts_.find(key);
    if (!tasks || found == npcDrafts_.end()) {
        return;
    }
    ++savesPending_;
    tasks->AddTask([this, key, copy = found->second.draft]() {
        auto updated = settings_.Snapshot();
        const auto target = std::find_if(updated.npcs.begin(), updated.npcs.end(),
            [&key](const NpcSetting& npc) { return npc.Key() == key; });
        if (target == updated.npcs.end()) {
            SetLastAction("That NPC is no longer in the list");
            --savesPending_;
            return;
        }
        *target = copy;
        const bool saved = settings_.UpdateAndSave(std::move(updated));
        if (saved) {
            controller_.OnSettingsChanged();
            std::scoped_lock guard(sharedLock_);
            staleNpcKeys_.push_back(key);
        }
        saveFailed_ = !saved;
        SetLastAction(saved ? std::format("Settings for {} applied", copy.DisplayName()) :
                              std::string("Could not write SPSArousalMorphs.ini"));
        --savesPending_;
    });
}

void DebugMenu::DiscardNpc(const Settings& saved, const std::string& key)
{
    const auto found = npcDrafts_.find(key);
    if (const auto* npc = FindNpc(saved, key); npc && found != npcDrafts_.end()) {
        found->second.draft = *npc;
    }
}

void DebugMenu::DrawLiveBars(const char* id, bool arousalKnown, float arousal, float start, float full, float erect,
    bool lengthKnown, float current, float target)
{
    PushID(id);
    const Ui::Tone arousalTone = arousal >= full ? Ui::Tone::good :
        arousal >= start                         ? Ui::Tone::accent :
                                                   Ui::Tone::dim;
    std::vector<Ui::BarMark> marks{ { start }, { full } };
    if (arousalKnown && erect > 0.0F) {
        marks.push_back({ erect });
    }
    const auto& arousalEntry = Menu::Find("arousal");
    Ui::StatusBar({ arousalEntry.id, arousalEntry.label, arousal, 100.0F,
        arousalKnown ? std::format("{:.0f} / 100", arousal) : std::string("not known yet"), arousalTone, arousalKnown,
        marks });
    Ui::Tooltip(erect > 0.0F ? std::string(arousalEntry.tip) :
                               std::string("Arousal as SPS reports it. The marks show where growth starts and where "
                                           "it is full."));
    Ui::HighlightTarget(arousalEntry.id);

    const std::array<Ui::BarMark, 1> targetMark{ { { target * 100.0F } } };
    const auto& lengthEntry = Menu::Find("length");
    Ui::StatusBar({ lengthEntry.id, lengthEntry.label, current * 100.0F, 100.0F,
        lengthKnown ? std::format("now {}   target {}", Percent(current), Percent(target)) :
                      std::string("not known yet"),
        current >= 0.999F ? Ui::Tone::good : Ui::Tone::accent, lengthKnown,
        lengthKnown ? std::span<const Ui::BarMark>(targetMark) : std::span<const Ui::BarMark>() });
    Ui::Tooltip(lengthEntry.tip);
    Ui::HighlightTarget(lengthEntry.id);
    PopID();
}

void DebugMenu::DrawTimingSections(Page owner, float& start, float& full, float& extend, float& retract, float erect)
{
    const Settings defaults;
    if (BeginSection(owner, "When it grows")) {
        if (Ui::BeginRows("##when")) {
            {
                const auto row = RowFor("start-growing", Differs(start, defaults.startGrowingArousal));
                Ui::BeginRow(row);
                (void)Ui::Slider("##value", start, 0.0F, 99.0F, 1.0F, "%.0f");
                if (Ui::EndRow(row)) {
                    start = defaults.startGrowingArousal;
                }
            }
            {
                const auto row = RowFor("fully-extended", Differs(full, defaults.fullyExtendedArousal));
                Ui::BeginRow(row);
                (void)Ui::Slider("##value", full, 1.0F, 100.0F, 1.0F, "%.0f");
                if (Ui::EndRow(row)) {
                    full = defaults.fullyExtendedArousal;
                }
            }
            Ui::EndRows();
        }
        if (start >= full) {
            Ui::Note(std::format("Fully extended must be higher than where growth starts. Apply raises it to {:.0f}.",
                         std::min(start + 1.0F, 100.0F)),
                Ui::Tone::warn);
        }
        if (erect > 0.0F && full > erect) {
            Ui::Note(std::format("Fully extended ({:.0f}) is above SPS's erect point ({:.0f}): physics switches "
                                 "before the sliders are full.",
                         full, erect),
                Ui::Tone::warn);
        }
        EndSection();
    }
    if (BeginSection(owner, "How fast")) {
        if (Ui::BeginRows("##speed")) {
            {
                const auto row = RowFor("extend-time", Differs(extend, defaults.extensionSeconds));
                Ui::BeginRow(row);
                (void)Ui::Slider("##value", extend, 0.1F, 30.0F, 0.1F, "%.1f s");
                if (Ui::EndRow(row)) {
                    extend = defaults.extensionSeconds;
                }
            }
            {
                const auto row = RowFor("retract-time", Differs(retract, defaults.retractionSeconds));
                Ui::BeginRow(row);
                (void)Ui::Slider("##value", retract, 0.1F, 30.0F, 0.1F, "%.1f s");
                if (Ui::EndRow(row)) {
                    retract = defaults.retractionSeconds;
                }
            }
            Ui::EndRows();
        }
        EndSection();
    }
}

void DebugMenu::DrawSliderPicker(const NpcSetting* npc, std::vector<MorphSetting>& morphs)
{
    const auto key = npc ? npc->Key() : std::string();
    const bool open = browseKey_ == key;
    const auto scan = [&]() {
        WornSliders::Request(key, npc ? std::optional<NpcSetting>(*npc) : std::nullopt);
    };
    if (Ui::Button("browse", open ? "Hide the slider list" : "Pick from the sliders being worn")) {
        if (open) {
            browseKey_.reset();
        } else {
            browseKey_ = key;
            browseFilter_.clear();
            scan();
        }
    }
    Ui::Tooltip("Lists every BodySlide slider built into the meshes this character is wearing, the schlong first.");
    if (browseKey_ != key) {
        return;
    }
    SameLine();
    if (Ui::Button("rescan", "Read again", Theme::kIconReload, Ui::ButtonKind::quiet)) {
        scan();
    }
    Ui::Tooltip("After changing the schlong or outfit. With the menu pausing the game, close it for a moment first.");

    const auto result = WornSliders::Get(key);
    if (!result) {
        Ui::Note("Reading the meshes...");
        return;
    }
    if (!result->loaded) {
        Ui::Note("The character is not loaded nearby.", Ui::Tone::warn);
        return;
    }
    if (result->schlong.empty() && result->other.empty()) {
        Ui::Note(result->unreadable ?
                "The worn meshes have slider files, but none could be used. SPSArousalMorphs.log names them." :
                "Nothing worn has BodySlide sliders. Build the body and schlong with Build Morphs ticked.",
            Ui::Tone::warn);
        return;
    }
    (void)Ui::TextField("##filter", browseFilter_, "Type to filter", GetContentRegionAvail().x);

    std::string filter = browseFilter_;
    const auto lower = [](std::string text) {
        std::transform(text.begin(), text.end(), text.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return text;
    };
    filter = lower(filter);
    const auto list = [&](const char* title, const std::vector<std::string>& names) {
        Ui::Label(std::format("{} ({})", title, names.size()), Theme::kTextMuted);
        for (const auto& name : names) {
            if (!filter.empty() && lower(name).find(filter) == std::string::npos) {
                continue;
            }
            PushID(name.c_str());
            const bool added = std::any_of(morphs.begin(), morphs.end(), [&name](const MorphSetting& morph) {
                return _stricmp(morph.name.c_str(), name.c_str()) == 0;
            });
            BeginDisabled(added || morphs.size() >= kMaximumMorphs);
            if (Ui::Button("add", added ? "Added" : "Add")) {
                MorphSetting morph;
                morph.name = name;
                morph.retractedValue = 0.0F;
                morph.extendedValue = 0.0F;
                morphs.push_back(std::move(morph));
            }
            EndDisabled();
            SameLine();
            AlignTextToFramePadding();
            Ui::Label(name, Theme::kText);
            PopID();
        }
    };
    (void)BeginChild("##picker", ImVec2{ 0.0F, Ui::Em(20.0F) }, ImGuiChildFlags_AlwaysUseWindowPadding, 0);
    if (result->schlong.empty()) {
        Ui::Note("No schlong mesh with sliders found in slot 52; it may be part of the body below.");
    } else {
        list("Schlong", result->schlong);
    }
    list("Body and outfit", result->other);
    EndChild();
}

void DebugMenu::DrawMorphSection(
    Page owner, std::vector<MorphSetting>& morphs, std::array<char, 128>& newName, const NpcSetting* npc)
{
    if (!BeginSection(owner, "Sliders to move", true, "sliders")) {
        return;
    }
    Ui::Note("Each slider moves between its Retracted and Extended value. A name does nothing unless that slider is "
             "built into the body mesh you wear (see Help).");
    if (morphs.empty()) {
        Ui::Note("No sliders yet. Add one below.", Ui::Tone::warn);
    } else if (Ui::BeginRows("##all-sliders")) {
        const auto on = static_cast<std::size_t>(
            std::count_if(morphs.begin(), morphs.end(), [](const MorphSetting& morph) { return morph.enabled; }));
        const auto& allEntry = Menu::Find("morphs-all");
        Ui::Row row{ allEntry.id, allEntry.label, allEntry.tip, allEntry.defaultText, on != morphs.size() };
        Ui::BeginRow(row);
        bool all = on == morphs.size();
        bool changed = Ui::Toggle("##value", all);
        SameLine();
        AlignTextToFramePadding();
        Ui::Label(std::format("{} of {} on", on, morphs.size()), Theme::kTextMuted);
        if (Ui::EndRow(row)) {
            all = true;
            changed = true;
        }
        if (changed) {
            SwitchAllMorphs(npc ? npc->Key() : std::string(), all);
        }
        Ui::EndRows();
    }

    const MorphSetting defaults;
    const auto& onEntry = Menu::Find("morph-on");
    const auto& nameEntry = Menu::Find("morph-name");
    std::optional<std::size_t> removeIndex;
    std::string duplicateOf;
    const float spacing = Ui::Em(Theme::kItemSpacingX);
    for (std::size_t index = 0; index < morphs.size(); ++index) {
        auto& morph = morphs[index];
        PushID(static_cast<int>(index));
        Ui::BeginCard("##slider");

        (void)Ui::Toggle("##on", morph.enabled);
        Ui::Tooltip(onEntry.tip, onEntry.defaultText);
        SameLine(0.0F, spacing);
        const float removeWidth = Ui::ButtonWidth("Remove");
        (void)Ui::TextField("##name", morph.name, "BodySlide slider name",
            std::max(Ui::Em(4.0F), GetContentRegionAvail().x - removeWidth - spacing));
        Ui::Tooltip(nameEntry.tip);
        SameLine(0.0F, spacing);
        if (Ui::Button("remove", "Remove", 0, Ui::ButtonKind::danger)) {
            removeIndex = index;
        }
        Ui::Tooltip("Takes this slider off the list. Undo brings it back.");

        const char* off = morph.enabled ? nullptr : "This slider is off, so it is not moved.";
        if (Ui::BeginRows("##values")) {
            {
                const auto row = RowFor("morph-override", morph.overridesPresets, off);
                Ui::BeginRow(row);
                (void)Ui::Toggle("##value", morph.overridesPresets);
                if (Ui::EndRow(row)) {
                    morph.overridesPresets = false;
                }
            }
            {
                const auto row = RowFor("morph-start", morph.startAt > 0.0F, off);
                Ui::BeginRow(row);
                (void)Ui::Slider("##value", morph.startAt, 0.0F, kMaximumStartAt, 1.0F, "%.0f%%");
                if (Ui::EndRow(row)) {
                    morph.startAt = 0.0F;
                }
            }
            {
                const auto row = RowFor("morph-end", morph.endAt < 100.0F, off);
                Ui::BeginRow(row);
                (void)Ui::Slider("##value", morph.endAt, kMinimumStartEndGap, 100.0F, 1.0F, "%.0f%%");
                if (Ui::EndRow(row)) {
                    morph.endAt = 100.0F;
                }
                morph.endAt = std::max(morph.endAt, morph.startAt + kMinimumStartEndGap);
            }
            {
                const auto row = RowFor("morph-retracted", Differs(morph.retractedValue, defaults.retractedValue), off);
                Ui::BeginRow(row);
                (void)Ui::Slider("##value", morph.retractedValue, -3.0F, 3.0F, 0.01F, "%.2f");
                if (Ui::EndRow(row)) {
                    morph.retractedValue = defaults.retractedValue;
                }
            }
            {
                const auto row = RowFor("morph-extended", Differs(morph.extendedValue, defaults.extendedValue), off);
                Ui::BeginRow(row);
                (void)Ui::Slider("##value", morph.extendedValue, -3.0F, 3.0F, 0.01F, "%.2f");
                if (Ui::EndRow(row)) {
                    morph.extendedValue = defaults.extendedValue;
                }
            }
            Ui::EndRows();
        }

        // Warn before Apply, since the INI writer drops these silently and the
        // entry would seem to vanish.
        if (IsBlank(morph.name)) {
            Ui::Note("The name is empty, so this entry is dropped when you apply.", Ui::Tone::bad);
        }
        for (std::size_t other = 0; other < index; ++other) {
            if (SameName(morphs[other].name, morph.name) && !IsBlank(morph.name)) {
                duplicateOf = morph.name;
                break;
            }
        }
        Ui::EndCard();
        PopID();
    }

    if (removeIndex) {
        morphs.erase(morphs.begin() + static_cast<std::ptrdiff_t>(*removeIndex));
    }
    if (!duplicateOf.empty()) {
        Ui::Note(std::format("'{}' is listed twice; only the first entry is kept when you apply.", duplicateOf),
            Ui::Tone::warn);
    }

    Ui::Gap();
    if (morphs.size() < kMaximumMorphs) {
        const auto& addEntry = Menu::Find("add-slider");
        const float addWidth = Ui::ButtonWidth(addEntry.label, Theme::kIconAdd);
        SetNextItemWidth(std::max(Ui::Em(4.0F), GetContentRegionAvail().x - addWidth - spacing));
        const bool submitted = InputTextWithHint("##new-morph", "Type a slider name, e.g. Penis_Length",
            newName.data(), newName.size(), ImGuiInputTextFlags_EnterReturnsTrue);
        Ui::Tooltip(addEntry.tip);
        SameLine(0.0F, spacing);
        const bool pressed = Ui::Button("add-slider", addEntry.label, Theme::kIconAdd);
        Ui::Tooltip(addEntry.tip);
        Ui::HighlightTarget(addEntry.id);
        const std::string candidate{ newName.data() };
        if ((pressed || submitted) && !IsBlank(candidate)) {
            MorphSetting added;
            added.name = candidate;
            morphs.push_back(std::move(added));
            newName.fill('\0');
        }
    } else {
        Ui::Note("Slider limit reached; remove one to add another.", Ui::Tone::warn);
    }
    DrawSliderPicker(npc, morphs);
    Ui::Note(std::format("{} of {} sliders", morphs.size(), kMaximumMorphs));
    EndSection();
}

void DebugMenu::DrawBoneSection(GenitalBones& bones)
{
    if (!BeginSection(Page::you, "Bone transforms", true, "bones")) {
        return;
    }

    const auto slider = [](const char* id, const char* label, const char* tip, const char* normalText, float& value,
                            float normal, float low, float high, float step, const char* format) {
        Ui::Row row{ id, label, tip, normalText, Differs(value, normal) };
        Ui::BeginRow(row);
        (void)Ui::Slider("##value", value, low, high, step, format);
        if (Ui::EndRow(row)) {
            value = normal;
        }
    };

    if (Ui::BeginRows("##bones-on")) {
        Ui::Row row{ "bones-enabled", "Shape the bones",
            "Resizes the genital bones with arousal and body weight, like SOS Grower - Extended (do not run both). "
            "Off: every bone goes back to normal and your values are kept. Works at once, without Apply.",
            "On", !bones.enabled };
        Ui::BeginRow(row);
        bool on = bones.enabled;
        bool changed = Ui::Toggle("##value", on);
        if (Ui::EndRow(row)) {
            on = true;
            changed = true;
        }
        if (changed) {
            SwitchBones(on);
        }
        Ui::EndRows();
    }
    if (!bones.enabled) {
        EndSection();
        return;
    }

    bonePart_ = std::clamp(bonePart_, 0, static_cast<int>(kBoneParts.size()) - 1);
    std::array<std::string, kBoneParts.size()> names;
    std::array<const char*, kBoneParts.size()> pointers{};
    for (std::size_t index = 0; index < kBoneParts.size(); ++index) {
        names[index] = kBoneParts[index].label;
        if (bones.parts[index] != BonePart{}) {
            names[index] += " (changed)";
        }
        pointers[index] = names[index].c_str();
    }

    Ui::Gap();
    if (Ui::BeginRows("##bones-pick")) {
        Ui::Row row{ "bones-part", "Part", "The bone to shape. Reset puts this part back to normal.", "normal",
            bones.parts[static_cast<std::size_t>(bonePart_)] != BonePart{} };
        Ui::BeginRow(row);
        (void)Ui::Dropdown("##value", bonePart_, pointers);
        if (Ui::EndRow(row)) {
            bones.parts[static_cast<std::size_t>(bonePart_)] = BonePart{};
        }
        Ui::EndRows();
    }

    const auto choice = [this](const char* id, const char* label, int set) {
        if (Ui::Button(id, label, 0, boneSet_ == set ? Ui::ButtonKind::primary : Ui::ButtonKind::quiet)) {
            boneSet_ = set;
        }
    };
    choice("set-low", "Low arousal", 0);
    Ui::Tooltip("What this part looks like when you are not aroused: at or below 'Starts at growth'.");
    SameLine();
    choice("set-high", "High arousal", 1);
    Ui::Tooltip("What this part reaches when fully grown: at or above 'Ends at growth'. In between it blends.");
    SameLine();
    choice("set-weight", "Body weight", 2);
    Ui::Tooltip("What body weight adds on top.");

    struct Field {
        const char* label;
        float BoneValues::*value;
        float normal;
        float low;
        float high;
        float step;
        const char* format;
        bool shaftOnly;
    };
    constexpr std::array<Field, 6> kFields{ {
        { "Size", &BoneValues::size, 1.0F, kMinimumBoneScale, kMaximumBoneScale, 0.05F, "%.2f", false },
        { "Thickness", &BoneValues::thickness, 1.0F, kMinimumBoneScale, kMaximumBoneScale, 0.05F, "%.2f", true },
        { "Length", &BoneValues::length, 0.0F, -kMaximumBoneOffset, kMaximumBoneOffset, 0.1F, "%.1f", true },
        { "Yaw", &BoneValues::yaw, 0.0F, -kMaximumBoneAngle, kMaximumBoneAngle, 0.1F, "%.1f", true },
        { "Pitch", &BoneValues::pitch, 0.0F, -kMaximumBoneAngle, kMaximumBoneAngle, 0.1F, "%.1f", true },
        { "Roll", &BoneValues::roll, 0.0F, -kMaximumBoneAngle, kMaximumBoneAngle, 0.1F, "%.1f", true },
    } };

    const auto& info = kBoneParts[static_cast<std::size_t>(bonePart_)];
    auto& part = bones.parts[static_cast<std::size_t>(bonePart_)];
    const bool byWeight = boneSet_ == 2;
    auto& values = byWeight ? part.weight : boneSet_ == 0 ? part.low : part.high;
    PushID(info.key);
    PushID(boneSet_);
    Ui::BeginCard("##part");
    if (Ui::BeginRows("##values")) {
        for (const auto& field : kFields) {
            if (field.shaftOnly && !info.cme) {
                continue;
            }
            PushID(field.label);
            slider("part-value", field.label,
                byWeight ? "Reached at the weight set below." :
                boneSet_ == 0 ? "The value at or below the start of growth." :
                                "The value at or above the end of growth.",
                field.normal == 0.0F ? "0" : "1.00", values.*field.value, field.normal, field.low, field.high,
                field.step, field.format);
            PopID();
        }
        if (byWeight) {
            slider("bones-weightlimit", "Full effect at weight",
                "Body weight at which the weight values are fully reached. Shared by all parts.", "100",
                bones.weightLimit, 100.0F, kMinimumWeightLimit, 100.0F, 1.0F, "%.0f");
        } else {
            slider("part-start", "Starts at growth", "Below this the part keeps its low values.", "0%", part.startAt,
                0.0F, 0.0F, kMaximumStartAt, 1.0F, "%.0f%%");
            slider("part-end", "Ends at growth", "The part has reached its high values here.", "100%", part.endAt, 100.0F,
                kMinimumStartEndGap, 100.0F, 1.0F, "%.0f%%");
            part.endAt = std::max(part.endAt, part.startAt + kMinimumStartEndGap);
        }
        Ui::EndRows();
    }
    Ui::EndCard();
    PopID();
    PopID();

    Ui::Gap();
    if (Ui::ConfirmButton("reset-bones", "Reset all bones", "Put every bone value back to normal?")) {
        bones = GenitalBones{};
    }
    EndSection();
}

void DebugMenu::DrawBulgeSection(Page owner, BulgeSetting& bulge, const std::vector<MorphSetting>& morphs,
    bool savedEnabled, bool concealed)
{
    if (!BeginSection(owner, "Bulge under clothes", true, "bulge")) {
        return;
    }
    const BulgeSetting defaults;
    if (Ui::BeginRows("##bulge")) {
        {
            const auto row = RowFor("bulge", bulge.enabled != defaults.enabled);
            Ui::BeginRow(row);
            (void)Ui::Toggle("##value", bulge.enabled);
            if (Ui::EndRow(row)) {
                bulge.enabled = defaults.enabled;
            }
        }
        const char* off = bulge.enabled ? nullptr : "The bulge is off.";
        {
            const auto row = RowFor("bulge-name", bulge.name != defaults.name, off);
            Ui::BeginRow(row);
            (void)Ui::TextField("##value", bulge.name, defaults.name.c_str());
            if (Ui::EndRow(row)) {
                bulge.name = defaults.name;
            }
        }
        {
            const auto row = RowFor("bulge-soft", Differs(bulge.softValue, defaults.softValue), off);
            Ui::BeginRow(row);
            (void)Ui::Slider("##value", bulge.softValue, 0.0F, 2.0F, 0.01F, "%.2f");
            if (Ui::EndRow(row)) {
                bulge.softValue = defaults.softValue;
            }
        }
        {
            const auto row = RowFor("bulge-erect", Differs(bulge.erectValue, defaults.erectValue), off);
            Ui::BeginRow(row);
            (void)Ui::Slider("##value", bulge.erectValue, 0.0F, 2.0F, 0.01F, "%.2f");
            if (Ui::EndRow(row)) {
                bulge.erectValue = defaults.erectValue;
            }
        }
        Ui::EndRows();
    }
    if (savedEnabled) {
        Ui::Pill(concealed ? "Right now: concealed, bulge shown" : "Right now: not concealed, bulge hidden",
            concealed ? Ui::Tone::accent : Ui::Tone::muted);
    }
    if (bulge.enabled &&
        std::any_of(morphs.begin(), morphs.end(),
            [&bulge](const MorphSetting& morph) { return _stricmp(morph.name.c_str(), bulge.name.c_str()) == 0; })) {
        Ui::Note("This slider is also in the slider list. The bulge setting replaces that entry.", Ui::Tone::warn);
    }
    Ui::Note("Only while SOS hides the penis under the outfit. The outfit must be built in BodySlide with this "
             "slider, or nothing changes.");
    EndSection();
}

void DebugMenu::DrawPlayer(const Settings& saved, const LengthStatus& status)
{
    Ui::Heading("You", "How your body responds to arousal. Edits wait for Apply in the bottom bar.");
    if (!ShownQuick(saved).enabled) {
        Ui::Note("The mod is off (Dashboard). You can still edit and apply.", Ui::Tone::warn);
    }

    if (BeginSection(Page::you, "Right now", true, "you-live")) {
        DrawLiveBars("you", status.dataReady, status.arousal, draft_.startGrowingArousal,
            draft_.fullyExtendedArousal, status.erectThreshold, status.dataReady, status.currentExtension,
            status.targetExtension);
        if (!status.dataReady) {
            Ui::Note(saved.enabled ? "Waiting for arousal from SPS." : "The mod is off.");
        }
        Ui::Note("The marks follow your edits. Your body changes after Apply.");
        EndSection();
    }

    DrawTimingSections(Page::you, draft_.startGrowingArousal, draft_.fullyExtendedArousal, draft_.extensionSeconds,
        draft_.retractionSeconds, status.dataReady ? status.erectThreshold : 0.0F);
    DrawMorphSection(Page::you, draft_.morphs, newMorphName_, nullptr);
    DrawBoneSection(draft_.bones);
    DrawBulgeSection(Page::you, draft_.bulge, draft_.morphs, saved.bulge.enabled, status.concealed);

    if (BeginSection(Page::you, "Reset", false)) {
        const auto& entry = Menu::Find("reset-you");
        if (Ui::ConfirmButton("reset-you", entry.label, "Reset your edits to the defaults?")) {
            CopyPlayerFields(draft_, Settings{});
        }
        Ui::Tooltip(entry.tip);
        Ui::HighlightTarget(entry.id);
        Ui::Note("Only your edits change; press Apply to save them, or Undo to go back.");
        EndSection();
    }
}

void DebugMenu::DrawNpcs(const Settings& saved)
{
    Ui::Heading("NPCs", "Give any NPC the same arousal-driven sliders. Edits wait for Apply in the bottom bar.");
    if (!ShownQuick(saved).enabled) {
        Ui::Note("The mod is off (Dashboard), so NPCs are not driven.", Ui::Tone::warn);
    }

    DrawAddNpcButton();
    SameLine();
    AlignTextToFramePadding();
    Ui::Label(std::format("{} of {}", saved.npcs.size(), kMaximumNpcs), Theme::kTextMuted);
    std::string message;
    {
        std::scoped_lock guard(sharedLock_);
        message = npcMessage_;
    }
    if (!message.empty()) {
        Ui::Note(message, Ui::Tone::accent);
    }

    const auto* selected = SelectedNpc(saved);
    if (!selected) {
        Ui::Note("No NPCs yet. Look at an NPC in the game, open this menu and press the button above.");
        return;
    }
    selectedNpc_ = selected->Key();
    Ui::Gap();

    const auto& listEntry = Menu::Find("npcs");
    const bool narrow = GetContentRegionAvail().x < Ui::Em(Theme::kNpcListBelow);
    if (narrow) {
        std::vector<std::string> names;
        std::vector<const char*> pointers;
        int index = 0;
        for (std::size_t i = 0; i < saved.npcs.size(); ++i) {
            names.push_back(saved.npcs[i].DisplayName() + (NpcDirty(saved, saved.npcs[i].Key()) ? " *" : ""));
            if (saved.npcs[i].Key() == selectedNpc_) {
                index = static_cast<int>(i);
            }
        }
        for (const auto& name : names) {
            pointers.push_back(name.c_str());
        }
        if (Ui::Dropdown("##pick", index, pointers)) {
            selectedNpc_ = saved.npcs[static_cast<std::size_t>(index)].Key();
        }
        Ui::Tooltip(listEntry.tip);
        Ui::HighlightTarget(listEntry.id);
    } else {
        PushStyleColor(ImGuiCol_ChildBg, Theme::kPanel);
        (void)BeginChild("##npc-list", ImVec2{ Ui::Em(Theme::kNpcListWidth), 0.0F },
            ImGuiChildFlags_Border | ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NavFlattened);
        PopStyleColor();
        Ui::HighlightTarget(listEntry.id);
        for (const auto& npc : saved.npcs) {
            const auto key = npc.Key();
            PushID(key.c_str());
            const auto status = npcs_.Status(key);
            const float dot = Ui::Em(Theme::kChangedDot);
            const float marks = dot * 6.0F;
            const std::string label = Ui::Fit(npc.DisplayName(), GetContentRegionAvail().x - marks) + "###row";
            if (Selectable(label.c_str(), key == selectedNpc_)) {
                selectedNpc_ = key;
            }
            const std::string state = !npc.enabled ? std::string("Turned off for this NPC") :
                status                             ? std::string(status->state) :
                                                     std::string("Waiting for a loaded game");
            Ui::Tooltip(npc.DisplayName() + "\n" + state);
            const auto minimum = GetItemRectMin();
            const auto maximum = GetItemRectMax();
            const float y = (minimum.y + maximum.y) * 0.5F;
            const auto tone = !npc.enabled || !status || !status->hasArousal ? Ui::Tone::muted :
                status->currentExtension >= 0.999F                         ? Ui::Tone::good :
                                                                             Ui::Tone::accent;
            auto* list = GetWindowDrawList();
            Draw::AddCircleFilled(list, ImVec2{ maximum.x - dot * 2.0F, y }, dot * 1.4F,
                GetColorU32(Ui::ToneColor(tone)), 0);
            if (NpcDirty(saved, key)) {
                Draw::AddCircleFilled(list, ImVec2{ maximum.x - dot * 5.0F, y }, dot,
                    GetColorU32(Theme::kWarn), 0);
            }
            PopID();
        }
        EndChild();
        SameLine();
    }

    const auto found = npcDrafts_.find(selectedNpc_);
    if (found == npcDrafts_.end()) {
        return;
    }
    if (!narrow) {
        (void)BeginChild("##npc-detail", ImVec2{ 0.0F, 0.0F }, ImGuiChildFlags_AlwaysUseWindowPadding,
            ImGuiWindowFlags_NavFlattened);
    }
    DrawNpcDetail(*selected, found->second);
    if (!narrow) {
        EndChild();
    }
}

void DebugMenu::DrawNpcDetail(const NpcSetting& saved, NpcDraft& entry)
{
    auto& draft = entry.draft;
    const auto key = saved.Key();
    PushID(key.c_str());

    const auto source = saved.runtime ?
        std::format("Created during play: kept in this save only.  {:08X}", saved.localFormID) :
        std::format("{}  {:08X}", saved.plugin, saved.localFormID);
    Ui::Heading(saved.DisplayName().c_str(), source.c_str());

    if (Ui::BeginRows("##npc")) {
        const auto row = RowFor("npc-enabled", !draft.enabled);
        Ui::BeginRow(row);
        (void)Ui::Toggle("##value", draft.enabled);
        if (Ui::EndRow(row)) {
            draft.enabled = true;
        }
        Ui::EndRows();
    }

    const auto status = npcs_.Status(key);
    if (BeginSection(Page::npcs, "Right now")) {
        if (status) {
            Ui::Pill(status->state, status->hasArousal ? Ui::Tone::accent : Ui::Tone::muted);
            if (status->inScene) {
                Ui::SameLineIfRoom(Ui::PillWidth("In a scene"));
                Ui::Pill("In a scene", Ui::Tone::good);
            }
            Ui::Gap();
            DrawLiveBars("npc", status->hasArousal, status->arousal, draft.startGrowingArousal,
                draft.fullyExtendedArousal, 0.0F, true, status->currentExtension, status->targetExtension);
            Ui::Note("The marks follow your edits. The NPC changes after Apply.");
        } else {
            Ui::Note("Waiting for a loaded game.");
        }
        EndSection();
    }

    DrawTimingSections(Page::npcs, draft.startGrowingArousal, draft.fullyExtendedArousal, draft.extensionSeconds,
        draft.retractionSeconds, 0.0F);
    DrawMorphSection(Page::npcs, draft.morphs, entry.newMorphName, &saved);
    DrawBulgeSection(Page::npcs, draft.bulge, draft.morphs, saved.bulge.enabled, status && status->concealed);

    if (BeginSection(Page::npcs, "This NPC", false)) {
        if (Ui::ConfirmButton("reset-npc", "Reset to defaults", "Reset this NPC's edits?")) {
            const NpcSetting defaults;
            draft.startGrowingArousal = defaults.startGrowingArousal;
            draft.fullyExtendedArousal = defaults.fullyExtendedArousal;
            draft.extensionSeconds = defaults.extensionSeconds;
            draft.retractionSeconds = defaults.retractionSeconds;
            draft.morphs = defaults.morphs;
            draft.bulge = defaults.bulge;
            draft.presets = defaults.presets;
        }
        Ui::Tooltip("Puts timing, sliders, bulge and presets back to the defaults in your edits. Nothing is saved "
                    "until you press Apply.");
        const auto& removeEntry = Menu::Find("remove-npc");
        Ui::SameLineIfRoom(Ui::ButtonWidth(removeEntry.label));
        if (Ui::ConfirmButton("remove-npc", removeEntry.label, "Remove " + saved.DisplayName() + "?")) {
            if (auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([this, key]() { AcceptNpcChange(RemoveNpc(settings_, key), false); });
            }
        }
        Ui::Tooltip(removeEntry.tip);
        Ui::HighlightTarget(removeEntry.id);
        EndSection();
    }
    PopID();
}

}
