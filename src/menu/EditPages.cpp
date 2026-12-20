#include "PCH.h"

#include "DebugMenu.h"

#include "NpcController.h"
#include "menu/PageHelpers.h"
#include "menu/Theme.h"

// The You and NPCs pages. Both edit a draft that is saved with Apply in the
// status bar; the editors for timing, sliders and bulge are shared.
namespace SPSArousalMorphs {

using namespace ImGuiMCP;
using Menu::Page;
using Menu::Percent;
using Menu::RowFor;
namespace Draw = ImGuiMCP::ImDrawListManager;
namespace Theme = Menu::Theme;
namespace Ui = Menu::Ui;

namespace {

bool IsBlank(const std::string& value)
{
    return value.find_first_not_of(" \t\r\n") == std::string::npos;
}

bool Differs(float a, float b)
{
    return std::abs(a - b) > 0.0001F;
}

// The You page edits these fields of Settings; the rest belongs to the Dashboard.
bool SamePlayerFields(const Settings& a, const Settings& b)
{
    return a.startGrowingArousal == b.startGrowingArousal && a.fullyExtendedArousal == b.fullyExtendedArousal &&
        a.extensionSeconds == b.extensionSeconds && a.retractionSeconds == b.retractionSeconds &&
        a.morphs == b.morphs && a.bulge == b.bulge && a.presets == b.presets;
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
}

const NpcSetting* FindNpc(const Settings& settings, const std::string& key)
{
    const auto found = std::find_if(settings.npcs.begin(), settings.npcs.end(),
        [&key](const NpcSetting& npc) { return npc.Key() == key; });
    return found == settings.npcs.end() ? nullptr : &*found;
}

std::string NameOf(const NpcSetting& npc)
{
    return npc.name.empty() ? std::string("Unnamed") : npc.name;
}

}

// ---- Drafts ------------------------------------------------------------------------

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

// An edit counts once the control is let go: a slider drag or a typed name is
// one undo step, not one per frame.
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
            SetUndo("your last edit to " + NameOf(before), [this, key = found->first, before = std::move(before)]() {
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
    // TrackDraftUndo sees this as an edit, so Undo brings the edits back.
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
        SetLastAction(saved ? std::format("Settings for {} applied", NameOf(copy)) :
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

// ---- Shared editors ------------------------------------------------------------------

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

void DebugMenu::DrawMorphSection(Page owner, std::vector<MorphSetting>& morphs, std::array<char, 128>& newName)
{
    if (!BeginSection(owner, "Sliders to move", true, "sliders")) {
        return;
    }
    Ui::Note("Each slider moves between its Retracted and Extended value. A name does nothing unless that slider is "
             "built into the body mesh you wear (see Help).");
    if (morphs.empty()) {
        Ui::Note("No sliders yet. Add one below.", Ui::Tone::warn);
    } else if (Ui::BeginRows("##all-sliders")) {
        // One switch for the whole list: off stops every slider without
        // deleting any; on starts them all again.
        const auto on = static_cast<std::size_t>(
            std::count_if(morphs.begin(), morphs.end(), [](const MorphSetting& morph) { return morph.enabled; }));
        const auto& allEntry = Menu::Find("morphs-all");
        Ui::Row row{ allEntry.id, allEntry.label, allEntry.tip, allEntry.defaultText, on != morphs.size() };
        Ui::BeginRow(row);
        bool all = on == morphs.size();
        if (Ui::Toggle("##value", all)) {
            for (auto& morph : morphs) {
                morph.enabled = all;
            }
        }
        SameLine();
        AlignTextToFramePadding();
        Ui::Label(std::format("{} of {} on", on, morphs.size()), Theme::kTextMuted);
        if (Ui::EndRow(row)) {
            for (auto& morph : morphs) {
                morph.enabled = true;
            }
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
            if (morphs[other].name == morph.name && !IsBlank(morph.name)) {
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
    Ui::Note(std::format("{} of {} sliders", morphs.size(), kMaximumMorphs));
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

// ---- You ----------------------------------------------------------------------------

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
    DrawMorphSection(Page::you, draft_.morphs, newMorphName_);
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

// ---- NPCs ---------------------------------------------------------------------------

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
        // Too narrow for a list beside the page: pick from a dropdown.
        std::vector<std::string> names;
        std::vector<const char*> pointers;
        int index = 0;
        for (std::size_t i = 0; i < saved.npcs.size(); ++i) {
            names.push_back(NameOf(saved.npcs[i]) + (NpcDirty(saved, saved.npcs[i].Key()) ? " *" : ""));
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
            const std::string label = Ui::Fit(NameOf(npc), GetContentRegionAvail().x - marks) + "###row";
            if (Selectable(label.c_str(), key == selectedNpc_)) {
                selectedNpc_ = key;
            }
            const std::string state = !npc.enabled ? std::string("Turned off for this NPC") :
                status                             ? std::string(status->state) :
                                                     std::string("Waiting for a loaded game");
            Ui::Tooltip(NameOf(npc) + "\n" + state);
            // Right edge: an amber dot for unsaved edits, then a status dot.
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
    Ui::Heading(NameOf(saved).c_str(), source.c_str());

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
    DrawMorphSection(Page::npcs, draft.morphs, entry.newMorphName);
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
        Ui::Tooltip("Puts timing, sliders and bulge back to the defaults in your edits. Nothing is saved until "
                    "you press Apply.");
        const auto& removeEntry = Menu::Find("remove-npc");
        Ui::SameLineIfRoom(Ui::ButtonWidth(removeEntry.label));
        if (Ui::ConfirmButton("remove-npc", removeEntry.label, "Remove " + NameOf(saved) + "?")) {
            if (auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([this, key]() { RemoveNpc(key); });
            }
        }
        Ui::Tooltip(removeEntry.tip);
        Ui::HighlightTarget(removeEntry.id);
        EndSection();
    }
    PopID();
}

}
