#include "PCH.h"

#include "menu/Widgets.h"

#include <cctype>

namespace SPSArousalMorphs::Menu::Ui {

using namespace ImGuiMCP;
namespace Draw = ImGuiMCP::ImDrawListManager;

namespace {

struct Motion {
    float value{ 0.0F };
    int frame{ 0 };
    bool hot{ false };  // The button was hovered when it was last drawn.
};

struct Context {
    std::unordered_map<ImGuiID, Motion> motions;
    double time{ 0.0 };
    float step{ 1.0F };  // Share of the remaining distance covered this frame.
    int frame{ 0 };
    bool animations{ true };
    void* font{ nullptr };  // The font the icon cache below was filled for.
    std::unordered_map<unsigned, bool> glyphs;
    std::unordered_set<ImGuiID> armed;  // Confirm buttons waiting for Yes.
    float rowStart{ 0.0F };  // Where the control column of a settings row begins.
    float rowWidth{ 0.0F };  // Control width inside a settings row, else 0.
    std::string highlight;
    double highlightUntil{ 0.0 };
    bool scrollToHighlight{ false };
} context;

ImU32 Paint(const Theme::Color& color)
{
    // Goes through the style so greyed-out and fading items are drawn right.
    return GetColorU32(color);
}

float Advance(ImGuiID id, float target)
{
    const auto [found, added] = context.motions.try_emplace(id);
    auto& motion = found->second;
    if (added || !context.animations || motion.frame < context.frame - 1) motion.value = target;
    else if (motion.frame != context.frame) motion.value += (target - motion.value) * context.step;
    motion.frame = context.frame;
    return motion.value;
}

// Hover fade for buttons. ImGui only says an item is hovered after it is drawn,
// so the colour follows the state of the previous frame.
float HoverAmount(ImGuiID id)
{
    const auto found = context.motions.find(id);
    return Advance(id, found != context.motions.end() && found->second.hot ? 1.0F : 0.0F);
}

void StoreHover(ImGuiID id)
{
    context.motions[id].hot = IsItemHovered();
}

float ControlWidth()
{
    return context.rowWidth > 0.0F ? context.rowWidth : GetContentRegionAvail().x;
}

bool HighlightedNow(const char* entry)
{
    return context.time < context.highlightUntil && context.highlight == entry;
}

Theme::Color HighlightColor(const Theme::Color& color)
{
    const auto left = static_cast<float>(context.highlightUntil - context.time) / Theme::kHighlightSeconds;
    return Theme::Fade(color, context.animations ? std::clamp(left, 0.0F, 1.0F) : 1.0F);
}

// For the item drawn last. Controls sit in cards that do not scroll themselves;
// this call also moves the page around them.
void ScrollToHighlightOnce()
{
    if (!context.scrollToHighlight) return;
    context.scrollToHighlight = false;
    ScrollToItem(ImGuiScrollFlags_AlwaysCenterY);
}

struct Track {
    ImVec2 minimum, maximum;  // The whole control.
    float left{ 0.0F }, right{ 0.0F };  // Knob centre at the lowest and highest value.
};

// A standard slider without its own drawing: it brings the mouse, keyboard and
// gamepad handling, the caller paints it.
bool InvisibleSlider(const char* id, int& value, int minimum, int maximum, float width, Track& track)
{
    for (const int color : { ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive,
             ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive })
        PushStyleColor(color, Theme::kClear);
    const float knob = Em(Theme::kKnob) * 2.0F;
    PushStyleVar(ImGuiStyleVar_GrabMinSize, knob);
    SetNextItemWidth(width);
    const bool changed = SliderInt(id, &value, minimum, maximum, "",
        ImGuiSliderFlags_NoInput | ImGuiSliderFlags_AlwaysClamp);
    PopStyleVar();
    PopStyleColor(5);
    track.minimum = GetItemRectMin();
    track.maximum = GetItemRectMax();
    // The same arithmetic ImGui uses, so the knob sits under the pointer.
    constexpr float padding = 2.0F;
    const float usable = track.maximum.x - track.minimum.x - padding * 2.0F;
    const float grab = std::min(std::max(usable / static_cast<float>(maximum - minimum + 1), knob), usable);
    track.left = track.minimum.x + padding + grab * 0.5F;
    track.right = track.maximum.x - padding - grab * 0.5F;
    return changed;
}

void DrawKnob(const ImVec2& centre, bool held, bool hovered)
{
    const float size = Animate("##knob", held || hovered ? 1.0F : 0.0F);
    const float radius = Em(Theme::kKnob + (Theme::kKnobHeld - Theme::kKnob) * size);
    auto* list = GetWindowDrawList();
    Draw::AddCircleFilled(list, centre, radius, Paint(Theme::Mix(Theme::kAccent, Theme::kAccentHover, size)), 0);
    Draw::AddCircle(list, centre, radius, Paint(Theme::kPanel), 0, Em(Theme::kBarMark));
}

void BarCaption(const Bar& bar, float width)
{
    const float start = GetCursorPosX();
    Label(bar.label, Theme::kTextMuted);
    SameLine();
    const float textWidth = CalcTextSize(bar.text.c_str()).x;
    SetCursorPosX(std::max(GetCursorPosX(), start + width - textWidth));
    Label(bar.text, bar.known ? Theme::kText : Theme::kTextMuted);
}

void DrawBar(const Bar& bar, const ImVec2& minimum, const ImVec2& maximum, float left, float right, float fillTo)
{
    auto* list = GetWindowDrawList();
    const float rounding = (maximum.y - minimum.y) * 0.5F;
    Draw::AddRectFilled(list, minimum, maximum, Paint(Theme::kRaised), rounding, 0);
    if (bar.known && fillTo > minimum.x + 1.0F)
        Draw::AddRectFilled(list, minimum, ImVec2{ std::min(fillTo, maximum.x), maximum.y },
            Paint(ToneColor(bar.tone)), rounding, 0);
    const float half = Em(Theme::kBarMark) * 0.5F;
    for (const auto& mark : bar.marks) {
        const float x = left + (right - left) * std::clamp(mark.value / std::max(bar.maximum, 0.001F), 0.0F, 1.0F);
        Draw::AddRectFilled(list, ImVec2{ x - half, minimum.y - half * 2.0F }, ImVec2{ x + half, maximum.y + half * 2.0F },
            Paint(Theme::kText), half, 0);
    }
}

float Fraction(const Bar& bar)
{
    return bar.known && bar.maximum > 0.0F ? std::clamp(bar.value / bar.maximum, 0.0F, 1.0F) : 0.0F;
}

bool HasGlyph(unsigned icon)
{
    if (icon == 0) return false;
    const auto [found, added] = context.glyphs.try_emplace(icon, false);
    if (added)
        found->second = ImFontManger::FindGlyphNoFallback(GetFont(), static_cast<ImWchar>(icon)) != nullptr;
    return found->second;
}

std::string Utf8(unsigned code)
{
    // Font Awesome code points sit in the Private Use Area: three bytes.
    std::string text;
    text.push_back(static_cast<char>(0xE0 | ((code >> 12) & 0x0F)));
    text.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
    text.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    return text;
}

// Icon and text with a space between, only where there are both.
std::string Caption(const std::string& label, unsigned icon)
{
    auto text = Icon(icon);
    if (label.empty() && !text.empty()) text.pop_back();
    return text + label;
}

bool Matches(const char* name, const char* filter)
{
    const auto lower = [](unsigned char c) { return std::tolower(c); };
    const std::string_view text(name), wanted(filter);
    return std::search(text.begin(), text.end(), wanted.begin(), wanted.end(),
        [&lower](char a, char b) {
            return lower(static_cast<unsigned char>(a)) == lower(static_cast<unsigned char>(b));
        }) != text.end();
}


}

void BeginFrame(bool animations)
{
    const double now = GetTime();
    const auto elapsed = static_cast<float>(std::clamp(now - context.time, 0.0, 0.1));
    context.time = now;
    context.frame = GetFrameCount();
    context.animations = animations;
    // Covers 95% of the distance in kAnimationSeconds at any frame rate.
    context.step = 1.0F - std::exp(-3.0F * elapsed / Theme::kAnimationSeconds);
    context.rowWidth = 0.0F;
    void* font = GetFont();
    if (font != context.font) {
        context.font = font;
        context.glyphs.clear();
    }
}

float Em(float factor)
{
    return GetFontSize() * factor;
}

std::string Icon(unsigned icon)
{
    return HasGlyph(icon) ? Utf8(icon) + " " : std::string();
}

std::string IconOr(unsigned icon, const char* fallback)
{
    return HasGlyph(icon) ? Utf8(icon) : std::string(fallback);
}

float Animate(const char* id, float target)
{
    return Advance(GetID(id), target);
}

void RestartAnimation(const char* id, float value)
{
    auto& motion = context.motions[GetID(id)];
    motion.value = value;
    motion.frame = context.frame - 1;
}

const Theme::Color& ToneColor(Tone tone)
{
    switch (tone) {
    case Tone::dim: return Theme::kAccentPressed;
    case Tone::accent: return Theme::kAccent;
    case Tone::good: return Theme::kGood;
    case Tone::warn: return Theme::kWarn;
    case Tone::bad: return Theme::kBad;
    default: return Theme::kTextMuted;
    }
}

void Heading(const char* title, const char* subtitle)
{
    SetWindowFontScale(Theme::kHeadingScale);
    Label(title, Theme::kText);
    SetWindowFontScale(1.0F);
    if (subtitle && subtitle[0]) Note(subtitle);
    Spacing();
}

void Note(const std::string& text, Tone tone)
{
    PushStyleColor(ImGuiCol_Text, ToneColor(tone));
    TextWrapped("%s", text.c_str());
    PopStyleColor();
}

void Label(const std::string& text, const Theme::Color& color)
{
    PushStyleColor(ImGuiCol_Text, color);
    TextUnformatted(text.c_str());
    PopStyleColor();
}

std::string Fit(const std::string& text, float width)
{
    if (CalcTextSize(text.c_str()).x <= width) return text;
    std::size_t low = 0, high = text.size();
    const auto shortened = [&text](std::size_t length) {
        // Never cut inside a multi-byte character.
        while (length > 0 && (static_cast<unsigned char>(text[length]) & 0xC0) == 0x80) --length;
        return text.substr(0, length) + "...";
    };
    while (low < high) {
        const auto middle = (low + high + 1) / 2;
        if (middle < text.size() && CalcTextSize(shortened(middle).c_str()).x <= width) low = middle;
        else high = middle - 1;
    }
    return shortened(low);
}

void Tooltip(const std::string& tip, const std::string& defaultText, const char* blocked)
{
    if (!IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled) || !BeginTooltip()) return;
    PushTextWrapPos(Em(Theme::kTooltipWidth));
    TextUnformatted(tip.c_str());
    if (!defaultText.empty()) Note("Default: " + defaultText);
    if (blocked) Note(blocked, Tone::warn);
    PopTextWrapPos();
    EndTooltip();
}

void BeginCard(const char* id)
{
    PushStyleColor(ImGuiCol_ChildBg, Theme::kPanel);
    (void)BeginChild(id, ImVec2{ 0.0F, 0.0F },
        ImGuiChildFlags_Border | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding,
        ImGuiWindowFlags_NavFlattened);
}

void EndCard()
{
    EndChild();
    PopStyleColor();
}

bool SectionHeader(const char* title, bool open)
{
    PushID(title);
    const float hover = HoverAmount(GetID("##header"));
    const auto background = Theme::Fade(Theme::kRaised, hover);
    PushStyleColor(ImGuiCol_Button, background);
    PushStyleColor(ImGuiCol_ButtonHovered, background);
    PushStyleColor(ImGuiCol_ButtonActive, Theme::kRaisedHover);
    const bool clicked = ImGuiMCP::Button("##header", ImVec2{ GetContentRegionAvail().x, 0.0F });
    StoreHover(GetID("##header"));
    PopStyleColor(3);

    const auto minimum = GetItemRectMin(), maximum = GetItemRectMax();
    auto* list = GetWindowDrawList();
    const float y = minimum.y + (maximum.y - minimum.y - GetFontSize()) * 0.5F;
    float x = minimum.x + Em(Theme::kFramePaddingX);
    const auto sign = IconOr(open ? Theme::kIconOpen : Theme::kIconClosed, open ? "-" : "+");
    Draw::AddText(list, ImVec2{ x, y }, Paint(Theme::kAccent), sign.c_str());
    x += Em(Theme::kIconColumn) * 0.75F;
    Draw::AddText(list, ImVec2{ x, y }, Paint(Theme::Mix(Theme::kAccent, Theme::kAccentHover, hover)), title);
    PopID();
    return clicked;
}

void Pill(const std::string& text, Tone tone)
{
    const auto position = GetCursorScreenPos();
    const auto textSize = CalcTextSize(text.c_str());
    const ImVec2 size{ PillWidth(text), textSize.y + Em(Theme::kPillPaddingY) * 2.0F };
    auto* list = GetWindowDrawList();
    const auto& color = ToneColor(tone);
    Draw::AddRectFilled(list, position, ImVec2{ position.x + size.x, position.y + size.y },
        Paint(Theme::Fade(color, Theme::kPillFill)), size.y * 0.5F, 0);
    Draw::AddText(list, ImVec2{ position.x + Em(Theme::kPillPaddingX), position.y + Em(Theme::kPillPaddingY) },
        Paint(tone == Tone::muted ? Theme::kText : color), text.c_str());
    Dummy(size);
}

float PillWidth(const std::string& text)
{
    return CalcTextSize(text.c_str()).x + Em(Theme::kPillPaddingX) * 2.0F;
}

void StatusBar(const Bar& bar)
{
    PushID(bar.id);
    BeginGroup();
    const float width = GetContentRegionAvail().x;
    BarCaption(bar, width);
    const auto minimum = GetCursorScreenPos();
    const ImVec2 maximum{ minimum.x + width, minimum.y + Em(Theme::kBarHeight) };
    const float fill = Animate("##fill", Fraction(bar));
    DrawBar(bar, minimum, maximum, minimum.x, maximum.x, minimum.x + width * fill);
    Dummy(ImVec2{ width, Em(Theme::kBarHeight) });
    EndGroup();
    PopID();
}

bool Button(const char* id, const std::string& label, unsigned icon, ButtonKind kind)
{
    const std::string text = Caption(label, icon) + "###" + id;
    const auto key = GetID(text.c_str());
    const float hover = HoverAmount(key);
    const bool primary = kind == ButtonKind::primary;
    const auto base = primary ? Theme::Mix(Theme::kAccent, Theme::kAccentHover, hover) :
        Theme::Mix(Theme::kRaised, Theme::kRaisedHover, hover);
    // A destructive action says so with its text colour; the button stays quiet.
    const auto& textColor = primary ? Theme::kOnAccent : kind == ButtonKind::danger ? Theme::kBad : Theme::kText;
    PushStyleColor(ImGuiCol_Button, base);
    PushStyleColor(ImGuiCol_ButtonHovered, base);
    PushStyleColor(ImGuiCol_ButtonActive, primary ? Theme::kAccentPressed : Theme::kBorder);
    PushStyleColor(ImGuiCol_Text, textColor);
    const bool pressed = ImGuiMCP::Button(text.c_str());
    PopStyleColor(4);
    StoreHover(key);
    return pressed;
}

float ButtonWidth(const std::string& label, unsigned icon)
{
    return CalcTextSize(Caption(label, icon).c_str()).x + Em(Theme::kFramePaddingX) * 2.0F;
}

bool ConfirmButton(const char* id, const std::string& label, const std::string& question, unsigned icon)
{
    PushID(id);
    const auto key = GetID("##armed");
    bool confirmed = false;
    if (!context.armed.contains(key)) {
        if (Button("ask", label, icon, ButtonKind::danger)) context.armed.insert(key);
    } else {
        BeginGroup();
        AlignTextToFramePadding();
        Label(question, Theme::kWarn);
        SameLine();
        if (Button("yes", "Yes", 0, ButtonKind::danger)) {
            confirmed = true;
            context.armed.erase(key);
        }
        SameLine();
        if (Button("cancel", "Cancel", 0, ButtonKind::quiet)) context.armed.erase(key);
        EndGroup();
    }
    PopID();
    return confirmed;
}

void MiniBar(const char* id, float fraction, Tone tone, float width)
{
    PushID(id);
    const float w = width > 0.0F ? width : GetContentRegionAvail().x;
    const float height = Em(Theme::kMiniBarHeight);
    // Centred on a text line so it sits level with the words beside it.
    const auto position = GetCursorScreenPos();
    const float top = position.y + (GetFrameHeight() - height) * 0.5F;
    const float fill = Animate("##fill", std::clamp(fraction, 0.0F, 1.0F));
    auto* list = GetWindowDrawList();
    const float rounding = height * 0.5F;
    Draw::AddRectFilled(list, ImVec2{ position.x, top }, ImVec2{ position.x + w, top + height },
        Paint(Theme::kRaised), rounding, 0);
    if (fill * w > 1.0F)
        Draw::AddRectFilled(list, ImVec2{ position.x, top }, ImVec2{ position.x + w * fill, top + height },
            Paint(ToneColor(tone)), rounding, 0);
    Dummy(ImVec2{ w, GetFrameHeight() });
    PopID();
}

void Gap()
{
    Dummy(ImVec2{ 0.0F, Em(Theme::kGap) });
}

void SameLineIfRoom(float width)
{
    const float right = GetCursorScreenPos().x + GetContentRegionAvail().x;
    if (GetItemRectMax().x + Em(Theme::kItemSpacingX) + width <= right) SameLine();
}

bool Toggle(const char* id, bool& value)
{
    PushID(id);
    // A real button underneath: click, Enter and the gamepad all work.
    for (const int color : { ImGuiCol_Button, ImGuiCol_ButtonHovered, ImGuiCol_ButtonActive })
        PushStyleColor(color, Theme::kClear);
    const ImVec2 size{ Em(Theme::kToggleWidth), Em(Theme::kToggleHeight) };
    const bool pressed = ImGuiMCP::Button("##toggle", ImVec2{ size.x, GetFrameHeight() });
    PopStyleColor(3);
    if (pressed) value = !value;

    const auto minimum = GetItemRectMin(), maximum = GetItemRectMax();
    const float middle = (minimum.y + maximum.y) * 0.5F, half = size.y * 0.5F;
    const float on = Animate("##on", value ? 1.0F : 0.0F);
    const float hover = Animate("##hover", IsItemHovered() ? 1.0F : 0.0F);
    auto* list = GetWindowDrawList();
    const auto track = Theme::Mix(Theme::Mix(Theme::kRaised, Theme::kRaisedHover, hover),
        Theme::Mix(Theme::kAccent, Theme::kAccentHover, hover), on);
    Draw::AddRectFilled(list, ImVec2{ minimum.x, middle - half }, ImVec2{ maximum.x, middle + half },
        Paint(track), half, 0);
    Draw::AddRect(list, ImVec2{ minimum.x, middle - half }, ImVec2{ maximum.x, middle + half },
        Paint(Theme::Mix(Theme::kBorder, Theme::kAccent, on)), half, 0, Theme::kThinLine);
    const float knobX = minimum.x + half + (size.x - half * 2.0F) * on;
    Draw::AddCircleFilled(list, ImVec2{ knobX, middle }, Em(Theme::kToggleKnob),
        Paint(Theme::Mix(Theme::kTextMuted, Theme::kOnAccent, on)), 0);

    // The state in words too, so it does not depend on colour.
    SameLine();
    AlignTextToFramePadding();
    Label(value ? "On" : "Off", value ? Theme::kText : Theme::kTextMuted);
    PopID();
    return pressed;
}

bool Dropdown(const char* id, int& index, std::span<const char* const> names)
{
    static char filter[64]{};
    if (names.empty()) return false;
    const int count = static_cast<int>(names.size());
    const int shown = std::clamp(index, 0, count - 1);
    bool changed = false;
    PushID(id);
    SetNextItemWidth(ControlWidth());
    if (BeginCombo("##choice", names[static_cast<std::size_t>(shown)])) {
        const bool filtered = count > 10;
        if (filtered) {
            if (IsWindowAppearing()) {
                filter[0] = '\0';
                SetKeyboardFocusHere();
            }
            SetNextItemWidth(GetContentRegionAvail().x);
            (void)InputTextWithHint("##filter", "Filter", filter, sizeof(filter));
        }
        for (int i = 0; i < count; ++i) {
            const char* name = names[static_cast<std::size_t>(i)];
            if (filtered && filter[0] && !Matches(name, filter)) continue;
            if (Selectable(name, i == shown)) {
                changed = i != index;
                index = i;
            }
            if (i == shown && !filtered) SetItemDefaultFocus();
        }
        EndCombo();
    }
    PopID();
    return changed;
}

bool TextField(const char* id, std::string& value, const char* hint, float width)
{
    std::array<char, 128> buffer{};
    const auto length = std::min(value.size(), buffer.size() - 1);
    std::memcpy(buffer.data(), value.data(), length);
    SetNextItemWidth(width > 0.0F ? width : ControlWidth());
    if (!InputTextWithHint(id, hint, buffer.data(), buffer.size())) return false;
    value = buffer.data();
    return true;
}

bool Slider(const char* id, float& value, float minimum, float maximum, float step, const char* format)
{
    PushID(id);
    const float gap = Em(Theme::kItemSpacingX), box = Em(Theme::kValueBox);
    const float width = std::max(box, ControlWidth() - box - gap);
    // The slider moves in whole steps, which also gives a gamepad a full step
    // per press. The box accepts any value in range.
    const int steps = std::max(1, static_cast<int>(std::lround((maximum - minimum) / step)));
    int index = std::clamp(static_cast<int>(std::lround((value - minimum) / step)), 0, steps);
    Track track;
    bool changed = InvisibleSlider("##track", index, 0, steps, width, track);
    if (changed) value = minimum + static_cast<float>(index) * step;
    const bool held = IsItemActive(), hovered = IsItemHovered();

    const float share = std::clamp((value - minimum) / (maximum - minimum), 0.0F, 1.0F);
    const float x = track.left + (track.right - track.left) * share;
    const float middle = (track.minimum.y + track.maximum.y) * 0.5F, half = Em(Theme::kTrackHeight) * 0.5F;
    auto* list = GetWindowDrawList();
    Draw::AddRectFilled(list, ImVec2{ track.minimum.x, middle - half }, ImVec2{ track.maximum.x, middle + half },
        Paint(Theme::kRaised), half, 0);
    Draw::AddRectFilled(list, ImVec2{ track.minimum.x, middle - half }, ImVec2{ x, middle + half },
        Paint(Theme::kAccentPressed), half, 0);
    DrawKnob(ImVec2{ x, middle }, held, hovered);

    SameLine(0.0F, gap);
    SetNextItemWidth(box);
    changed |= InputFloat("##value", &value, 0.0F, 0.0F, format);
    if (changed) value = std::isfinite(value) ? std::clamp(value, minimum, maximum) : minimum;
    PopID();
    return changed;
}

bool BeginRows(const char* id)
{
    if (!BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp)) return false;
    TableSetupColumn("label", 0, Theme::kLabelColumn);
    TableSetupColumn("control", 0, 1.0F - Theme::kLabelColumn);
    return true;
}

void EndRows()
{
    EndTable();
}

void BeginRow(const Row& row)
{
    TableNextRow();
    TableSetColumnIndex(0);
    PushID(row.id);
    BeginGroup();
    AlignTextToFramePadding();
    const auto position = GetCursorScreenPos();
    const float dot = Em(Theme::kChangedDot);
    if (row.changed)
        Draw::AddCircleFilled(GetWindowDrawList(), ImVec2{ position.x + dot, position.y + GetFrameHeight() * 0.5F }, dot,
            Paint(Theme::kAccent), 0);
    SetCursorPosX(GetCursorPosX() + dot * 4.0F);
    Label(row.label, row.blocked ? Theme::kTextMuted : Theme::kText);
    EndGroup();
    if (HighlightedNow(row.id)) {
        ScrollToHighlightOnce();
        TableSetBgColor(ImGuiTableBgTarget_RowBg0, Paint(HighlightColor(Theme::Fade(Theme::kAccent, Theme::kHighlightFill))), -1);
    }
    Tooltip(row.tip, row.defaultText, row.blocked);

    TableSetColumnIndex(1);
    context.rowStart = GetCursorPosX();
    context.rowWidth = std::max(Em(1.0F), GetContentRegionAvail().x - Em(Theme::kResetColumn) - Em(Theme::kItemSpacingX));
    BeginGroup();
    BeginDisabled(row.blocked != nullptr);
}

bool EndRow(const Row& row)
{
    EndDisabled();
    EndGroup();
    Tooltip(row.tip, row.defaultText, row.blocked);
    bool reset = false;
    if (row.changed) {
        SameLine();
        SetCursorPosX(context.rowStart + context.rowWidth + Em(Theme::kItemSpacingX));
        reset = Button("reset", Icon(Theme::kIconUndo).empty() ? "x" : "", Theme::kIconUndo, ButtonKind::quiet);
        Tooltip("Back to the default: " + row.defaultText);
    }
    context.rowWidth = 0.0F;
    PopID();
    return reset;
}

void Highlight(const char* entry)
{
    context.highlight = entry;
    context.highlightUntil = context.time + Theme::kHighlightSeconds;
    context.scrollToHighlight = true;
}

void HighlightTarget(const char* entry)
{
    if (!HighlightedNow(entry)) return;
    ScrollToHighlightOnce();
    // Light text colour: the outline must also stand out around a light blue button.
    Draw::AddRect(GetWindowDrawList(), GetItemRectMin(), GetItemRectMax(), Paint(HighlightColor(Theme::kText)),
        Em(Theme::kRounding), 0, Em(Theme::kBarMark));
}

}
