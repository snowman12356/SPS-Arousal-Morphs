#pragma once

namespace SPSArousalMorphs::Menu {

enum class Page : int { dashboard, you, npcs, presets, settings, help };
inline constexpr std::size_t kPageCount = 6;

struct PageInfo {
    const char* id;
    const char* label;
    unsigned icon;
};

const PageInfo& InfoOf(Page page);
Page PageFromId(std::string_view id);

struct Entry {
    const char* id;
    Page page;
    const char* section;
    const char* label;
    const char* tip;
    const char* defaultText;
};

const Entry& Find(std::string_view id);

std::vector<const Entry*> Search(std::string_view query);

inline constexpr std::array kStyleNames{ "Control panel", "Classic pages" };

inline constexpr std::array kSceneNames{ "Follow role", "Always fully extended",
    "Keep the length from before the scene" };

}
