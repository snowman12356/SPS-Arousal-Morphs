#include "PCH.h"

#include "menu/Theme.h"

namespace SPSArousalMorphs::Menu::Theme {

using namespace ImGuiMCP;

Color Mix(const Color& from, const Color& to, float amount)
{
    const float t = std::clamp(amount, 0.0F, 1.0F);
    return Color{ from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t, from.z + (to.z - from.z) * t,
        from.w + (to.w - from.w) * t };
}

Color Fade(const Color& color, float alpha)
{
    return Color{ color.x, color.y, color.z, color.w * alpha };
}

Scope::Scope(float userScale)
{
    // The framework has one text size and no way to ask for another, so the
    // text is scaled while this page draws. FontGlobalScale reaches child
    // windows, popups and tooltips alike; it takes effect through PushFont.
    auto* io = GetIO();
    const float native = GetFontSize();
    if (io && native > 1.0F && io->DisplaySize.y > 1.0F && std::isfinite(io->FontGlobalScale) &&
        io->FontGlobalScale > 0.0F) {
        // At 100% the text is never enlarged beyond the font's own size: that
        // is where it starts to look soft.
        const float fitted = std::min(1.0F, io->DisplaySize.y / kLinesPerScreen / native);
        const float wanted = std::clamp(fitted * userScale, kMinimumFontScale, kMaximumFontScale);
        previousScale_ = io->FontGlobalScale;
        // Whole-pixel text is sharper, and keeps windows from needing a
        // scrollbar for a fraction of a pixel.
        io->FontGlobalScale = previousScale_ * std::round(native * wanted) / native;
        PushFont(GetFont());
        scaled_ = true;
    }

    const float em = GetFontSize();
    PushSize(ImGuiStyleVar_WindowPadding, em * kWindowPaddingX, em * kWindowPaddingY);
    PushSize(ImGuiStyleVar_FramePadding, em * kFramePaddingX, em * kFramePaddingY);
    PushSize(ImGuiStyleVar_ItemSpacing, em * kItemSpacingX, em * kItemSpacingY);
    PushSize(ImGuiStyleVar_ItemInnerSpacing, em * kItemSpacingX, em * kItemSpacingY);
    PushSize(ImGuiStyleVar_CellPadding, em * kItemSpacingX * 0.5F, em * kItemSpacingY * 0.5F);
    PushSize(ImGuiStyleVar_IndentSpacing, em * kIndent);
    PushSize(ImGuiStyleVar_FrameRounding, em * kRounding);
    PushSize(ImGuiStyleVar_GrabRounding, em * kRounding);
    PushSize(ImGuiStyleVar_ChildRounding, em * kCardRounding);
    PushSize(ImGuiStyleVar_PopupRounding, em * kCardRounding);
    PushSize(ImGuiStyleVar_ScrollbarRounding, em * kCardRounding);
    PushSize(ImGuiStyleVar_ScrollbarSize, em * kScrollbar);
    PushSize(ImGuiStyleVar_GrabMinSize, em * kKnob * 2.0F);
    PushSize(ImGuiStyleVar_FrameBorderSize, 0.0F);
    PushSize(ImGuiStyleVar_ChildBorderSize, kThinLine);
    PushSize(ImGuiStyleVar_PopupBorderSize, kThinLine);
    PushSize(ImGuiStyleVar_SeparatorTextBorderSize, kThinLine);

    PushColor(ImGuiCol_Text, kText);
    PushColor(ImGuiCol_TextDisabled, kTextMuted);
    PushColor(ImGuiCol_ChildBg, kClear);
    PushColor(ImGuiCol_PopupBg, kPanel);
    PushColor(ImGuiCol_Border, kBorder);
    PushColor(ImGuiCol_BorderShadow, kClear);
    PushColor(ImGuiCol_FrameBg, kRaised);
    PushColor(ImGuiCol_FrameBgHovered, kRaisedHover);
    PushColor(ImGuiCol_FrameBgActive, kRaisedHover);
    PushColor(ImGuiCol_ScrollbarBg, kClear);
    PushColor(ImGuiCol_ScrollbarGrab, kBorder);
    PushColor(ImGuiCol_ScrollbarGrabHovered, kRaisedHover);
    PushColor(ImGuiCol_ScrollbarGrabActive, kAccentPressed);
    PushColor(ImGuiCol_CheckMark, kAccent);
    PushColor(ImGuiCol_SliderGrab, kAccent);
    PushColor(ImGuiCol_SliderGrabActive, kAccentHover);
    PushColor(ImGuiCol_Button, kRaised);
    PushColor(ImGuiCol_ButtonHovered, kRaisedHover);
    PushColor(ImGuiCol_ButtonActive, kBorder);
    PushColor(ImGuiCol_Header, kRaised);
    PushColor(ImGuiCol_HeaderHovered, kRaisedHover);
    PushColor(ImGuiCol_HeaderActive, kBorder);
    PushColor(ImGuiCol_Separator, kBorder);
    PushColor(ImGuiCol_PlotHistogram, kAccentPressed);
    PushColor(ImGuiCol_TableRowBg, kClear);
    PushColor(ImGuiCol_TableRowBgAlt, Fade(kRaised, 0.4F));
    PushColor(ImGuiCol_TextSelectedBg, Fade(kAccentPressed, 0.5F));
}

Scope::~Scope()
{
    PopStyleColor(colors_);
    PopStyleVar(sizes_);
    if (scaled_) {
        // Order matters: PopFont recalculates the text size from this value.
        GetIO()->FontGlobalScale = previousScale_;
        PopFont();
    }
}

void Scope::PushColor(int index, const Color& color)
{
    PushStyleColor(index, color);
    ++colors_;
}

void Scope::PushSize(int index, float value)
{
    PushStyleVar(index, std::round(value));
    ++sizes_;
}

void Scope::PushSize(int index, float x, float y)
{
    PushStyleVar(index, ImVec2{ std::round(x), std::round(y) });
    ++sizes_;
}

}
