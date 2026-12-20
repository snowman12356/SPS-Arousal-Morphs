#pragma once

#include "menu/Catalog.h"
#include "menu/Widgets.h"

// Small helpers shared by the page files.
namespace SPSArousalMorphs::Menu {

// A settings row whose label, tooltip and default come from the catalogue.
inline Ui::Row RowFor(const char* entry, bool changed, const char* blocked = nullptr)
{
    const auto& info = Find(entry);
    return Ui::Row{ info.id, info.label, info.tip, info.defaultText, changed, blocked };
}

inline std::string Percent(float fraction)
{
    return std::format("{:.0f}%", std::clamp(fraction, 0.0F, 1.0F) * 100.0F);
}

}
