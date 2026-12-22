#pragma once

#include "menu/Theme.h"

#include <span>

namespace SPSArousalMorphs::Menu::Ui {

// Call once per frame, inside Theme::Scope, before any other widget.
void BeginFrame(bool animations);
float Em(float factor = 1.0F);
std::string Icon(unsigned icon);
std::string IconOr(unsigned icon, const char* fallback);

float Animate(const char* id, float target);
void RestartAnimation(const char* id, float value);

enum class Tone { muted, dim, accent, good, warn, bad };
const Theme::Color& ToneColor(Tone tone);

void Heading(const char* title, const char* subtitle);
void Note(const std::string& text, Tone tone = Tone::muted);
void Label(const std::string& text, const Theme::Color& color);
std::string Fit(const std::string& text, float width);
void Tooltip(const std::string& tip, const std::string& defaultText = {}, const char* blocked = nullptr);

void BeginCard(const char* id);
void EndCard();
bool SectionHeader(const char* title, bool open);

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
    std::string text;
    Tone tone{ Tone::accent };
    bool known{ true };
    std::span<const BarMark> marks{};
};

void StatusBar(const Bar& bar);
void MiniBar(const char* id, float fraction, Tone tone);

enum class ButtonKind { primary, quiet, danger };
bool Button(const char* id, const std::string& label, unsigned icon = 0, ButtonKind kind = ButtonKind::primary);
float ButtonWidth(const std::string& label, unsigned icon = 0);
bool ConfirmButton(const char* id, const std::string& label, const std::string& question, unsigned icon = 0);
void Gap();
void SameLineIfRoom(float width);

bool Toggle(const char* id, bool& value);
bool Dropdown(const char* id, int& index, std::span<const char* const> names);
bool TextField(const char* id, std::string& value, const char* hint, float width = 0.0F);
bool Slider(const char* id, float& value, float minimum, float maximum, float step, const char* format);

struct Row {
    const char* id;
    std::string label;
    std::string tip;
    std::string defaultText;
    bool changed{ false };
    const char* blocked{ nullptr };
};

bool BeginRows(const char* id);
void EndRows();
void BeginRow(const Row& row);
bool EndRow(const Row& row);

void Highlight(const char* entry);
void HighlightTarget(const char* entry);

}
