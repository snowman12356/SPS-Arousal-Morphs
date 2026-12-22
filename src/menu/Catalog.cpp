#include "PCH.h"

#include "menu/Catalog.h"

#include "menu/Theme.h"

#include <cctype>

namespace SPSArousalMorphs::Menu {
namespace {

constexpr std::array<PageInfo, kPageCount> kPages{ {
    { "dashboard", "Dashboard", Theme::kIconDashboard },
    { "you", "You", Theme::kIconYou },
    { "npcs", "NPCs", Theme::kIconNpcs },
    { "presets", "Presets", Theme::kIconPresets },
    { "settings", "Settings", Theme::kIconSettings },
    { "help", "Help", Theme::kIconHelp },
} };

constexpr Entry kEntries[]{
    { "arousal", Page::dashboard, "Right now", "Arousal",
        "Your arousal as SPS reports it. The marks show where growth starts, where it is full, and SPS's erect point.",
        "" },
    { "length", Page::dashboard, "Right now", "Length",
        "How far your sliders are extended now. The mark shows where they are heading.", "" },
    { "enabled", Page::dashboard, "Quick settings", "Mod is on",
        "Drives the sliders from arousal, for you and your NPCs. Off removes every morph the mod added. Saves at once.",
        "Off" },
    { "smp-hold", Page::dashboard, "Quick settings", "Hold SMP briefly while growing",
        "Keeps physics steady while the sliders grow, then hands control back to SPS. Off lets SPS alone decide. "
        "Applies to you only. Saves at once.",
        "On" },
    { "scene-mode", Page::dashboard, "Quick settings", "During a scene",
        "What the sliders do while you or an NPC is in a SexLab or OStim scene. Follow role: fully extended only while "
        "penetrating, otherwise the length from before the scene. Always fully extended: for the whole scene. Keep the "
        "length: it never changes during a scene. Saves at once.",
        "Follow role" },
    { "npc-overview", Page::dashboard, "NPCs", "Your NPCs",
        "Every NPC you added, with what it is doing and how far its sliders are extended. Pick one to open the NPCs page.",
        "" },
    { "add-npc", Page::dashboard, "Quick actions", "Add the NPC I am looking at",
        "Adds the NPC under your crosshair. Its timing starts from your settings and its slider list starts empty.", "" },
    { "reload", Page::settings, "Troubleshooting", "Reload settings file",
        "Reads SPSArousalMorphs.ini again, for edits made outside the game. Unsaved edits are dropped.",
        "" },
    { "emergency", Page::settings, "Troubleshooting", "Turn off and clear morphs",
        "Turns the mod off and removes every morph it added. Other mods' morphs are not touched.", "" },

    { "ui-scale", Page::settings, "Menu look", "UI scale",
        "Makes the whole menu larger or smaller. At 100% the text fits a 1080p screen; larger screens use the font's "
        "full size. Saved in SPSArousalMorphs_Menu.ini.",
        "100%" },
    { "menu-style", Page::settings, "Menu look", "Menu style",
        "Control panel: this menu. Classic pages: the older Overview, You and NPCs pages with one page per NPC. "
        "Takes effect after you restart the game. Saved in SPSArousalMorphs_Menu.ini.",
        "Control panel" },
    { "animations", Page::settings, "Menu look", "Animations",
        "Fades, sliding bars and switches, about 0.15 s each. Off shows every change at once.", "On" },
    { "player-update", Page::settings, "Update speed", "Your morphs update every",
        "How often your sliders move. Set in the INI only: [General] PlayerUpdateSeconds, 0.02 to 0.25.", "0.05 s" },
    { "npc-read", Page::settings, "Update speed", "NPC arousal is read every",
        "How often NPC arousal is read from SPS. Set in the INI only: [General] NpcReadSeconds, 0.1 to 10.", "1.0 s" },

    { "you-live", Page::you, "Right now", "Your arousal and length",
        "Live values, with the marks at the points you are editing, so you can see where growth would start.", "" },
    { "start-growing", Page::you, "When it grows", "Starts growing at",
        "Below this arousal the sliders stay at their Retracted value. Must be lower than Fully extended at.",
        "20" },
    { "fully-extended", Page::you, "When it grows", "Fully extended at",
        "From this arousal the sliders are at their Extended value. Best at or below SPS's erect point.", "60" },
    { "extend-time", Page::you, "How fast", "Time to extend", "Seconds from retracted to fully extended.", "3.0 s" },
    { "retract-time", Page::you, "How fast", "Time to retract", "Seconds from fully extended to retracted.", "3.0 s" },
    { "sliders", Page::you, "Sliders to move", "Sliders to move",
        "BodySlide sliders that move between their Retracted and Extended value, such as Penis_Length. Up to 32.",
        "" },
    { "morph-override", Page::you, "Sliders to move", "Override presets",
        "Keeps this slider working when Turn off my slider list is on, using its Retracted and Extended values instead "
        "of the preset's.",
        "Off" },
    { "bones", Page::you, "Bone transforms", "Genital bone size, thickness, length and angle",
        "The genital parts, shaped by arousal and body weight like SOS Grower - Extended.", "" },
    { "morph-start", Page::you, "Sliders to move", "Starts at growth",
        "The slider waits at its Retracted value until growth passes this. Shrinking runs the same in reverse.",
        "0%" },
    { "morph-end", Page::you, "Sliders to move", "Ends at growth",
        "The slider reaches its Extended value when growth gets here, and stays there for the rest.", "100%" },
    { "morphs-all", Page::you, "Sliders to move", "All sliders",
        "Turns every slider in the list off or on at once. Off sliders are not moved and the mod clears what it added "
        "to them; nothing is deleted. Works at once, without Apply.",
        "On" },
    { "morph-on", Page::you, "Sliders to move", "Slider on",
        "Off: this slider is not moved and the mod clears what it added to it. Other mods' values stay.", "On" },
    { "morph-name", Page::you, "Sliders to move", "Slider name",
        "The BodySlide slider name, for example Penis_Length. It must be built into the body mesh you wear.", "" },
    { "morph-retracted", Page::you, "Sliders to move", "Retracted",
        "The slider value below the growth point. -3 to 3.", "-0.50" },
    { "morph-extended", Page::you, "Sliders to move", "Extended",
        "The slider value at full extension. -3 to 3.", "0.00" },
    { "add-slider", Page::you, "Sliders to move", "Add slider",
        "Adds a BodySlide slider by name. Press Enter or the button.", "" },
    { "bulge", Page::you, "Bulge under clothes", "Show a bulge when concealed",
        "An outfit slider driven by arousal only while SOS conceals the penis. The outfit must be built with it.",
        "Off" },
    { "bulge-name", Page::you, "Bulge under clothes", "Outfit slider",
        "The BodySlide slider on concealing outfits. A list entry with the same name is replaced by this one.",
        "Penis_Bulge" },
    { "bulge-soft", Page::you, "Bulge under clothes", "Size when soft",
        "The bulge value at low arousal. It grows to the erect size with arousal; set both the same for a fixed size.",
        "0.20" },
    { "bulge-erect", Page::you, "Bulge under clothes", "Size when erect", "The bulge value at full arousal.",
        "0.80" },
    { "reset-you", Page::you, "Reset", "Reset page to defaults",
        "Puts timing, sliders, bones, bulge and presets back to the defaults in your edits. Nothing is saved until you "
        "press Apply.",
        "" },

    { "npcs", Page::npcs, "NPC list", "Your NPCs",
        "Every NPC you added. Pick one to see and edit it. Each NPC has its own timing, sliders and bulge.", "" },
    { "npc-enabled", Page::npcs, "This NPC", "Enabled for this NPC",
        "Off: this NPC is not driven and the mod clears what it added. Saved with Apply.", "On" },
    { "remove-npc", Page::npcs, "This NPC", "Remove this NPC",
        "Removes the NPC from the list and clears the morphs the mod added to it. Saves at once.", "" },

    { "presets-for", Page::presets, "Presets", "For",
        "Whose presets you are editing: you, or an NPC added on the NPCs page.", "You" },
    { "presets-enabled", Page::presets, "Presets", "Use presets",
        "Grows the body from the soft preset to the erect preset with arousal, using the timing on the You or NPC "
        "page.",
        "Off" },
    { "preset-replace", Page::presets, "Presets", "Turn off my slider list",
        "On: the sliders on the You or NPC page stop moving, except those set to Override presets, and the presets shape "
        "the body from soft to erect. "
        "Your list is kept for when you turn this off again.",
        "Off" },
    { "preset-soft", Page::presets, "Presets", "Soft preset",
        "The BodySlide preset for low arousal. Type part of a name to filter the list.", "None" },
    { "preset-erect", Page::presets, "Presets", "Erect preset",
        "The BodySlide preset for full arousal. Build your body in BodySlide with this preset: the mod adds the soft "
        "shape on top of the built mesh.",
        "None" },
    { "preset-refresh", Page::presets, "Presets", "Refresh presets",
        "Reads the BodySlide preset folder again, after you saved or renamed presets in BodySlide.", "" },
    { "preset-weight", Page::presets, "Presets", "Weight",
        "The character's weight (0 to 100) the presets are blended by, read from the NPC record where RaceMenu keeps "
        "it. Each slider sits that far between its Low weight and High weight value.",
        "" },
    { "preset-all", Page::presets, "Sliders that change", "Use all preset sliders",
        "Turns every preset slider on or off at once. Sliders taken by your slider list are not affected.",
        "On" },
    { "preset-sliders", Page::presets, "Sliders that change", "Sliders that change",
        "Every slider that differs between the two presets, with a switch to leave one alone. A slider that is also "
        "switched on in your own slider list uses that entry instead, unless the list is turned off.",
        "" },

    { "help-nothing", Page::help, "A slider does nothing", "A slider does nothing",
        "Why a slider can have no effect: it must be built into the body mesh you wear.", "" },
    { "help-bulge", Page::help, "Bulge under clothes", "Bulge under clothes",
        "When the bulge shows, and what the outfit needs.", "" },
    { "help-scenes", Page::help, "Scenes", "Scenes", "What the three scene choices do.", "" },
    { "help-presets", Page::help, "BodySlide presets", "BodySlide presets",
        "How the soft and erect presets work, and how to make the soft one.", "" },
    { "help-physics", Page::help, "Physics hold", "Physics hold", "What the SMP hold does and when to turn it off.",
        "" },
    { "help-menu", Page::help, "This menu", "This menu", "Saving, undo, search, and why the bars may stand still.",
        "" },
};

std::string Lower(std::string_view text)
{
    std::string result(text);
    for (auto& c : result) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return result;
}

std::vector<std::string> Words(std::string_view query)
{
    std::vector<std::string> words;
    std::string current;
    for (const char c : query) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!current.empty()) words.push_back(Lower(current));
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    if (!current.empty()) words.push_back(Lower(current));
    return words;
}

}

const PageInfo& InfoOf(Page page)
{
    const auto index = static_cast<std::size_t>(page);
    return kPages[index < kPages.size() ? index : 0];
}

Page PageFromId(std::string_view id)
{
    for (std::size_t i = 0; i < kPages.size(); ++i) {
        if (id == kPages[i].id) return static_cast<Page>(i);
    }
    return Page::dashboard;
}

const Entry& Find(std::string_view id)
{
    for (const auto& entry : kEntries) {
        if (id == entry.id) return entry;
    }
    return kEntries[0];
}

std::vector<const Entry*> Search(std::string_view query)
{
    const auto words = Words(query);
    if (words.empty()) return {};
    const auto allIn = [&words](const std::string& where) {
        return std::ranges::all_of(words, [&where](const std::string& word) {
            return where.find(word) != std::string::npos;
        });
    };
    std::vector<const Entry*> byLabel, byText;
    for (const auto& entry : kEntries) {
        const auto label = Lower(entry.label);
        if (allIn(label)) {
            byLabel.push_back(&entry);
        } else if (allIn(label + '\n' + Lower(entry.tip) + '\n' + Lower(entry.section) + '\n' +
                         Lower(InfoOf(entry.page).label))) {
            byText.push_back(&entry);
        }
    }
    byLabel.insert(byLabel.end(), byText.begin(), byText.end());
    return byLabel;
}

}
