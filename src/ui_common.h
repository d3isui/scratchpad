// Shared look-and-feel helpers for the ScratchPad UI (defined in ui.cpp).
#pragma once
#define IMGUI_DEFINE_MATH_OPERATORS
#include <string>

#include "imgui.h"

namespace col {
extern const ImU32 bg, panel, panel2, panel3, border, text, dim, faint, teal, rec, green;
extern ImU32 accent; // user-selectable
} // namespace col

ImFont* UiFont();
ImFont* MonoFont();
float S(float v); // scale by DPI x user zoom
ImU32 WithAlpha(ImU32 c, float a);
ImVec4 V4(ImU32 c);
void Tip(const char* text);
float TextWidth(ImFont* f, float size, const char* t);
void SpacedText(ImDrawList* dl, ImFont* f, float size, ImVec2 p, ImU32 c, const char* t, float spacing);
void SectionHeader(const char* label);
bool PillButton(const char* id, const char* label, ImVec2 size, bool active, ImU32 activeCol);
bool Segmented(const char* id, const char* const* labels, int n, int* cur, float width = -1);
bool LabeledSlider(const char* label, float* v, float mn, float mx, const char* fmt, float def, const char* tip = nullptr);
void Note(const char* text);
void Gap(float px = 8);
