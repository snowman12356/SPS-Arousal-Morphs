#pragma once

#include "menu/Theme.h"

#include <span>

// The reusable controls of the menu. Every control is built on a standard ImGui
// item, so mouse, keyboard and gamepad keep working; only the look is ours.
namespace SPSArousalMorphs::Menu::Ui {

// Call once per frame, inside Theme::Scope, before any other widget.
void BeginFrame(bool animations);
// The text height times `factor`: the unit for every size in Theme.h.
float Em(float factor = 1.0F);
// The icon (a Theme::kIcon* code point) followed by a space, or nothing when the
// font does not have that icon.
std::string Icon(unsigned icon);
// The icon alone, or `fallback` when the font does not have it.
std::string IconOr(unsigned icon, const char* fallback);

// Moves a value towards `target` over about 150 ms and returns it. Starts at the
// target the first time, and whenever the item was not drawn last frame.
float Animate(const char* id, float target);
// Makes the next Animate call for this id start from `value`.
void RestartAnimation(const char* id, float value);

enum class Tone { muted, dim, accent, good, warn, bad };
const Theme::Color& ToneColor(Tone tone);

// ---- Text --------------------------------------------------------------------
void Heading(const char* title, const char* subtitle);
void Note(const std::string& text, Tone tone = Tone::muted);  // Wraps.
void Label(const std::string& text, const Theme::Color& color);  // One line.
// Shortens the text with "..." so it fits the width.
std::string Fit(const std::string& text, float width);
// For the item drawn last, also when it is greyed out.
void Tooltip(const std::string& tip, const std::string& defaultText = {}, const char* blocked = nullptr);

// ---- Containers -----------------------------------------------------------------
// A panel that grows to fit its content.
void BeginCard(const char* id);
void EndCard();
// A clickable heading. Returns true when it was clicked.
bool SectionHeader(const char* title, bool open);

// ---- Status ------------------------------------------------------------------
void Pill(const std::string& text, Tone tone);
float PillWidth(const std::string& text);

struct BarMark {
    float value;
};

struct Bar {
    const char* id;
    std::string label;
    float value{ 0.0F };
    float maximum{ 100.0F };
    std::string text;  // Shown on the right, for example "42 / 100".
    Tone tone{ Tone::accent };
    bool known{ true };  // False draws an empty bar: there is nothing to show yet.
    std::span<const BarMark> marks{};
};

// Read-only bar with an animated fill, caption above.
void StatusBar(const Bar& bar);
// A thin bar without caption, `width` wide (0: the rest of the line).
void MiniBar(const char* id, float fraction, Tone tone, float width = 0.0F);

// ---- Controls ------------------------------------------------------------------
enum class ButtonKind { primary, quiet, danger };
bool Button(const char* id, const std::string& label, unsigned icon = 0, ButtonKind kind = ButtonKind::primary);
float ButtonWidth(const std::string& label, unsigned icon = 0);
// A button that asks first: the first press shows `question` with Yes and
// Cancel. Returns true when Yes was pressed.
bool ConfirmButton(const char* id, const std::string& label, const std::string& question, unsigned icon = 0);
// Space between two groups inside a card.
void Gap();
// Keeps the next item on this line when `width` still fits.
void SameLineIfRoom(float width);

bool Toggle(const char* id, bool& value);
// More than ten choices get a filter box.
bool Dropdown(const char* id, int& index, std::span<const char* const> names);
// One line of text input. Returns true when the text changed.
bool TextField(const char* id, std::string& value, const char* hint, float width = 0.0F);
// Slider plus a box for typing an exact value. `format` carries the unit.
bool Slider(const char* id, float& value, float minimum, float maximum, float step, const char* format);

// ---- Settings rows ----------------------------------------------------------------
// Label on the left, control on the right, then a reset button when the value
// is not the default. Use between BeginRows and EndRows.
struct Row {
    const char* id;
    std::string label;
    std::string tip;
    std::string defaultText;
    bool changed{ false };
    const char* blocked{ nullptr };  // Why the control does nothing right now.
};

bool BeginRows(const char* id);
void EndRows();
void BeginRow(const Row& row);
// Returns true when reset was pressed.
bool EndRow(const Row& row);

// ---- Search jump -----------------------------------------------------------------
// Scrolls to the row or control with this id and flashes it.
void Highlight(const char* entry);
// Call right after drawing a control that is not a settings row.
void HighlightTarget(const char* entry);

}
