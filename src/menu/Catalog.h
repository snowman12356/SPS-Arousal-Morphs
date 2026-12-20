#pragma once

#include <span>

namespace SPSArousalMorphs::Menu {

enum class Page : int { dashboard, you, npcs, presets, settings, help };
inline constexpr std::size_t kPageCount = 6;

struct PageInfo {
    const char* id;     // Stable name, stored in the menu preferences file.
    const char* label;
    unsigned icon;      // Theme::kIcon* code point.
};

const PageInfo& InfoOf(Page page);
// The page with this id, or the Dashboard when the id is unknown.
Page PageFromId(std::string_view id);

// One control or topic of the menu. Label, tooltip, default text and search all
// come from here, so they cannot drift apart.
struct Entry {
    const char* id;
    Page page;
    const char* section;  // Heading the control sits under.
    const char* label;
    const char* tip;
    const char* defaultText;  // Empty for actions, live values and topics.
};

std::span<const Entry> Entries();
// The entry with this id. Every id used by a page exists, so this never fails
// for those; an unknown id returns the first entry.
const Entry& Find(std::string_view id);

// Every word of the query must appear in the label, tooltip, section or page
// name. Label matches come first. An empty query finds nothing.
std::vector<const Entry*> Search(std::string_view query);

// Choices of [Menu] Style in SPSArousalMorphs_Menu.ini: modern, classic.
inline constexpr std::array kStyleNames{ "Control panel", "Classic pages" };

// Choices of [General] SceneMode, in stored order (see SceneMode in Settings.h).
inline constexpr std::array kSceneNames{ "Follow role", "Always fully extended",
    "Keep the length from before the scene" };

}
