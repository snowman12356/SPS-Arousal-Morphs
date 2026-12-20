#pragma once

#include "menu/Framework.h"

// Every colour and size of the menu. Pages and widgets take them from here and
// never write their own numbers.
namespace SPSArousalMorphs::Menu::Theme {

using Color = ImGuiMCP::ImVec4;

constexpr Color Hex(std::uint32_t rgb, float alpha = 1.0F)
{
    return Color{ static_cast<float>((rgb >> 16) & 0xFF) / 255.0F, static_cast<float>((rgb >> 8) & 0xFF) / 255.0F,
        static_cast<float>(rgb & 0xFF) / 255.0F, alpha };
}

// ---- Colours ----------------------------------------------------------------
inline constexpr Color kAccent = Hex(0x73CCFF);  // The light blue the menu always used.
inline constexpr Color kAccentHover = Hex(0xA8DCF8);
inline constexpr Color kAccentPressed = Hex(0x4FA9DB);
inline constexpr Color kOnAccent = Hex(0x0E1620);  // Text on light blue.

inline constexpr Color kBackground = Hex(0x0E1620, 0.97F);
inline constexpr Color kPanel = Hex(0x16222F);
inline constexpr Color kRaised = Hex(0x1F3040);  // Fields and quiet buttons.
inline constexpr Color kRaisedHover = Hex(0x2A4156);
inline constexpr Color kBorder = Hex(0x2A3F52);
inline constexpr Color kText = Hex(0xE6F1F8);
inline constexpr Color kTextMuted = Hex(0x8FA6B8);
inline constexpr Color kClear = Hex(0x000000, 0.0F);

// Status only, never decoration.
inline constexpr Color kGood = Hex(0x66E680);
inline constexpr Color kWarn = Hex(0xFFC740);
inline constexpr Color kBad = Hex(0xFF6B61);

inline constexpr float kPillFill = 0.16F;       // Opacity of a pill behind its text.
inline constexpr float kHighlightFill = 0.22F;  // Row flash after a search jump.

// ---- Sizes, in multiples of the text height -----------------------------------
inline constexpr float kRounding = 0.28F;
inline constexpr float kCardRounding = 0.40F;
inline constexpr float kWindowPaddingX = 0.70F;
inline constexpr float kWindowPaddingY = 0.55F;
inline constexpr float kFramePaddingX = 0.50F;
inline constexpr float kFramePaddingY = 0.26F;
inline constexpr float kItemSpacingX = 0.50F;
inline constexpr float kItemSpacingY = 0.38F;
inline constexpr float kGap = 0.20F;
inline constexpr float kScrollbar = 0.55F;
inline constexpr float kIndent = 0.80F;

inline constexpr float kSidebarWidth = 8.0F;
inline constexpr float kSidebarIconWidth = 2.5F;
inline constexpr float kSidebarIconsBelow = 36.0F;  // Panel width that hides the page names.
inline constexpr float kSidebarMarker = 0.18F;
inline constexpr float kIconColumn = 1.9F;
inline constexpr float kSearchWidth = 14.0F;
inline constexpr float kSearchShare = 0.35F;  // Of the top strip, not text heights.
inline constexpr float kSearchMinimumWidth = 7.0F;

inline constexpr float kLabelColumn = 0.42F;  // Share of a settings row, not text heights.
inline constexpr float kResetColumn = 1.7F;
inline constexpr float kChangedDot = 0.17F;
inline constexpr float kToggleWidth = 2.0F;
inline constexpr float kToggleHeight = 1.05F;
inline constexpr float kToggleKnob = 0.38F;
inline constexpr float kBarHeight = 0.46F;
inline constexpr float kMiniBarHeight = 0.30F;
inline constexpr float kMiniBarWidth = 6.0F;
inline constexpr float kBarMark = 0.10F;
inline constexpr float kTrackHeight = 0.28F;
inline constexpr float kKnob = 0.42F;
inline constexpr float kKnobHeld = 0.50F;
inline constexpr float kValueBox = 4.8F;
inline constexpr float kPillPaddingX = 0.65F;
inline constexpr float kPillPaddingY = 0.16F;
inline constexpr float kTooltipWidth = 24.0F;
inline constexpr float kNameColumn = 0.40F;  // Share of an NPC row on the Dashboard.
inline constexpr float kNpcListWidth = 10.0F;
inline constexpr float kPresetNameColumn = 0.46F;  // Shares of the preset slider table.
inline constexpr float kPresetValueColumn = 0.18F;
inline constexpr float kNpcListBelow = 34.0F;  // Page width that swaps the NPC list for a dropdown.

inline constexpr float kHeadingScale = 1.25F;  // Page title, relative to normal text.
inline constexpr float kThinLine = 1.0F;       // Pixels.

// Text lines that fit on the screen at 100% size: 20 px text at 1080p. The
// framework's font is made for 32 px, so larger screens use it unscaled.
inline constexpr float kLinesPerScreen = 54.0F;
inline constexpr float kMinimumFontScale = 0.40F;
inline constexpr float kMaximumFontScale = 2.00F;

// ---- Motion -----------------------------------------------------------------
inline constexpr float kAnimationSeconds = 0.15F;
inline constexpr float kHighlightSeconds = 1.6F;

// ---- Icons: Font Awesome solid code points, part of the framework's font -------
// Each is checked in the font before it is drawn; a missing one is left out.
inline constexpr unsigned kIconDashboard = 0xF625;
inline constexpr unsigned kIconYou = 0xF007;
inline constexpr unsigned kIconNpcs = 0xF0C0;
inline constexpr unsigned kIconPresets = 0xF1DE;  // sliders
inline constexpr unsigned kIconSettings = 0xF013;
inline constexpr unsigned kIconHelp = 0xF059;
inline constexpr unsigned kIconSearch = 0xF002;
inline constexpr unsigned kIconUndo = 0xF0E2;
inline constexpr unsigned kIconWarning = 0xF071;
inline constexpr unsigned kIconClose = 0xF00D;
inline constexpr unsigned kIconOpen = 0xF078;
inline constexpr unsigned kIconClosed = 0xF054;
inline constexpr unsigned kIconAdd = 0xF067;
inline constexpr unsigned kIconReload = 0xF021;
inline constexpr unsigned kIconPower = 0xF011;

Color Mix(const Color& from, const Color& to, float amount);
Color Fade(const Color& color, float alpha);

// Applies the menu's text size and style to everything drawn while it lives,
// then puts the framework's own back. Nothing outside this page changes.
class Scope {
public:
    explicit Scope(float userScale);
    ~Scope();
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

private:
    void PushColor(int index, const Color& color);
    void PushSize(int index, float value);
    void PushSize(int index, float x, float y);

    float previousScale_{ 1.0F };
    bool scaled_{ false };
    int colors_{ 0 };
    int sizes_{ 0 };
};

}
