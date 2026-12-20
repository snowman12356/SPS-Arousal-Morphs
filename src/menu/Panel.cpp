#include "PCH.h"

#include "DebugMenu.h"

#include "NpcController.h"
#include "menu/FrameworkExports.h"
#include "menu/PageHelpers.h"
#include "menu/Theme.h"
#include "menu/Widgets.h"

#include <cctype>

// The control panel: top strip, page list, the open page and a status bar.
namespace SPSArousalMorphs {

using namespace ImGuiMCP;
using Menu::Page;
using Menu::Percent;
using Menu::RowFor;
namespace Draw = ImGuiMCP::ImDrawListManager;
namespace Theme = Menu::Theme;
namespace Ui = Menu::Ui;

namespace {

constexpr auto kPluginName = "SPS Arousal Morphs";

Ui::Tone StateTone(LengthState state)
{
    switch (state) {
    case LengthState::GrowthRange:
    case LengthState::FullLength:
    case LengthState::SceneExtended:
    case LengthState::SceneFollowingArousal:
        return Ui::Tone::good;
    case LengthState::Retracted:
        return Ui::Tone::accent;
    case LengthState::Disabled:
        return Ui::Tone::muted;
    default:
        return Ui::Tone::warn;
    }
}

std::string SectionKey(Page owner, const char* title)
{
    std::string key = std::string(Menu::InfoOf(owner).id) + ".";
    for (const char* c = title; *c; ++c) {
        const auto letter = static_cast<unsigned char>(*c);
        if (std::isalnum(letter)) {
            key.push_back(static_cast<char>(std::tolower(letter)));
        } else if (key.back() != '-' && key.back() != '.') {
            key.push_back('-');
        }
    }
    return key;
}


}

// ---- Registration -----------------------------------------------------------------

void DebugMenu::Register()
{
    if (registered_) {
        return;
    }
    if (!SKSEMenuFramework::IsInstalled()) {
        logger::error("SKSE Menu Framework not found; addon settings are unavailable in game");
        return;
    }
    // The framework's wrappers call their export without checking it exists; an
    // older framework would crash the game on the first missing one.
    for (const char* name : Menu::kFrameworkExports) {
        if (!GetMenuFrameworkFunction<void*>(name)) {
            logger::error("SKSE Menu Framework is too old: it has no {}. The addon menu was not added; "
                          "update SKSE Menu Framework.",
                name);
            return;
        }
    }

    prefs_ = savedPrefs_ = Menu::LoadPrefs();
    registered_ = true;
    if (prefs_.Classic()) {
        // Chosen in the installer or in the menu; read only here, at startup.
        classicActive_ = true;
        classic_.Register(kMenuSectionName);
        return;
    }
    instance_ = this;
    version_ = SKSE::PluginDeclaration::GetSingleton()->GetVersion().string(".");
    SKSEMenuFramework::SetSection(kMenuSectionName);
    SKSEMenuFramework::AddSectionItem("Control panel", RenderPanel);
    logger::info("Registered SKSE Menu Framework page (framework version {:.2f})",
        SKSEMenuFramework::GetMenuFrameworkVersion());
}

void __stdcall DebugMenu::RenderPanel()
{
    if (instance_) {
        instance_->DrawPanelFrame();
    }
}

// ---- Shared state ------------------------------------------------------------------

void DebugMenu::SetLastAction(std::string action)
{
    std::scoped_lock guard(sharedLock_);
    lastAction_ = std::move(action);
}

// One step back. An undo is not itself undoable.
void DebugMenu::SetUndo(std::string what, std::function<void()> action)
{
    undoWhat_ = std::move(what);
    undo_ = std::move(action);
}

DebugMenu::QuickValues DebugMenu::ShownQuick(const Settings& saved) const
{
    std::scoped_lock guard(quickLock_);
    if (quickPending_) {
        return *quickPending_;
    }
    return QuickValues{ saved.enabled, saved.smpHold, saved.sceneMode };
}

// The menu shows `next` at once; the save runs on the task thread, where Tick
// also runs. A newer change replaces one that has not run yet.
void DebugMenu::SubmitQuick(const QuickValues& next, std::string action, bool undoable)
{
    const auto before = ShownQuick(settings_.Snapshot());
    if (next == before) {
        return;
    }
    std::uint64_t ticket = 0;
    {
        std::scoped_lock guard(quickLock_);
        quickPending_ = next;
        ticket = ++quickTicket_;
    }
    if (undoable) {
        SetUndo("the last Dashboard setting", [this, before]() { SubmitQuick(before, "Undid the last change", false); });
    }
    auto* tasks = SKSE::GetTaskInterface();
    if (!tasks) {
        std::scoped_lock guard(quickLock_);
        quickPending_.reset();
        return;
    }
    tasks->AddTask([this, ticket, action = std::move(action)]() {
        QuickValues value;
        {
            std::scoped_lock guard(quickLock_);
            if (!quickPending_ || quickTicket_ != ticket) {
                return;
            }
            value = *quickPending_;
        }
        auto updated = settings_.Snapshot();
        // Scene mode is read by every tick; only these two change controller state.
        const bool controllerChange = updated.enabled != value.enabled || updated.smpHold != value.smpHold;
        updated.enabled = value.enabled;
        updated.smpHold = value.smpHold;
        updated.sceneMode = value.sceneMode;
        const bool saved = settings_.UpdateAndSave(std::move(updated));
        if (saved && controllerChange) {
            controller_.OnSettingsChanged();
        }
        {
            std::scoped_lock guard(quickLock_);
            if (quickTicket_ == ticket) {
                quickPending_.reset();
            }
        }
        saveFailed_ = !saved;
        SetLastAction(saved ? action : std::string("Could not write SPSArousalMorphs.ini"));
    });
}

void DebugMenu::QueueReload()
{
    if (auto* tasks = SKSE::GetTaskInterface()) {
        tasks->AddTask([this]() {
            settings_.Load();
            controller_.OnSettingsChanged();
            if (Presets::Scanned() || Presets::AnyEnabled(settings_.Snapshot())) {
                // Presets edited in BodySlide since the last read come along too.
                controller_.ScanPresets();
            }
            draftStale_ = true;
            npcDraftsStale_ = true;
            undoStale_ = true;
            saveFailed_ = false;
            SetLastAction("Settings file reloaded");
        });
    }
}

std::vector<std::string> DebugMenu::CollectWarnings(const Settings& saved, const LengthStatus& status) const
{
    std::vector<std::string> warnings;
    if (!controller_.SpsApiFound()) {
        warnings.emplace_back("SPS's API was not found, so arousal cannot be read. Check that Schlong Physics "
                              "Swapper is installed and up to date.");
    }
    if (saved.enabled && status.state == LengthState::NoMorphs) {
        warnings.emplace_back("No usable sliders in your list. Add one on the You page.");
    }
    if (status.dataReady && status.erectThreshold > 0.0F && saved.fullyExtendedArousal > status.erectThreshold) {
        warnings.push_back(std::format("Your 'fully extended' point ({:.0f}) is above SPS's erect point ({:.0f}).",
            saved.fullyExtendedArousal, status.erectThreshold));
    }
    if (saveFailed_) {
        warnings.emplace_back("The last change could not be written to SPSArousalMorphs.ini. Check that the file "
                              "is not read-only. The change works until you quit.");
    }
    return warnings;
}

std::vector<std::string> DebugMenu::UnsavedPages(const Settings& saved) const
{
    std::vector<std::string> names;
    if (PlayerDirty(saved)) {
        names.emplace_back("You");
    }
    for (const auto& npc : saved.npcs) {
        if (NpcDirty(saved, npc.Key())) {
            names.push_back(npc.name.empty() ? std::string("an NPC") : npc.name);
        }
    }
    return names;
}

void DebugMenu::SavePrefsIfChanged()
{
    if (prefs_ == savedPrefs_ || IsAnyItemActive()) {
        return;
    }
    savedPrefs_ = prefs_;
    if (auto* tasks = SKSE::GetTaskInterface()) {
        tasks->AddTask([copy = prefs_]() { (void)Menu::SavePrefs(copy); });
    }
}

void DebugMenu::OpenPage(Page page)
{
    prefs_.page = Menu::InfoOf(page).id;
    searchText_.fill('\0');
}

void DebugMenu::JumpTo(const Menu::Entry& entry)
{
    OpenPage(entry.page);
    prefs_.sections[SectionKey(entry.page, entry.section)] = true;
    Ui::Highlight(entry.id);
}

bool DebugMenu::BeginSection(Page owner, const char* title, bool openAtFirst, const char* entry)
{
    const auto key = SectionKey(owner, title);
    const auto stored = prefs_.sections.find(key);
    bool open = stored == prefs_.sections.end() ? openAtFirst : stored->second;
    if (Ui::SectionHeader(title, open)) {
        open = !open;
        prefs_.sections[key] = open;
        PushID(key.c_str());
        Ui::RestartAnimation("##open", 0.0F);
        PopID();
    }
    if (entry) {
        Ui::HighlightTarget(entry);
    }
    if (!open) {
        return false;
    }
    PushID(key.c_str());
    PushStyleVar(ImGuiStyleVar_Alpha, GetStyle()->Alpha * std::clamp(Ui::Animate("##open", 1.0F), 0.05F, 1.0F));
    Ui::BeginCard("##card");
    return true;
}

void DebugMenu::EndSection()
{
    Ui::EndCard();
    PopStyleVar();
    PopID();
}

// ---- Frame -----------------------------------------------------------------------

void DebugMenu::DrawPanelFrame()
{
    if (undoStale_.exchange(false)) {
        SetUndo({}, nullptr);
    }
    {
        const Theme::Scope theme(prefs_.uiScale);
        Ui::BeginFrame(prefs_.animations);
        PushStyleColor(ImGuiCol_ChildBg, Theme::kBackground);
        (void)BeginChild("##sam-panel", ImVec2{ 0.0F, 0.0F },
            ImGuiChildFlags_Border | ImGuiChildFlags_AlwaysUseWindowPadding,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NavFlattened);
        PopStyleColor();
        DrawPanel();
        EndChild();
    }
    SavePrefsIfChanged();
}

void DebugMenu::DrawPanel()
{
    // Copies only: the settings store and the controller status are filled by
    // the task thread and read here under their own locks.
    const auto saved = settings_.Snapshot();
    const auto status = controller_.Status();
    const auto warnings = CollectWarnings(saved, status);
    SyncDrafts(saved);

    const auto page = Menu::PageFromId(prefs_.page);
    const float strip = GetFrameHeight() + GetStyle()->WindowPadding.y * 2.0F;
    const float spacing = Ui::Em(Theme::kItemSpacingY);
    const bool iconsOnly = GetContentRegionAvail().x < Ui::Em(Theme::kSidebarIconsBelow);
    constexpr int fixed = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
        ImGuiWindowFlags_NavFlattened;
    constexpr int padded = ImGuiChildFlags_AlwaysUseWindowPadding;

    PushStyleColor(ImGuiCol_ChildBg, Theme::kPanel);
    (void)BeginChild("##top", ImVec2{ 0.0F, strip }, padded, fixed);
    DrawTopStrip(saved, status);
    EndChild();

    const float body = std::max(Ui::Em(4.0F), GetContentRegionAvail().y - strip - spacing);
    const float sidebar = Ui::Em(iconsOnly ? Theme::kSidebarIconWidth : Theme::kSidebarWidth) +
        GetStyle()->WindowPadding.x;
    const bool searching = searchText_[0] != '\0';
    (void)BeginChild("##pages", ImVec2{ sidebar, body }, padded, ImGuiWindowFlags_NavFlattened);
    for (std::size_t i = 0; i < Menu::kPageCount; ++i) {
        const auto item = static_cast<Page>(i);
        DrawPageButton(item, item == page && !searching, iconsOnly, item == Page::dashboard && !warnings.empty());
    }
    EndChild();
    PopStyleColor();

    SameLine();
    // Each page keeps its own scroll position, and fades in when it is opened.
    const std::string contentId = std::string("##content-") + (searching ? "search" : Menu::InfoOf(page).id);
    if (shownContent_ != contentId) {
        shownContent_ = contentId;
        Ui::RestartAnimation("##page-fade", 0.0F);
    }
    PushStyleVar(ImGuiStyleVar_Alpha,
        GetStyle()->Alpha * std::clamp(Ui::Animate("##page-fade", 1.0F), 0.05F, 1.0F));
    (void)BeginChild(contentId.c_str(), ImVec2{ 0.0F, body }, padded, ImGuiWindowFlags_NavFlattened);
    if (searching) {
        DrawSearchResults();
    } else {
        switch (page) {
        case Page::you:
            DrawPlayer(saved, status);
            break;
        case Page::npcs:
            DrawNpcs(saved);
            break;
        case Page::presets:
            DrawPresets(saved);
            break;
        case Page::settings:
            DrawMenuSettings(saved);
            break;
        case Page::help:
            DrawHelp();
            break;
        default:
            DrawDashboard(saved, status, warnings);
            break;
        }
    }
    EndChild();
    PopStyleVar();
    if (!searching) {
        TrackDraftUndo(page);
    }

    PushStyleColor(ImGuiCol_ChildBg, Theme::kPanel);
    (void)BeginChild("##status", ImVec2{ 0.0F, strip }, padded, fixed);
    DrawStatusStrip(saved, warnings, searching ? Page::dashboard : page);
    EndChild();
    PopStyleColor();
}

void DebugMenu::DrawTopStrip(const Settings& saved, const LengthStatus& status)
{
    const float spacing = Ui::Em(Theme::kItemSpacingX);
    const float top = GetCursorPosY();
    const float left = GetCursorPosX();
    const float right = left + GetContentRegionAvail().x;
    const bool searching = searchText_[0] != '\0';
    const auto clearText = Ui::Icon(Theme::kIconClose).empty() ? "x" : "";
    const float clear = searching ? Ui::ButtonWidth(clearText, Theme::kIconClose) + spacing : 0.0F;
    const float box = std::clamp((right - left) * Theme::kSearchShare, Ui::Em(Theme::kSearchMinimumWidth),
        Ui::Em(Theme::kSearchWidth));

    const bool enabled = ShownQuick(saved).enabled;
    const char* power = enabled ? "ON" : "OFF";
    const std::string state = LengthController::StateName(status.state);
    // The state gives way first, then the version, then the name shortens.
    float room = right - left - box - clear - Ui::PillWidth(power) - spacing * 3.0F;
    const auto name = Ui::Fit(kPluginName, std::max(0.0F, room));
    room -= CalcTextSize(name.c_str()).x;
    AlignTextToFramePadding();
    Ui::Label(name, Theme::kAccent);
    SameLine(0.0F, spacing);
    const float versionWidth = CalcTextSize(version_.c_str()).x + spacing;
    if (versionWidth <= room) {
        Ui::Label(version_, Theme::kTextMuted);
        SameLine(0.0F, spacing);
        room -= versionWidth;
    }
    const float pillY = top + (GetFrameHeight() - GetFontSize()) * 0.5F - Ui::Em(Theme::kPillPaddingY);
    SetCursorPosY(pillY);
    Ui::Pill(power, enabled ? Ui::Tone::good : Ui::Tone::warn);
    Ui::Tooltip(enabled ? "The mod is on. Turn it off on the Dashboard." : "The mod is off. Turn it on on the Dashboard.");
    if (enabled) {
        const float stateRoom = room - spacing - Ui::Em(Theme::kPillPaddingX) * 2.0F;
        if (stateRoom > Ui::Em(3.0F)) {
            SameLine(0.0F, spacing);
            SetCursorPosY(pillY);
            Ui::Pill(Ui::Fit(state, stateRoom), StateTone(status.state));
            Ui::Tooltip(state);
        }
    }

    SameLine();
    SetCursorPosX(right - box - clear);
    SetCursorPosY(top);
    SetNextItemWidth(box);
    const auto hint = Ui::Icon(Theme::kIconSearch) + "Search settings";
    (void)InputTextWithHint("##search", hint.c_str(), searchText_.data(), searchText_.size());
    Ui::Tooltip("Finds a setting by name or description. Pick a result to go to it.");
    if (searching) {
        SameLine(0.0F, spacing);
        SetCursorPosY(top);
        if (Ui::Button("clear-search", clearText, Theme::kIconClose, Ui::ButtonKind::quiet)) {
            searchText_.fill('\0');
        }
        Ui::Tooltip("Clear the search");
    }
}

void DebugMenu::DrawPageButton(Page page, bool active, bool iconsOnly, bool warn)
{
    const auto& info = Menu::InfoOf(page);
    PushID(info.id);
    for (const int color : { ImGuiCol_Button, ImGuiCol_ButtonHovered, ImGuiCol_ButtonActive }) {
        PushStyleColor(color, Theme::kClear);
    }
    const bool pressed = Button("##page", ImVec2{ GetContentRegionAvail().x, 0.0F });
    PopStyleColor(3);
    const bool hovered = IsItemHovered();
    if (iconsOnly) {
        Ui::Tooltip(info.label);
    }
    const float lit = Ui::Animate("##lit", active ? 1.0F : hovered ? 0.5F : 0.0F);
    const float marker = Ui::Animate("##marker", active ? 1.0F : 0.0F);

    const auto minimum = GetItemRectMin();
    const auto maximum = GetItemRectMax();
    auto* list = GetWindowDrawList();
    Draw::AddRectFilled(list, minimum, maximum, GetColorU32(Theme::Fade(Theme::kRaised, lit)),
        Ui::Em(Theme::kRounding), 0);
    const float inset = (maximum.y - minimum.y) * 0.5F * (1.0F - marker * 0.6F);
    if (marker > 0.1F) {
        Draw::AddRectFilled(list, ImVec2{ minimum.x, minimum.y + inset },
            ImVec2{ minimum.x + Ui::Em(Theme::kSidebarMarker), maximum.y - inset }, GetColorU32(Theme::kAccent),
            Ui::Em(Theme::kSidebarMarker) * 0.5F, 0);
    }

    const auto icon = Ui::IconOr(info.icon, "");
    const auto color = GetColorU32(Theme::Mix(Theme::kTextMuted, active ? Theme::kAccent : Theme::kText, lit));
    const float y = minimum.y + (maximum.y - minimum.y - GetFontSize()) * 0.5F;
    const float column = Ui::Em(Theme::kIconColumn);
    const float columnStart = iconsOnly ? minimum.x + (maximum.x - minimum.x - column) * 0.5F :
                                          minimum.x + Ui::Em(Theme::kSidebarMarker);
    // Without icons in the font the first letter stands in on a narrow list.
    const std::string sign = !icon.empty() ? icon : iconsOnly ? std::string(info.label, 1) : std::string();
    if (!sign.empty()) {
        Draw::AddText(list, ImVec2{ columnStart + (column - CalcTextSize(sign.c_str()).x) * 0.5F, y }, color,
            sign.c_str());
    }
    if (!iconsOnly) {
        const float textX = columnStart + (sign.empty() ? Ui::Em(Theme::kFramePaddingX) : column);
        Draw::AddText(list, ImVec2{ textX, y }, color, info.label);
    }
    if (warn) {
        const float dot = Ui::Em(Theme::kChangedDot);
        Draw::AddCircleFilled(list, ImVec2{ maximum.x - dot * 2.5F, minimum.y + dot * 2.5F }, dot,
            GetColorU32(Theme::kWarn), 0);
    }
    PopID();
    if (pressed) {
        OpenPage(page);
    }
}

void DebugMenu::DrawSearchResults()
{
    const auto found = Menu::Search(searchText_.data());
    Ui::Heading("Search", found.empty() ? "Nothing matches. Try another word." : "Pick a result to go to it.");
    const Menu::Entry* chosen = nullptr;
    for (const auto* entry : found) {
        PushID(entry->id);
        Ui::BeginCard("##result");
        const auto& page = Menu::InfoOf(entry->page);
        if (Ui::Button("go", entry->label, page.icon, Ui::ButtonKind::quiet)) {
            chosen = entry;
        }
        SameLine();
        AlignTextToFramePadding();
        Ui::Label(std::string(page.label) + ", " + entry->section, Theme::kTextMuted);
        Ui::Note(entry->tip);
        Ui::EndCard();
        PopID();
    }
    if (chosen) {
        JumpTo(*chosen);
    }
}

void DebugMenu::DrawStatusStrip(const Settings& saved, const std::vector<std::string>& warnings, Page page)
{
    AlignTextToFramePadding();
    bool pending = savesPending_ > 0;
    {
        std::scoped_lock guard(quickLock_);
        pending = pending || quickPending_.has_value();
    }
    const auto unsaved = UnsavedPages(saved);
    if (pending) {
        Ui::Label("Saving...", Theme::kWarn);
        Ui::Tooltip("The change is being written to SPSArousalMorphs.ini.");
    } else if (saveFailed_) {
        Ui::Label("Could not save", Theme::kBad);
        Ui::Tooltip("SPSArousalMorphs.ini could not be written. Check that it is not read-only.");
    } else if (!unsaved.empty()) {
        std::string pages;
        for (const auto& name : unsaved) {
            pages += (pages.empty() ? "" : ", ") + name;
        }
        Ui::Label("Unsaved: " + pages, Theme::kWarn);
        Ui::Tooltip("Open that page and press Apply to save, or Discard to drop the edits.");
    } else {
        Ui::Label("Saved", Theme::kGood);
        Ui::Tooltip("Dashboard settings save at once. The You and NPC pages save with Apply.");
    }

    // Apply and Discard belong to the page on screen.
    const NpcSetting* npc = page == Page::npcs ? SelectedNpc(saved) :
        page == Page::presets                  ? PresetNpc(saved) :
                                                 nullptr;
    const bool playerPage = page == Page::you || (page == Page::presets && !npc);
    const bool pageDirty = !pending && ((playerPage && PlayerDirty(saved)) || (npc && NpcDirty(saved, npc->Key())));

    std::string lastAction;
    {
        std::scoped_lock guard(sharedLock_);
        lastAction = lastAction_;
    }
    const std::string warningText = std::to_string(warnings.size()) + (warnings.size() == 1 ? " warning" : " warnings");
    const float spacing = Ui::Em(Theme::kItemSpacingX);
    const float applyWidth = pageDirty ? Ui::ButtonWidth("Apply") + Ui::ButtonWidth("Discard") + spacing * 2.0F : 0.0F;
    const float undoWidth = Ui::ButtonWidth("Undo", Theme::kIconUndo);
    const float warningWidth = warnings.empty() ? 0.0F : Ui::ButtonWidth(warningText, Theme::kIconWarning) + spacing;
    SameLine(0.0F, spacing * 2.0F);
    const float right = GetCursorPosX() + GetContentRegionAvail().x;
    const float buttons = right - applyWidth - undoWidth - warningWidth;
    const float room = buttons - spacing * 2.0F - GetCursorPosX();
    if (!lastAction.empty() && room > Ui::Em(4.0F)) {
        Ui::Label(Ui::Fit(lastAction, room), Theme::kTextMuted);
        Ui::Tooltip(lastAction);
        SameLine();
    }
    SetCursorPosX(buttons);
    if (pageDirty) {
        const std::string whose = npc ? (npc->name.empty() ? std::string("this NPC") : npc->name) : std::string("you");
        if (Ui::Button("apply", "Apply")) {
            if (npc) {
                ApplyNpc(npc->Key());
            } else {
                ApplyPlayer();
            }
        }
        Ui::Tooltip("Saves the edits for " + whose + " to SPSArousalMorphs.ini and uses them at once.");
        SameLine(0.0F, spacing);
        if (Ui::Button("discard", "Discard", 0, Ui::ButtonKind::quiet)) {
            if (npc) {
                DiscardNpc(saved, npc->Key());
            } else {
                DiscardPlayer(saved);
            }
        }
        Ui::Tooltip("Drops the edits for " + whose + " and shows the saved values again. Undo brings them back.");
        SameLine(0.0F, spacing);
    }
    const bool canUndo = static_cast<bool>(undo_);
    BeginDisabled(!canUndo);
    if (Ui::Button("undo", "Undo", Theme::kIconUndo, Ui::ButtonKind::quiet) && undo_) {
        const auto action = std::move(undo_);
        SetUndo({}, nullptr);
        action();
    }
    EndDisabled();
    Ui::Tooltip(canUndo ? "Takes back " + undoWhat_ + "." : std::string("Takes back the last change."), {},
        canUndo ? nullptr : "There is no change to take back.");
    if (!warnings.empty()) {
        SameLine(0.0F, spacing);
        if (Ui::Button("warnings", warningText, Theme::kIconWarning, Ui::ButtonKind::quiet)) {
            OpenPage(Page::dashboard);
        }
        std::string all;
        for (const auto& warning : warnings) {
            all += (all.empty() ? "" : "\n\n") + warning;
        }
        Ui::Tooltip(all);
    }
}

// ---- Shared actions -----------------------------------------------------------------

void DebugMenu::DrawAddNpcButton()
{
    const auto& entry = Menu::Find("add-npc");
    if (Ui::Button("add-npc", entry.label, Theme::kIconAdd)) {
        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([this]() { AddCrosshairNpc(); });
        }
    }
    Ui::Tooltip(entry.tip);
    Ui::HighlightTarget(entry.id);
}

void DebugMenu::DrawReloadButton()
{
    const auto& entry = Menu::Find("reload");
    if (Ui::Button("reload", entry.label, Theme::kIconReload, Ui::ButtonKind::quiet)) {
        QueueReload();
    }
    Ui::Tooltip(entry.tip);
    Ui::HighlightTarget(entry.id);
}

void DebugMenu::DrawEmergencyButton(const Settings& saved)
{
    const auto& entry = Menu::Find("emergency");
    if (Ui::ConfirmButton("emergency", entry.label, "Turn off and clear?", Theme::kIconPower)) {
        auto next = ShownQuick(saved);
        next.enabled = false;
        SubmitQuick(next, "Turned off and cleared the morphs");
    }
    Ui::Tooltip(entry.tip);
    Ui::HighlightTarget(entry.id);
}

// ---- Dashboard ---------------------------------------------------------------------

void DebugMenu::DrawDashboard(const Settings& saved, const LengthStatus& status,
    const std::vector<std::string>& warnings)
{
    Ui::Heading("Dashboard", "What is happening now. Quick settings save at once.");
    const auto quick = ShownQuick(saved);

    if (BeginSection(Page::dashboard, "Right now")) {
        const std::string state = LengthController::StateName(status.state);
        Ui::Pill(state, StateTone(status.state));
        const bool apiFound = controller_.SpsApiFound();
        const std::string api = apiFound ? "SPS API found" : "SPS API not found";
        Ui::SameLineIfRoom(Ui::PillWidth(api));
        Ui::Pill(api, apiFound ? Ui::Tone::good : Ui::Tone::bad);
        if (saved.enabled && saved.smpHold) {
            const std::string hold = status.holdingSMP ?
                (status.settlingBeforeRelease ? "Physics hold: settling" : "Physics hold: active") :
                "Physics hold: not needed";
            Ui::SameLineIfRoom(Ui::PillWidth(hold));
            Ui::Pill(hold, status.holdingSMP ? Ui::Tone::accent : Ui::Tone::muted);
            Ui::Tooltip(Menu::Find("smp-hold").tip);
        }
        if (saved.enabled && saved.bulge.enabled) {
            const std::string concealed = status.concealed ? "Concealed: bulge shown" : "Not concealed";
            Ui::SameLineIfRoom(Ui::PillWidth(concealed));
            Ui::Pill(concealed, status.concealed ? Ui::Tone::accent : Ui::Tone::muted);
        }
        Ui::Gap();

        const bool known = status.dataReady;
        DrawLiveBars("player", known, status.arousal, saved.startGrowingArousal, saved.fullyExtendedArousal,
            status.erectThreshold, known, status.currentExtension, status.targetExtension);

        if (!saved.enabled) {
            Ui::Note("The mod is off. Turn it on below.");
        } else if (!known) {
            Ui::Note("Waiting for arousal from SPS.");
        }
        for (const auto& warning : warnings) {
            Ui::Note(warning, Ui::Tone::warn);
        }
        EndSection();
    }

    if (BeginSection(Page::dashboard, "Quick settings")) {
        const QuickValues defaults{ Settings{}.enabled, Settings{}.smpHold, Settings{}.sceneMode };
        auto next = quick;
        if (Ui::BeginRows("##quick")) {
            {
                const auto row = RowFor("enabled", quick.enabled != defaults.enabled);
                Ui::BeginRow(row);
                (void)Ui::Toggle("##value", next.enabled);
                if (Ui::EndRow(row)) {
                    next.enabled = defaults.enabled;
                }
            }
            const char* off = quick.enabled ? nullptr : "The mod is off, so this does nothing right now.";
            {
                const auto row = RowFor("smp-hold", quick.smpHold != defaults.smpHold, off);
                Ui::BeginRow(row);
                (void)Ui::Toggle("##value", next.smpHold);
                if (Ui::EndRow(row)) {
                    next.smpHold = defaults.smpHold;
                }
            }
            {
                const auto row = RowFor("scene-mode", quick.sceneMode != defaults.sceneMode, off);
                Ui::BeginRow(row);
                int choice = std::clamp(next.sceneMode, 0, static_cast<int>(Menu::kSceneNames.size()) - 1);
                if (Ui::Dropdown("##value", choice, Menu::kSceneNames)) {
                    next.sceneMode = choice;
                }
                if (Ui::EndRow(row)) {
                    next.sceneMode = defaults.sceneMode;
                }
            }
            Ui::EndRows();
        }
        if (!(next == quick)) {
            std::string action;
            if (next.enabled != quick.enabled) {
                action = next.enabled ? "Mod turned on" : "Mod turned off";
            } else if (next.smpHold != quick.smpHold) {
                action = next.smpHold ? "Physics hold turned on" : "Physics hold turned off";
            } else {
                action = std::string("During a scene: ") + Menu::kSceneNames[static_cast<std::size_t>(next.sceneMode)];
            }
            SubmitQuick(next, std::move(action));
        }
        EndSection();
    }

    if (BeginSection(Page::dashboard, "NPCs", true, "npc-overview")) {
        if (saved.npcs.empty()) {
            Ui::Note("No NPCs yet. Look at one and press Add the NPC I am looking at.");
        } else if (BeginTable("##npc-rows", 3, ImGuiTableFlags_SizingStretchProp)) {
            TableSetupColumn("name", 0, Theme::kNameColumn);
            TableSetupColumn("state", 0, 1.0F - Theme::kNameColumn * 1.5F);
            TableSetupColumn("length", 0, Theme::kNameColumn * 0.5F);
            std::string open;
            for (const auto& npc : saved.npcs) {
                const auto key = npc.Key();
                const auto npcStatus = npcs_.Status(key);
                PushID(key.c_str());
                TableNextRow();
                TableSetColumnIndex(0);
                const auto name = npc.name.empty() ? std::string("Unnamed") : npc.name;
                if (Ui::Button("open", Ui::Fit(name, GetContentRegionAvail().x - Ui::Em(Theme::kFramePaddingX) * 2.0F),
                        0, Ui::ButtonKind::quiet)) {
                    open = key;
                }
                Ui::Tooltip("Open this NPC on the NPCs page.");
                TableSetColumnIndex(1);
                AlignTextToFramePadding();
                const std::string text = !npc.enabled ? std::string("Turned off for this NPC") :
                    npcStatus                         ? std::string(npcStatus->state) :
                                                        std::string("Waiting for a loaded game");
                Ui::Label(Ui::Fit(text, GetContentRegionAvail().x), Theme::kTextMuted);
                Ui::Tooltip(text);
                TableSetColumnIndex(2);
                const float length = npcStatus ? npcStatus->currentExtension : 0.0F;
                Ui::MiniBar("##length", npcStatus ? length : 0.0F, length >= 0.999F ? Ui::Tone::good : Ui::Tone::accent);
                if (npcStatus) {
                    Ui::Tooltip(std::format("Length now {}, target {}", Percent(npcStatus->currentExtension),
                        Percent(npcStatus->targetExtension)));
                }
                PopID();
            }
            EndTable();
            if (!open.empty()) {
                selectedNpc_ = open;
                OpenPage(Page::npcs);
            }
        }
        Ui::Note(std::format("{} of {} NPCs", saved.npcs.size(), kMaximumNpcs));
        EndSection();
    }

    if (BeginSection(Page::dashboard, "Quick actions")) {
        DrawAddNpcButton();
        Ui::SameLineIfRoom(Ui::ButtonWidth(Menu::Find("reload").label, Theme::kIconReload));
        DrawReloadButton();
        Ui::SameLineIfRoom(Ui::ButtonWidth(Menu::Find("emergency").label, Theme::kIconPower));
        DrawEmergencyButton(saved);
        std::string message;
        {
            std::scoped_lock guard(sharedLock_);
            message = npcMessage_;
        }
        if (!message.empty()) {
            Ui::Note(message, Ui::Tone::accent);
        }
        EndSection();
    }
}

// ---- Settings -----------------------------------------------------------------------

void DebugMenu::DrawMenuSettings(const Settings& saved)
{
    Ui::Heading("Settings", "How this menu looks, and tools for when something goes wrong.");

    if (BeginSection(Page::settings, "Menu look")) {
        if (Ui::BeginRows("##look")) {
            {
                const auto row = RowFor("ui-scale", std::abs(prefs_.uiScale - 1.0F) > 0.001F);
                Ui::BeginRow(row);
                if (!scaleEditing_) {
                    shownScale_ = prefs_.uiScale * 100.0F;
                }
                // The new size is used once the control is let go; resizing under
                // the pointer would move the slider away from it.
                if (Ui::Slider("##value", shownScale_, Menu::kMinimumUiScale * 100.0F,
                        Menu::kMaximumUiScale * 100.0F, 5.0F, "%.0f%%")) {
                    scaleEditing_ = true;
                }
                if (Ui::EndRow(row)) {
                    prefs_.uiScale = 1.0F;
                    scaleEditing_ = false;
                }
            }
            {
                const auto row = RowFor("menu-style", prefs_.Classic());
                Ui::BeginRow(row);
                int choice = prefs_.Classic() ? 1 : 0;
                if (Ui::Dropdown("##value", choice, Menu::kStyleNames)) {
                    prefs_.style = choice == 1 ? "classic" : "modern";
                }
                if (Ui::EndRow(row)) {
                    prefs_.style = "modern";
                }
            }
            {
                const auto row = RowFor("animations", !prefs_.animations);
                Ui::BeginRow(row);
                (void)Ui::Toggle("##value", prefs_.animations);
                if (Ui::EndRow(row)) {
                    prefs_.animations = true;
                }
            }
            Ui::EndRows();
        }
        if (prefs_.Classic()) {
            Ui::Note("The classic pages replace this control panel after you restart the game.", Ui::Tone::warn);
        }
        if (scaleEditing_ && !IsAnyItemActive()) {
            prefs_.uiScale = std::clamp(shownScale_ / 100.0F, Menu::kMinimumUiScale, Menu::kMaximumUiScale);
            scaleEditing_ = false;
        }
        EndSection();
    }

    if (BeginSection(Page::settings, "Update speed", false)) {
        Ui::Note("Set in SPSArousalMorphs.ini only. Use Reload settings file after editing it.");
        if (Ui::BeginRows("##speed")) {
            for (const auto& [id, value] :
                { std::pair{ "player-update", saved.playerUpdateSeconds }, std::pair{ "npc-read", saved.npcReadSeconds } }) {
                const auto row = RowFor(id, false);
                Ui::BeginRow(row);
                AlignTextToFramePadding();
                Ui::Label(std::format("{:.2f} s", value), Theme::kText);
                (void)Ui::EndRow(row);
            }
            Ui::EndRows();
        }
        EndSection();
    }

    if (BeginSection(Page::settings, "Troubleshooting")) {
        DrawReloadButton();
        Ui::SameLineIfRoom(Ui::ButtonWidth(Menu::Find("emergency").label, Theme::kIconPower));
        DrawEmergencyButton(saved);
        Ui::Note("Turn off and clear morphs only removes the morphs this mod added. Other mods' morphs stay.");
        EndSection();
    }
}

// ---- Help ---------------------------------------------------------------------------

void DebugMenu::DrawHelp()
{
    Ui::Heading("Help", "Answers to the usual questions.");

    if (BeginSection(Page::help, "A slider does nothing", true, "help-nothing")) {
        Ui::Note("A slider name works only when that slider was built into the body mesh you are wearing (its .tri "
                 "file). Being in a BodySlide project is not enough, and RaceMenu reports no error.");
        Ui::Note("Build the body in BodySlide with the slider, then check the name. The console command "
                 "'skee morphnames' lists the names RaceMenu knows.");
        EndSection();
    }
    if (BeginSection(Page::help, "Bulge under clothes", false, "help-bulge")) {
        Ui::Note("The bulge slider is driven only while Schlongs of Skyrim conceals the penis: the outfit gives the "
                 "body slot 52. On revealing outfits and naked it is cleared.");
        Ui::Note("The outfit itself must be built in BodySlide with the bulge slider (for example Penis_Bulge), or "
                 "nothing changes.");
        EndSection();
    }
    if (BeginSection(Page::help, "Scenes", false, "help-scenes")) {
        Ui::Note("Follow role: fully extended only while penetrating; otherwise the length from just before the "
                 "scene. Needs SPS with API V4 (you) or V5 (NPCs); older SPS holds full extension in every scene.");
        Ui::Note("Always fully extended: for the whole scene. Keep the length: it never changes during a scene.");
        EndSection();
    }
    if (BeginSection(Page::help, "BodySlide presets", false, "help-presets")) {
        Ui::Note("On the Presets page, pick a soft and an erect BodySlide preset. Every slider that differs between "
                 "them moves from the soft value to the erect value as arousal rises, with the timing from the You "
                 "or NPC page.");
        Ui::Note("Make the soft preset by saving a copy of your preset in BodySlide and changing only the genital "
                 "sliders. Keep building your body with the erect preset: the mod adds the soft shape on top of the "
                 "built mesh. Low and High weight are blended by each character's weight, like BodySlide does.");
        Ui::Note("A slider switched on in your slider list uses that entry. To move from one preset to the other "
                 "with nothing else in the way, turn on Turn off my slider list on the Presets page.");
        Ui::Note("After saving presets in BodySlide, press Refresh presets.");
        EndSection();
    }
    if (BeginSection(Page::help, "Physics hold", false, "help-physics")) {
        Ui::Note("While your sliders grow past SPS's erect point, the mod briefly asks SPS to keep SMP physics, then "
                 "hands control back. Growth looked smoother with it on in testing. Turn it off if you want SPS "
                 "alone to decide. NPCs never use it.");
        EndSection();
    }
    if (BeginSection(Page::help, "This menu", false, "help-menu")) {
        Ui::Note("Dashboard settings save at once. The You and NPC pages keep your edits until you press Apply in "
                 "the bottom bar; Discard drops them. Undo takes back the last change of either kind.");
        Ui::Note("A dot beside a setting means it differs from the default; the arrow button puts the default back.");
        Ui::Note("If SKSE Menu Framework freezes the game while the menu is open (its FreezeTimeOnMenu option), "
                 "arousal does not change, so the bars stand still until you close the menu.");
        EndSection();
    }
}

}
