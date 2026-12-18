#include "ui_common.h"
#include "ui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "app.h"
#include "midi_turntable.h"
#include "font_cousine.h"
#include "font_roboto.h"
#include "imgui.h"

static constexpr float kPi = 3.14159265358979323846f;

// ---------------------------------------------------------------------------
// Theme
// ---------------------------------------------------------------------------
namespace col {
const ImU32 bg = IM_COL32(11, 12, 15, 255);
const ImU32 panel = IM_COL32(19, 21, 26, 255);
const ImU32 panel2 = IM_COL32(27, 30, 37, 255);
const ImU32 panel3 = IM_COL32(36, 40, 49, 255);
const ImU32 border = IM_COL32(37, 41, 50, 255);
const ImU32 text = IM_COL32(232, 234, 240, 255);
const ImU32 dim = IM_COL32(132, 139, 156, 255);
const ImU32 faint = IM_COL32(72, 78, 92, 255);
ImU32 accent = IM_COL32(255, 94, 58, 255); // user-selectable
const ImU32 teal = IM_COL32(52, 214, 196, 255);
const ImU32 rec = IM_COL32(239, 68, 68, 255);
const ImU32 green = IM_COL32(74, 222, 128, 255);
} // namespace col

ImU32 WithAlpha(ImU32 c, float a) {
    return (c & 0x00FFFFFF) | (ImU32(std::clamp(a, 0.0f, 1.0f) * 255.0f) << IM_COL32_A_SHIFT);
}
ImVec4 V4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

struct UiState {
    float s = 1.0f; // DPI scale
    ImFont* ui = nullptr;
    ImFont* mono = nullptr;
    // mouse scratch
    float lastMouseAngle = 0;
    bool mouseScratching = false;
    double mouseDelta = 0;
    bool openSettings = false;
    bool openWelcome = false;
    int settingsTab = 0;
    std::vector<AudioDeviceInfo> devices;
    float dpi = 1.0f;
    bool tooltips = true;
    // button rebinding
    int rebindBind = -1, rebindSlot = -1;
    // pending UI scale while dragging its slider
    float pendingScale = -1;
    double resetArmedUntil = 0;
};
static UiState g;
ImFont* UiFont() { return g.ui; }
ImFont* MonoFont() { return g.mono; }

float S(float v) { return v * g.s; }

struct AccentPreset { const char* name; ImU32 c; };
static const AccentPreset kAccents[] = {
    {"Ember", IM_COL32(255, 94, 58, 255)},  {"Magenta", IM_COL32(236, 72, 153, 255)},
    {"Violet", IM_COL32(150, 105, 250, 255)}, {"Electric", IM_COL32(59, 140, 246, 255)},
    {"Lime", IM_COL32(150, 220, 50, 255)},  {"Gold", IM_COL32(250, 186, 40, 255)},
};

void UiInit(float dpiScale) {
    g.dpi = dpiScale;
    g.s = dpiScale;
    ImGuiIO& io = ImGui::GetIO();
    ImFontConfig cfg;
    cfg.FontDataOwnedByAtlas = false;
    g.ui = io.Fonts->AddFontFromMemoryTTF((void*)font_roboto, int(font_roboto_size), 15.0f, &cfg);
    g.mono = io.Fonts->AddFontFromMemoryTTF((void*)font_cousine, int(font_cousine_size), 13.0f, &cfg);
}

static void ApplyTheme(float scale, int accentIdx) {
    g.s = scale;
    col::accent = kAccents[std::clamp(accentIdx, 0, 5)].c;
    ImGuiStyle& st = ImGui::GetStyle();
    st = ImGuiStyle();
    ImGui::StyleColorsDark(&st);
    st.WindowPadding = ImVec2(14, 14);
    st.FramePadding = ImVec2(9, 6);
    st.ItemSpacing = ImVec2(8, 8);
    st.ItemInnerSpacing = ImVec2(6, 6);
    st.WindowRounding = 10;
    st.ChildRounding = 12;
    st.FrameRounding = 7;
    st.PopupRounding = 8;
    st.GrabRounding = 7;
    st.GrabMinSize = 14;
    st.ScrollbarSize = 8;
    st.ScrollbarRounding = 8;
    st.WindowBorderSize = 0;
    st.ChildBorderSize = 1;
    st.PopupBorderSize = 1;
    st.FrameBorderSize = 0;
    ImVec4* c = st.Colors;
    auto A = [](float a) { return V4(WithAlpha(col::accent, a)); };
    c[ImGuiCol_Text] = V4(col::text);
    c[ImGuiCol_TextDisabled] = V4(col::dim);
    c[ImGuiCol_WindowBg] = V4(col::bg);
    c[ImGuiCol_ChildBg] = V4(col::panel);
    c[ImGuiCol_PopupBg] = V4(IM_COL32(22, 24, 30, 252));
    c[ImGuiCol_Border] = V4(col::border);
    c[ImGuiCol_FrameBg] = V4(col::panel2);
    c[ImGuiCol_FrameBgHovered] = V4(col::panel3);
    c[ImGuiCol_FrameBgActive] = V4(col::panel3);
    c[ImGuiCol_SliderGrab] = A(1.0f);
    c[ImGuiCol_SliderGrabActive] = A(0.8f);
    c[ImGuiCol_Button] = V4(col::panel2);
    c[ImGuiCol_ButtonHovered] = V4(col::panel3);
    c[ImGuiCol_ButtonActive] = V4(IM_COL32(48, 53, 64, 255));
    c[ImGuiCol_Header] = A(0.2f);
    c[ImGuiCol_HeaderHovered] = A(0.28f);
    c[ImGuiCol_HeaderActive] = A(0.36f);
    c[ImGuiCol_CheckMark] = A(1.0f);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = V4(col::panel3);
    c[ImGuiCol_Separator] = V4(col::border);
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.6f);
    c[ImGuiCol_NavCursor] = ImVec4(0, 0, 0, 0);
    st.FontSizeBase = 15.0f;
    st.ScaleAllSizes(scale);
    st.FontScaleDpi = scale;
}

void UiPreFrame(App& app) {
    if (app.themeDirty) {
        ApplyTheme(g.dpi * app.uiScale, app.accent);
        app.themeDirty = false;
    }
    g.tooltips = app.tooltips;
}

bool UiWantsButton() { return g.rebindBind >= 0; }

void UiCaptureButton(App& app, int button) {
    if (g.rebindBind < 0) return;
    InputConfig& c = app.ui.cfg;
    // A button can only do one thing: remove it from wherever else it was bound
    for (int b = 0; b < kBindCount; ++b)
        for (int k = 0; k < kBindSlots; ++k)
            if (c.binds[b][k] == button) c.binds[b][k] = -1;
    c.binds[g.rebindBind][g.rebindSlot] = button;
    app.PushToast(std::string(BindName(Bind(g.rebindBind))) + " -> " + ButtonName(button));
    g.rebindBind = g.rebindSlot = -1;
}

void Tip(const char* text) {
    if (g.tooltips) ImGui::SetTooltip("%s", text);
}

// ---------------------------------------------------------------------------
// Small drawing helpers
// ---------------------------------------------------------------------------
static void RotateVerts(ImDrawList* dl, int start, ImVec2 c, float ang) {
    float sn = std::sin(ang), cs = std::cos(ang);
    for (int i = start; i < dl->VtxBuffer.Size; ++i) {
        ImVec2 d = dl->VtxBuffer[i].pos - c;
        dl->VtxBuffer[i].pos = ImVec2(c.x + d.x * cs - d.y * sn, c.y + d.x * sn + d.y * cs);
    }
}

float TextWidth(ImFont* f, float size, const char* t) { return f->CalcTextSizeA(size, FLT_MAX, 0, t).x; }

void SpacedText(ImDrawList* dl, ImFont* f, float size, ImVec2 p, ImU32 c, const char* t, float spacing) {
    for (const char* q = t; *q; ++q) {
        dl->AddText(f, size, p, c, q, q + 1);
        p.x += f->CalcTextSizeA(size, FLT_MAX, 0, q, q + 1).x + spacing;
    }
}
static float SpacedWidth(ImFont* f, float size, const char* t, float spacing) {
    float w = 0;
    for (const char* q = t; *q; ++q) w += f->CalcTextSizeA(size, FLT_MAX, 0, q, q + 1).x + spacing;
    return w - spacing;
}

void SectionHeader(const char* label) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    SpacedText(dl, g.ui, S(11.5f), p, col::dim, label, S(1.6f));
    ImGui::Dummy(ImVec2(1, S(14)));
}

bool PillButton(const char* id, const char* label, ImVec2 size, bool active, ImU32 activeCol) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton(id, size);
    bool hov = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 bgc = active ? WithAlpha(activeCol, hov ? 0.30f : 0.22f) : (hov ? col::panel3 : col::panel2);
    dl->AddRectFilled(p, p + size, bgc, size.y * 0.5f);
    if (active) dl->AddRect(p, p + size, WithAlpha(activeCol, 0.7f), size.y * 0.5f, 0, S(1.2f));
    float fs = S(14);
    float tw = TextWidth(g.ui, fs, label);
    dl->AddText(g.ui, fs, p + ImVec2((size.x - tw) * 0.5f, (size.y - fs) * 0.5f - S(1)), active ? col::text : col::dim,
                label);
    return clicked;
}

// Segmented control. Returns true if changed.
bool Segmented(const char* id, const char* const* labels, int n, int* cur, float width) {
    if (width < 0) width = ImGui::GetContentRegionAvail().x;
    float h = S(30);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, p + ImVec2(width, h), col::panel2, S(8));
    float segW = width / n;
    bool changed = false;
    ImGui::PushID(id);
    for (int i = 0; i < n; ++i) {
        ImVec2 a = p + ImVec2(segW * i, 0);
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("seg", ImVec2(segW, h)) && *cur != i) { *cur = i; changed = true; }
        bool hov = ImGui::IsItemHovered();
        ImGui::PopID();
        bool on = *cur == i;
        if (on) {
            dl->AddRectFilled(a + ImVec2(S(3), S(3)), a + ImVec2(segW - S(3), h - S(3)), col::panel3, S(6));
            dl->AddRectFilled(a + ImVec2(segW * 0.5f - S(9), h - S(5)), a + ImVec2(segW * 0.5f + S(9), h - S(3)),
                              col::accent, S(2));
        } else if (hov) {
            dl->AddRectFilled(a + ImVec2(S(3), S(3)), a + ImVec2(segW - S(3), h - S(3)), WithAlpha(col::panel3, 0.5f), S(6));
        }
        float fs = S(13.5f);
        float tw = TextWidth(g.ui, fs, labels[i]);
        dl->AddText(g.ui, fs, a + ImVec2((segW - tw) * 0.5f, (h - fs) * 0.5f - S(1)), on ? col::text : col::dim,
                    labels[i]);
    }
    ImGui::PopID();
    ImGui::SetCursorScreenPos(p + ImVec2(0, h));
    ImGui::Dummy(ImVec2(width, 0));
    return changed;
}

// Slim custom slider: label + value on one line, a thin track below.
// Drag is relative (Shift = fine), double-click resets, mouse wheel nudges.
bool LabeledSlider(const char* label, float* v, float mn, float mx, const char* fmt, float def, const char* tip) {
    float w = ImGui::GetContentRegionAvail().x;
    float h = S(34);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::PushID(label);
    ImGui::InvisibleButton("##fs", ImVec2(w, h));
    bool active = ImGui::IsItemActive(), hov = ImGui::IsItemHovered();
    ImGuiIO& io = ImGui::GetIO();
    static float dragStartV = 0, dragStartX = 0;
    float old = *v;
    if (ImGui::IsItemActivated()) { dragStartV = *v; dragStartX = io.MousePos.x; }
    if (active) {
        float k = io.KeyShift ? 0.2f : 1.0f;
        *v = dragStartV + (io.MousePos.x - dragStartX) / w * (mx - mn) * k;
        if (io.KeyShift) { dragStartV = *v; dragStartX = io.MousePos.x; }
    }
    if (hov && io.MouseWheel != 0) *v += io.MouseWheel * (mx - mn) * 0.01f;
    if (hov && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) *v = def;
    *v = std::clamp(*v, mn, mx);
    if (hov && !active && tip) Tip(tip);
    ImGui::PopID();

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddText(g.ui, S(13.5f), p + ImVec2(0, S(2)), hov || active ? col::text : col::dim, label);
    char buf[48];
    std::snprintf(buf, sizeof buf, fmt, *v);
    float vw = TextWidth(g.mono, S(12.5f), buf);
    dl->AddText(g.mono, S(12.5f), p + ImVec2(w - vw, S(3)), active ? col::accent : col::text, buf);
    float t = (*v - mn) / (mx - mn);
    float ty = p.y + S(25);
    float kx = p.x + S(6) + (w - S(12)) * t;
    dl->AddRectFilled(ImVec2(p.x, ty - S(2)), ImVec2(p.x + w, ty + S(2)), col::panel3, S(2));
    dl->AddRectFilled(ImVec2(p.x, ty - S(2)), ImVec2(kx, ty + S(2)), WithAlpha(col::accent, active ? 1.0f : 0.8f), S(2));
    if (active || hov) dl->AddCircleFilled(ImVec2(kx, ty), S(10), WithAlpha(col::accent, 0.18f), 20);
    dl->AddCircleFilled(ImVec2(kx, ty), S(6), IM_COL32(236, 238, 244, 255), 20);
    return *v != old;
}

static void Meter(ImDrawList* dl, ImVec2 p, ImVec2 size, float v) {
    dl->AddRectFilled(p, p + size, col::panel2, size.y * 0.5f);
    float w = size.x * std::clamp(v, 0.0f, 1.0f);
    if (w > 1) {
        ImU32 a = col::teal, b = v > 0.85f ? col::rec : IM_COL32(250, 204, 21, 255);
        dl->AddRectFilledMultiColor(p, p + ImVec2(w, size.y), a, b, b, a);
    }
}

static std::string FmtTime(double secs) {
    char b[32];
    bool neg = secs < 0;
    secs = std::fabs(secs);
    int m = int(secs / 60);
    double s = secs - m * 60;
    std::snprintf(b, sizeof b, "%s%d:%06.3f", neg ? "-" : "", m, s);
    return b;
}

// ---------------------------------------------------------------------------
// Keyboard
// ---------------------------------------------------------------------------
void BeatLabKeys(App& app);
void DrawBeatLab(App& app, ImVec2 a, ImVec2 b, double now);

void UiHandleKeys(App& app) {
    ImGuiIO& io = ImGui::GetIO();
    if (app.view == 1) {
        app.ui.keyCut = false;
        BeatLabKeys(app);
        return;
    }
    if (io.WantTextInput || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) { app.ui.keyCut = false; return; }
    app.ui.keyCut = ImGui::IsKeyDown(ImGuiKey_Space);
    if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) app.DoAction(Action::MotorToggle);
    if (ImGui::IsKeyPressed(ImGuiKey_C, false)) app.DoAction(Action::SetCue);
    if (ImGui::IsKeyPressed(ImGuiKey_V, false)) app.DoAction(Action::JumpCue);
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) app.DoAction(Action::PrevSample);
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) app.DoAction(Action::NextSample);
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) app.ui.cfg.mode = ScratchMode((int(app.ui.cfg.mode) + 2) % 3);
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) app.ui.cfg.mode = ScratchMode((int(app.ui.cfg.mode) + 1) % 3);
    if (ImGui::IsKeyPressed(ImGuiKey_1, false)) app.ui.cfg.mode = ScratchMode::Circle;
    if (ImGui::IsKeyPressed(ImGuiKey_2, false)) app.ui.cfg.mode = ScratchMode::Position;
    if (ImGui::IsKeyPressed(ImGuiKey_3, false)) app.ui.cfg.mode = ScratchMode::Speed;
    if (ImGui::IsKeyPressed(ImGuiKey_B, false)) app.DoAction(Action::BeatToggle);
    if (ImGui::IsKeyPressed(ImGuiKey_R, false)) app.DoAction(Action::RecordToggle);
    if (ImGui::IsKeyPressed(ImGuiKey_O, false) && io.KeyCtrl) app.OpenFileDialog();
}

// ---------------------------------------------------------------------------
// Top bar
// ---------------------------------------------------------------------------
static void DrawTopBar(App& app, ImVec2 p0, ImVec2 p1, double now) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float h = p1.y - p0.y;
    float cy = p0.y + h * 0.5f;

    // Logo: a tiny record
    ImVec2 lc(p0.x + S(30), cy);
    dl->AddCircleFilled(lc, S(11), IM_COL32(8, 8, 10, 255), 32);
    dl->AddCircle(lc, S(8), WithAlpha(col::text, 0.12f), 32, S(1));
    dl->AddCircleFilled(lc, S(4.2f), col::accent, 24);
    float ang = float(app.engine.outPos.load() / (app.engine.sampleRate * 60.0 / app.rpm)) * 2 * kPi;
    dl->AddLine(lc + ImVec2(std::sin(ang), -std::cos(ang)) * S(5), lc + ImVec2(std::sin(ang), -std::cos(ang)) * S(10.5f),
                WithAlpha(col::text, 0.8f), S(1.5f));
    SpacedText(dl, g.ui, S(16), ImVec2(p0.x + S(50), cy - S(9)), col::text, "SCRATCHPAD", S(3.2f));
    float tw = SpacedWidth(g.ui, S(16), "SCRATCHPAD", S(3.2f));
    dl->AddText(g.mono, S(11.5f), ImVec2(p0.x + S(58) + tw, cy - S(5)), col::faint, "v" SCRATCHPAD_VERSION);
    {
        static const char* views[] = {"Turntable", "Beat Lab"};
        float vw = TextWidth(g.mono, S(11.5f), "v" SCRATCHPAD_VERSION);
        ImGui::SetCursorScreenPos(ImVec2(p0.x + S(74) + tw + vw, cy - S(15)));
        Segmented("view", views, 2, &app.view, S(200));
    }

    // Controller status pill (centered)
    std::string ctl;
    if (app.ui.simulate) ctl = "Demo input";
    else if (app.ui.connected && app.ui.ttConnected) ctl = app.ui.padName + " + turntable";
    else if (app.ui.ttConnected) ctl = "ScratchPad Turntable";
    else if (app.ui.connected) ctl = app.ui.padName;
    else ctl = "No controller - mouse & keys active";
    float fs = S(13.5f);
    float pw = TextWidth(g.ui, fs, ctl.c_str()) + S(38);
    ImVec2 pp(std::max(p0.x + (p1.x - p0.x - pw) * 0.5f, p0.x + S(350) + tw), cy - S(14));
    dl->AddRectFilled(pp, pp + ImVec2(pw, S(28)), col::panel, S(14));
    dl->AddRect(pp, pp + ImVec2(pw, S(28)), col::border, S(14));
    bool live = app.ui.connected || app.ui.simulate || app.ui.ttConnected;
    ImU32 dot = live ? col::green : col::faint;
    if (live) dl->AddCircleFilled(pp + ImVec2(S(16), S(14)), S(7), WithAlpha(dot, 0.18f), 20);
    dl->AddCircleFilled(pp + ImVec2(S(16), S(14)), S(3.5f), dot, 16);
    dl->AddText(g.ui, fs, pp + ImVec2(S(28), S(14) - fs * 0.5f - S(1)), live ? col::text : col::dim, ctl.c_str());

    // Right side: settings + record
    float x = p1.x - S(16);
    ImVec2 bs(S(96), S(32));
    x -= bs.x;
    ImGui::SetCursorScreenPos(ImVec2(x, cy - bs.y * 0.5f));
    if (PillButton("##settings", "Settings", bs, false, col::accent)) {
        g.devices = app.engine.ListDevices();
        g.openSettings = true;
    }
    x -= S(10) + bs.y;
    ImGui::SetCursorScreenPos(ImVec2(x, cy - bs.y * 0.5f));
    if (PillButton("##help", "?", ImVec2(bs.y, bs.y), false, col::accent)) g.openWelcome = true;
    x -= S(10) + S(116);
    ImGui::SetCursorScreenPos(ImVec2(x, cy - bs.y * 0.5f));
    bool recOn = app.IsRecording();
    char recLabel[48];
    if (recOn) {
        double el = now - app.recordStart;
        std::snprintf(recLabel, sizeof recLabel, "   %d:%02d", int(el) / 60, int(el) % 60);
    } else {
        std::snprintf(recLabel, sizeof recLabel, "   Record");
    }
    ImVec2 rp = ImGui::GetCursorScreenPos();
    if (PillButton("##rec", recLabel, ImVec2(S(116), bs.y), recOn, col::rec)) app.ToggleRecord();
    float pulse = recOn ? 0.55f + 0.45f * std::sin(float(now) * 6.0f) : 1.0f;
    dl->AddCircleFilled(rp + ImVec2(S(24), bs.y * 0.5f), S(5), WithAlpha(col::rec, recOn ? pulse : 0.85f), 16);
}

// ---------------------------------------------------------------------------
// Left panel: library, beat, mix
// ---------------------------------------------------------------------------
static void DrawLeftPanel(App& app, double now) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float w = ImGui::GetContentRegionAvail().x;

    // Header row with add button
    ImVec2 hp = ImGui::GetCursorScreenPos();
    SectionHeader("SAMPLES");
    ImGui::SetCursorScreenPos(hp + ImVec2(w - S(64), -S(5)));
    if (PillButton("##add", "+ Add", ImVec2(S(64), S(24)), false, col::accent)) app.OpenFileDialog();
    ImGui::SetCursorScreenPos(hp + ImVec2(0, S(26)));

    int removeIdx = -1;
    for (int i = 0; i < (int)app.library.size(); ++i) {
        Sample* s = app.library[i].get();
        ImGui::PushID(i);
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImVec2 sz(w, S(38));
        if (ImGui::InvisibleButton("row", sz, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight))
            app.SelectDeck(i);
        bool hov = ImGui::IsItemHovered();
        bool on = i == app.deckIndex;
        if (on) {
            dl->AddRectFilled(p, p + sz, WithAlpha(col::accent, 0.13f), S(8));
            dl->AddRectFilled(p + ImVec2(0, S(9)), p + ImVec2(S(3), sz.y - S(9)), col::accent, S(2));
        } else if (hov) {
            dl->AddRectFilled(p, p + sz, col::panel2, S(8));
        }
        float durW = S(52);
        dl->PushClipRect(p, p + ImVec2(sz.x - durW, sz.y), true);
        dl->AddText(g.ui, S(14), p + ImVec2(S(14), S(5)), on ? col::text : IM_COL32(205, 208, 216, 255), s->name.c_str());
        const char* sub = s->builtin ? "built-in" : "file";
        if (i == app.beatSource) sub = "beat loop";
        dl->AddText(g.ui, S(11.5f), p + ImVec2(S(14), S(21)), i == app.beatSource ? col::teal : col::faint, sub);
        dl->PopClipRect();
        char dur[16];
        std::snprintf(dur, sizeof dur, "%.2fs", s->Seconds());
        float dw = TextWidth(g.mono, S(12), dur);
        dl->AddText(g.mono, S(12), p + ImVec2(sz.x - dw - S(10), S(12)), col::dim, dur);

        if (ImGui::BeginPopupContextItem("ctx")) {
            if (ImGui::MenuItem("Load on deck")) app.SelectDeck(i);
            if (ImGui::MenuItem("Use as beat loop")) app.UseAsBeat(i);
            ImGui::Separator();
            if (ImGui::MenuItem("Remove", nullptr, false, app.library.size() > 1)) removeIdx = i;
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    if (removeIdx >= 0) app.RemoveSample(removeIdx);

    ImGui::Dummy(ImVec2(1, S(2)));
    ImGui::PushStyleColor(ImGuiCol_Text, V4(col::faint));
    ImGui::TextWrapped("Drop WAV, MP3 or FLAC files anywhere. Right-click a sample for options.");
    ImGui::PopStyleColor();

    // ---- Beat ----
    ImGui::Dummy(ImVec2(1, S(10)));
    SectionHeader("BEAT");
    ImVec2 bp = ImGui::GetCursorScreenPos();
    if (PillButton("##beat", app.beatOn ? "Stop beat" : "Play beat", ImVec2(S(110), S(32)), app.beatOn, col::teal))
        app.ToggleBeat();
    // loop progress
    if (app.beatSource < 0 || app.Beat()) {
        float frac = 0;
        if (app.beatSource < 0) {
            int len = std::max(1, app.studio->PlayingLength());
            frac = (app.studio->seq.playStep.load() + 0.5f) / len;
        } else if (Sample* b = app.Beat()) {
            frac = b->frames ? float(app.engine.outBeatPos.load() / b->frames) : 0;
        }
        ImVec2 a = bp + ImVec2(S(122), S(13));
        float lw = w - S(122);
        for (int k = 0; k < 8; ++k) {
            float kx = a.x + lw * (k + 0.5f) / 8.0f;
            bool lit = app.beatOn && int(frac * 8) == k;
            dl->AddCircleFilled(ImVec2(kx, a.y + S(3)), lit ? S(4.5f) : S(3), lit ? col::teal : col::panel3, 12);
        }
    }
    std::string srcName = app.beatSource < 0 ? "Beat Lab" : app.library[app.beatSource]->name;
    ImGui::SetNextItemWidth(w);
    if (ImGui::BeginCombo("##beatsrc", srcName.c_str())) {
        if (ImGui::Selectable("Beat Lab", app.beatSource < 0)) app.UseAsBeat(-1);
        for (int i = 0; i < (int)app.library.size(); ++i) {
            ImGui::PushID(i);
            if (ImGui::Selectable(app.library[i]->name.c_str(), app.beatSource == i)) app.UseAsBeat(i);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (app.beatSource < 0) {
        float bpm = app.studio->proj.bpm;
        if (LabeledSlider("Tempo", &bpm, 50, 200, "%.1f BPM", 90)) app.SetBeatBpm(bpm);
        if (app.view == 0 && PillButton("##openlab", "Edit in Beat Lab", ImVec2(w, S(28)), false, col::accent)) app.view = 1;
    }
    float bv = app.engine.beatVol;
    if (LabeledSlider("Beat level", &bv, 0, 1, "%.2f", 0.55f)) app.engine.beatVol = bv;

    // ---- Mix ----
    ImGui::Dummy(ImVec2(1, S(10)));
    SectionHeader("OUTPUT");
    float dv = app.engine.deckVol;
    if (LabeledSlider("Scratch level", &dv, 0, 1, "%.2f", 0.9f)) app.engine.deckVol = dv;
    float mv = app.engine.masterVol;
    if (LabeledSlider("Master", &mv, 0, 1, "%.2f", 0.85f)) app.engine.masterVol = mv;
    ImVec2 mp = ImGui::GetCursorScreenPos();
    Meter(dl, mp, ImVec2(w, S(5)), app.engine.outPeakL.load());
    Meter(dl, mp + ImVec2(0, S(9)), ImVec2(w, S(5)), app.engine.outPeakR.load());
    ImGui::Dummy(ImVec2(w, S(16)));

    // ---- Recordings ----
    ImGui::Dummy(ImVec2(1, S(8)));
    SectionHeader("RECORDINGS");
    ImGui::PushStyleColor(ImGuiCol_Text, V4(col::dim));
    if (app.lastRecording.empty()) ImGui::TextWrapped("Press Record (or Back / R) to capture your session as WAV.");
    else {
        size_t sl = app.lastRecording.find_last_of("/\\");
        ImGui::TextWrapped("Last: %s", app.lastRecording.substr(sl == std::string::npos ? 0 : sl + 1).c_str());
    }
    ImGui::PopStyleColor();
    if (PillButton("##openrec", "Open folder", ImVec2(S(120), S(28)), false, col::accent)) app.OpenRecordingsFolder();
    (void)now;
}

// ---------------------------------------------------------------------------
// Center: waveform, platter, transport, trace
// ---------------------------------------------------------------------------
static void DrawWaveform(App& app, ImVec2 p0, ImVec2 p1) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    Sample* s = app.Deck();
    const float sr = float(app.engine.sampleRate);
    float H = p1.y - p0.y;
    float overviewH = S(16);
    ImVec2 w1(p1.x, p1.y - overviewH - S(8));
    dl->AddRectFilled(p0, w1, col::panel, S(10));

    ImGui::SetCursorScreenPos(p0);
    ImGui::InvisibleButton("##wave", w1 - p0);
    if (ImGui::IsItemHovered()) {
        float wh = ImGui::GetIO().MouseWheel;
        if (wh != 0) app.waveSeconds = std::clamp(app.waveSeconds * (wh > 0 ? 0.8f : 1.25f), 0.5f, 20.0f);
        Tip("Scroll to zoom");
    }
    if (!s) return;

    double pos = app.engine.outPos.load();
    float width = w1.x - p0.x;
    float cx = p0.x + width * 0.5f;
    float mid = (p0.y + w1.y) * 0.5f;
    float amp = (w1.y - p0.y) * 0.44f;
    double framesPerPx = app.waveSeconds * sr / width;
    dl->PushClipRect(p0, w1, true);
    dl->AddLine(ImVec2(p0.x, mid), ImVec2(w1.x, mid), WithAlpha(col::text, 0.05f));
    for (int x = 0; x < int(width); ++x) {
        double f0 = pos + (x - width * 0.5) * framesPerPx;
        double f1 = f0 + framesPerPx;
        if (f1 < 0 || f0 >= s->frames) continue;
        size_t b0 = size_t(std::max(0.0, f0) / s->peakBucket);
        size_t b1 = std::max(b0 + 1, size_t(std::max(0.0, f1) / s->peakBucket));
        b1 = std::min(b1, s->peakMin.size());
        float mn = 0, mx = 0;
        for (size_t b = b0; b < b1; ++b) { mn = std::min(mn, s->peakMin[b]); mx = std::max(mx, s->peakMax[b]); }
        float px = p0.x + x;
        bool played = px < cx;
        ImU32 c = played ? WithAlpha(col::accent, 0.38f) : col::accent;
        dl->AddLine(ImVec2(px + 0.5f, mid - mx * amp - 0.5f), ImVec2(px + 0.5f, mid - mn * amp + 0.5f), c, 1.0f);
    }
    // cue marker
    float cueX = cx + float((s->cue.load() - pos) / framesPerPx);
    dl->AddLine(ImVec2(cueX, p0.y), ImVec2(cueX, w1.y), WithAlpha(col::teal, 0.7f), S(1.2f));
    dl->AddTriangleFilled(ImVec2(cueX - S(6), p0.y), ImVec2(cueX + S(6), p0.y), ImVec2(cueX, p0.y + S(8)), col::teal);
    // playhead
    dl->AddRectFilled(ImVec2(cx - S(1), p0.y), ImVec2(cx + S(1), w1.y), col::text);
    dl->PopClipRect();

    std::string t = FmtTime(pos / sr) + " / " + FmtTime(s->Seconds());
    dl->AddText(g.mono, S(12), p0 + ImVec2(S(12), S(8)), col::dim, t.c_str());
    char z[32];
    std::snprintf(z, sizeof z, "%.1fs view", app.waveSeconds);
    dl->AddText(g.mono, S(12), ImVec2(w1.x - TextWidth(g.mono, S(12), z) - S(12), p0.y + S(8)), col::faint, z);

    // Overview (click/drag to seek)
    ImVec2 o0(p0.x, p1.y - overviewH), o1 = p1;
    dl->AddRectFilled(o0, o1, col::panel, S(5));
    float ow = o1.x - o0.x;
    float omid = (o0.y + o1.y) * 0.5f;
    size_t nb = s->peakMin.size();
    for (int x = 0; x < int(ow); ++x) {
        size_t b0 = size_t(double(x) / ow * nb), b1 = std::max(b0 + 1, size_t(double(x + 1) / ow * nb));
        b1 = std::min(b1, nb);
        float mn = 0, mx = 0;
        for (size_t b = b0; b < b1; ++b) { mn = std::min(mn, s->peakMin[b]); mx = std::max(mx, s->peakMax[b]); }
        float frac = float(x) / ow;
        bool played = frac < pos / s->frames;
        dl->AddLine(ImVec2(o0.x + x + 0.5f, omid - mx * overviewH * 0.45f), ImVec2(o0.x + x + 0.5f, omid - mn * overviewH * 0.45f + 1),
                    played ? WithAlpha(col::accent, 0.85f) : WithAlpha(col::text, 0.25f));
    }
    float ph = o0.x + float(pos / s->frames) * ow;
    dl->AddRectFilled(ImVec2(ph - S(1), o0.y - S(2)), ImVec2(ph + S(1), o1.y + S(2)), col::text);
    ImGui::SetCursorScreenPos(o0);
    ImGui::InvisibleButton("##overview", o1 - o0);
    if (ImGui::IsItemActive()) {
        float frac = std::clamp((ImGui::GetIO().MousePos.x - o0.x) / ow, 0.0f, 1.0f);
        app.Seek(double(frac) * (s->frames - 1));
    }
    (void)H;
}

static void DrawPlatter(App& app, ImVec2 c, float R) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    Sample* s = app.Deck();
    const double sr = app.engine.sampleRate;
    const double fpr = sr * 60.0 / app.rpm;
    double pos = app.engine.outPos.load();
    double cue = s ? s->cue.load() : 0.0;
    float theta = float((pos - cue) / fpr) * 2 * kPi;
    bool touched = app.ui.touched;

    // Plinth shadow + metal platter rim
    for (int k = 0; k < 6; ++k)
        dl->AddCircleFilled(c + ImVec2(0, S(6)), R * (1.03f + k * 0.012f), IM_COL32(0, 0, 0, 22), 128);
    dl->AddCircleFilled(c, R * 1.02f, IM_COL32(40, 43, 51, 255), 160);
    dl->AddCircle(c, R * 1.02f, IM_COL32(78, 84, 98, 255), 160, S(1.2f));
    // strobe dots on the rim
    int rimStart = dl->VtxBuffer.Size;
    for (int k = 0; k < 90; ++k) {
        float a = k / 90.0f * 2 * kPi;
        dl->AddCircleFilled(c + ImVec2(std::cos(a), std::sin(a)) * (R * 1.006f), S(1.3f), IM_COL32(120, 126, 140, 160), 6);
    }
    RotateVerts(dl, rimStart, c, theta);

    // Vinyl + grooves
    dl->AddCircleFilled(c, R * 0.99f, IM_COL32(13, 13, 15, 255), 160);
    for (int k = 0; k < 46; ++k) {
        float r = R * (0.38f + 0.6f * k / 46.0f);
        bool gap = (k == 12 || k == 25 || k == 36);
        int a = gap ? 4 : 10 + (k * 7) % 9;
        dl->AddCircle(c, r, IM_COL32(255, 255, 255, a), 128, S(1.0f));
    }
    // Static light sheen (stays put while the record turns, like a real reflection)
    for (int layer = 0; layer < 4; ++layer) {
        float spread = 0.42f - layer * 0.09f;
        int alpha = 6 + layer * 3;
        for (float base : {-2.25f, 0.89f}) {
            dl->PathLineTo(c);
            dl->PathArcTo(c, R * 0.97f, base - spread, base + spread, 24);
            dl->PathFillConvex(IM_COL32(255, 255, 255, alpha));
        }
    }
    dl->AddCircleFilled(c, R * 0.37f, IM_COL32(10, 10, 12, 255), 96); // inner run-out

    // Rotating label + cue sticker
    int rotStart = dl->VtxBuffer.Size;
    float lr = R * 0.33f;
    dl->AddCircleFilled(c, lr, col::accent, 96);
    dl->AddCircle(c, lr * 0.93f, IM_COL32(255, 255, 255, 50), 96, S(1));
    {
        ImVec4 a = ImGui::ColorConvertU32ToFloat4(col::accent);
        dl->AddCircleFilled(c, lr * 0.22f, ImGui::GetColorU32(ImVec4(a.x * 0.78f, a.y * 0.78f, a.z * 0.78f, 1.0f)), 48);
    }
    {
        const char* top = "SCRATCHPAD";
        float fs = lr * 0.17f;
        float tw = SpacedWidth(g.ui, fs, top, fs * 0.18f);
        SpacedText(dl, g.ui, fs, c + ImVec2(-tw * 0.5f, -lr * 0.62f), IM_COL32(255, 255, 255, 235), top, fs * 0.18f);
        std::string nm = s ? s->name : "No sample";
        float ns = lr * 0.15f;
        while (nm.size() > 3 && TextWidth(g.ui, ns, nm.c_str()) > lr * 1.5f) nm = nm.substr(0, nm.size() - 4) + "...";
        float nw = TextWidth(g.ui, ns, nm.c_str());
        dl->AddText(g.ui, ns, c + ImVec2(-nw * 0.5f, lr * 0.34f), IM_COL32(255, 255, 255, 220), nm.c_str());
        const char* rpmTxt = app.rpm > 40 ? "45 RPM" : "33 RPM";
        float rw = TextWidth(g.mono, lr * 0.12f, rpmTxt);
        dl->AddText(g.mono, lr * 0.12f, c + ImVec2(-rw * 0.5f, lr * 0.58f), IM_COL32(255, 255, 255, 160), rpmTxt);
    }
    // cue sticker: a white strip from the label to the edge, at 12 o'clock when on the cue
    ImVec2 a0 = c + ImVec2(-S(3.5f), -R * 0.95f), a1 = c + ImVec2(S(3.5f), -lr * 1.06f);
    dl->AddRectFilled(a0, a1, IM_COL32(245, 245, 240, 235), S(2));
    RotateVerts(dl, rotStart, c, theta);

    // Spindle
    dl->AddCircleFilled(c, R * 0.028f, IM_COL32(210, 212, 218, 255), 24);
    dl->AddCircle(c, R * 0.028f, IM_COL32(90, 92, 100, 255), 24, S(1));

    // Touch glow
    if (touched) {
        for (int k = 0; k < 5; ++k) dl->AddCircle(c, R * (0.995f + k * 0.008f), WithAlpha(col::accent, 0.35f - k * 0.06f), 160, S(2.5f));
    }

    // Tonearm
    ImVec2 pivot = c + ImVec2(R * 1.14f, -R * 0.86f);
    ImVec2 stylus = c + ImVec2(R * 0.60f, -R * 0.52f);
    ImVec2 dir = stylus - pivot;
    float len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
    dir = dir / len;
    ImVec2 back = pivot - dir * (R * 0.2f);
    dl->AddCircleFilled(pivot, R * 0.11f, IM_COL32(32, 35, 42, 255), 48);
    dl->AddCircle(pivot, R * 0.11f, IM_COL32(70, 75, 88, 255), 48, S(1.2f));
    dl->AddLine(back, stylus, IM_COL32(0, 0, 0, 90), S(7));
    dl->AddLine(back, stylus, IM_COL32(196, 200, 210, 255), S(4.5f));
    dl->AddCircleFilled(back, R * 0.055f, IM_COL32(150, 154, 164, 255), 32);
    dl->AddCircleFilled(pivot, R * 0.045f, IM_COL32(175, 180, 190, 255), 32);
    ImVec2 perp(-dir.y, dir.x);
    ImVec2 h0 = stylus - perp * S(7), h1 = stylus + perp * S(7);
    ImVec2 h2 = h1 + dir * S(18), h3 = h0 + dir * S(18);
    dl->AddQuadFilled(h0, h1, h2, h3, IM_COL32(220, 224, 232, 255));
    dl->AddLine(stylus + dir * S(18), stylus + dir * S(24), col::accent, S(3));

    // Mouse scratching: drag the record around
    ImGui::SetCursorScreenPos(c - ImVec2(R, R));
    ImGui::InvisibleButton("##platter", ImVec2(R * 2, R * 2));
    ImVec2 m = ImGui::GetIO().MousePos;
    float mang = std::atan2(m.y - c.y, m.x - c.x);
    if (ImGui::IsItemActivated()) {
        g.lastMouseAngle = mang;
        g.mouseScratching = true;
    }
    if (g.mouseScratching && ImGui::IsItemActive()) {
        float d = mang - g.lastMouseAngle;
        while (d > kPi) d -= 2 * kPi;
        while (d < -kPi) d += 2 * kPi;
        g.lastMouseAngle = mang;
        g.mouseDelta += d / (2 * kPi);
    }
    if (ImGui::IsItemDeactivated()) {
        g.mouseScratching = false;
    }
    if (ImGui::IsItemHovered() && !g.mouseScratching) Tip("Drag the record to scratch with the mouse");
}

static void DrawTransport(App& app, ImVec2 p0, float width) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float h = S(34);
    ImGui::SetCursorScreenPos(p0);
    if (PillButton("##motor", app.motorOn ? "Stop" : "Start", ImVec2(S(92), h), app.motorOn, col::accent)) app.ToggleMotor();
    ImGui::SetCursorScreenPos(p0 + ImVec2(S(100), 0));
    if (PillButton("##cueset", "Set cue", ImVec2(S(84), h), false, col::teal)) app.SetCue();
    ImGui::SetCursorScreenPos(p0 + ImVec2(S(192), 0));
    if (PillButton("##cuejump", "To cue", ImVec2(S(80), h), false, col::teal)) app.JumpToCue();

    // Readouts on the right
    float vel = app.engine.outVel.load();
    char sp[32];
    std::snprintf(sp, sizeof sp, "%+.2fx", vel);
    float x = p0.x + width;
    auto readout = [&](const char* label, const char* value, ImU32 vc) {
        float vw = std::max(TextWidth(g.mono, S(15), value), TextWidth(g.ui, S(10.5f), label));
        x -= vw;
        dl->AddText(g.ui, S(10.5f), ImVec2(x, p0.y - S(1)), col::faint, label);
        dl->AddText(g.mono, S(15), ImVec2(x, p0.y + S(13)), vc, value);
        x -= S(22);
    };
    char pitchTxt[24];
    std::snprintf(pitchTxt, sizeof pitchTxt, "%+.1f%%", (app.pitch - 1.0f) * 100.0f);
    readout("PITCH", pitchTxt, col::dim);
    readout("SPEED", sp, std::fabs(vel) > 0.02f ? col::text : col::dim);
    readout("MODE", ModeName(app.ui.cfg.mode), col::accent);
    readout("HAND", app.ui.touched ? "ON" : "off", app.ui.touched ? col::accent : col::faint);
}

static void DrawTrace(App& app, ImVec2 p0, ImVec2 p1, double now) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, p1, col::panel, S(10));
    SpacedText(dl, g.ui, S(10.5f), p0 + ImVec2(S(12), S(9)), col::dim, "SCRATCH TRACE", S(1.4f));
    // legend
    float lx = p1.x - S(170);
    dl->AddLine(ImVec2(lx, p0.y + S(16)), ImVec2(lx + S(18), p0.y + S(16)), col::accent, S(3));
    dl->AddText(g.ui, S(11.5f), ImVec2(lx + S(24), p0.y + S(8)), col::dim, "sound");
    dl->AddLine(ImVec2(lx + S(80), p0.y + S(16)), ImVec2(lx + S(98), p0.y + S(16)), col::faint, S(1.5f));
    dl->AddText(g.ui, S(11.5f), ImVec2(lx + S(104), p0.y + S(8)), col::dim, "cut");

    ImVec2 a0 = p0 + ImVec2(S(12), S(30)), a1 = p1 - ImVec2(S(12), S(10));
    const double window = app.traceSeconds;
    float W = a1.x - a0.x, H = a1.y - a0.y;
    for (int k = 0; k <= 16; ++k) {
        float x = a0.x + W * k / 16.0f;
        dl->AddLine(ImVec2(x, a0.y), ImVec2(x, a1.y), WithAlpha(col::text, k % 4 == 0 ? 0.07f : 0.03f));
    }
    const std::vector<TracePoint>& tr = app.uiTrace;
    if (tr.size() < 2) return;
    float mn = 1e9f, mx = -1e9f;
    size_t first = 0;
    while (first < tr.size() && now - tr[first].t > window) ++first;
    if (tr.size() - first < 2) return;
    for (size_t i = first; i < tr.size(); ++i) { mn = std::min(mn, tr[i].pos); mx = std::max(mx, tr[i].pos); }
    float span = std::max(0.35f, mx - mn);
    float midv = (mn + mx) * 0.5f;
    mn = midv - span * 0.6f;
    mx = midv + span * 0.6f;

    dl->PushClipRect(a0, a1, true);
    ImVec2 prev;
    bool havePrev = false;
    float prevX = -1e9f;
    for (size_t i = first; i < tr.size(); ++i) {
        const TracePoint& tp = tr[i];
        float x = a1.x - float((now - tp.t) / window) * W;
        if (havePrev && x - prevX < 1.0f && i + 1 < tr.size()) continue;
        ImVec2 pt(x, a1.y - (tp.pos - mn) / (mx - mn) * H);
        if (havePrev) {
            bool open = tp.gain > 0.5f;
            dl->AddLine(prev, pt, open ? col::accent : col::faint, open ? S(2.6f) : S(1.3f));
        }
        prev = pt;
        prevX = x;
        havePrev = true;
    }
    dl->PopClipRect();
}

// ---------------------------------------------------------------------------
// Right panel: modes, controller visualizer, fader, feel
// ---------------------------------------------------------------------------
static void DrawStickViz(App& app, ImVec2 p, float size) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    InputSystem& in = app.ui;
    ImVec2 c = p + ImVec2(size, size) * 0.5f;
    float r = size * 0.44f;
    dl->AddCircleFilled(c, r * 1.08f, col::panel2, 64);
    dl->AddCircle(c, r * 1.08f, col::border, 64, S(1));
    dl->AddCircle(c, r * in.cfg.deadzone, WithAlpha(col::text, 0.08f), 32, S(1));
    ScratchMode m = in.cfg.mode;
    if (m == ScratchMode::Circle) {
        float er = r * in.cfg.engage;
        ImU32 rc = in.circleEngaged ? WithAlpha(col::accent, 0.8f) : WithAlpha(col::text, 0.16f);
        for (int k = 0; k < 40; k += 2) {
            dl->PathArcTo(c, er, k / 40.0f * 2 * kPi, (k + 1) / 40.0f * 2 * kPi, 6);
            dl->PathStroke(rc, 0, S(1.3f));
        }
        dl->AddCircle(c, r, WithAlpha(col::text, 0.1f), 64, S(1));
    } else {
        bool vert = in.cfg.positionAxisY;
        ImVec2 d = vert ? ImVec2(0, r) : ImVec2(r, 0);
        dl->AddLine(c - d, c + d, WithAlpha(col::text, 0.14f), S(2));
        ImVec2 tick = vert ? ImVec2(S(6), 0) : ImVec2(0, S(6));
        dl->AddLine(c + d - tick, c + d + tick, WithAlpha(col::text, 0.25f), S(1.5f));
        dl->AddLine(c - d - tick, c - d + tick, WithAlpha(col::text, 0.25f), S(1.5f));
        float dz = in.cfg.deadzone * r;
        ImVec2 dd = vert ? ImVec2(S(10), dz) : ImVec2(dz, S(10));
        dl->AddRectFilled(c - dd, c + dd, WithAlpha(col::text, 0.05f), S(3));
    }
    // trail: the last ~0.25 s of stick motion
    int nTrail = std::min(in.histCount, 250);
    ImVec2 prevPt;
    for (int k = nTrail - 1; k >= 0; k -= 2) {
        int idx = (in.histHead - 1 - k + InputSystem::kHist * 2) % InputSystem::kHist;
        ImVec2 pt = c + ImVec2(in.histX[idx], in.histY[idx]) * r;
        if (k != nTrail - 1 && k != nTrail - 2) {
            float a = 1.0f - float(k) / std::max(1, nTrail);
            dl->AddLine(prevPt, pt, WithAlpha(in.touched ? col::accent : col::text, a * 0.55f), S(0.6f) + S(2.2f) * a);
        }
        prevPt = pt;
    }
    ImVec2 dot = c + ImVec2(in.sx, in.sy) * r;
    if (in.touched) dl->AddCircleFilled(dot, S(11), WithAlpha(col::accent, 0.2f), 24);
    dl->AddCircleFilled(dot, S(6.5f), in.touched ? col::accent : col::text, 24);
}

static void DrawTriggerBar(ImDrawList* dl, ImVec2 p, ImVec2 size, float v, const char* label, const char* role, ImU32 c,
                           float cutIn) {
    dl->AddRectFilled(p, p + size, col::panel2, S(6));
    float fh = size.y * std::clamp(v, 0.0f, 1.0f);
    if (fh > 1) dl->AddRectFilled(ImVec2(p.x, p.y + size.y - fh), p + size, WithAlpha(c, 0.85f), S(6));
    if (cutIn >= 0) {
        float y = p.y + size.y * (1 - cutIn);
        dl->AddLine(ImVec2(p.x - S(3), y), ImVec2(p.x + size.x + S(3), y), WithAlpha(col::text, 0.5f), S(1));
    }
    float lw = TextWidth(g.ui, S(11.5f), label);
    dl->AddText(g.ui, S(11.5f), ImVec2(p.x + (size.x - lw) * 0.5f, p.y + size.y + S(5)), col::text, label);
    float rw = TextWidth(g.ui, S(10), role);
    dl->AddText(g.ui, S(10), ImVec2(p.x + (size.x - rw) * 0.5f, p.y + size.y + S(19)), col::faint, role);
}

static void DrawFaderViz(App& app, ImVec2 p, float w);
void DrawFaderVizFwd(App& app, ImVec2 p, float w) { DrawFaderViz(app, p, w); }
static void DrawFaderViz(App& app, ImVec2 p, float w) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    InputSystem& in = app.ui;
    float slotY = p.y + S(16);
    float pad = S(28);
    ImVec2 s0(p.x + pad, slotY - S(3)), s1(p.x + w - pad - S(46), slotY + S(3));
    dl->AddRectFilled(s0, s1, IM_COL32(6, 7, 9, 255), S(3));
    for (int k = 0; k <= 10; ++k) {
        float x = s0.x + (s1.x - s0.x) * k / 10.0f;
        dl->AddLine(ImVec2(x, slotY - S(11)), ImVec2(x, slotY - S(7)), WithAlpha(col::text, 0.15f), S(1));
    }
    float cutX = s0.x + (s1.x - s0.x) * in.cfg.cutIn;
    dl->AddLine(ImVec2(cutX, slotY - S(13)), ImVec2(cutX, slotY + S(13)), WithAlpha(col::teal, 0.5f), S(1));
    float capW = S(18), capH = S(30);
    float x = s0.x + (s1.x - s0.x) * in.faderPress;
    dl->AddRectFilled(ImVec2(x - capW * 0.5f, slotY - capH * 0.5f) + ImVec2(0, S(2)), ImVec2(x + capW * 0.5f, slotY + capH * 0.5f) + ImVec2(0, S(2)),
                      IM_COL32(0, 0, 0, 120), S(4));
    dl->AddRectFilled(ImVec2(x - capW * 0.5f, slotY - capH * 0.5f), ImVec2(x + capW * 0.5f, slotY + capH * 0.5f),
                      IM_COL32(210, 214, 222, 255), S(4));
    dl->AddLine(ImVec2(x, slotY - capH * 0.5f + S(4)), ImVec2(x, slotY + capH * 0.5f - S(4)), IM_COL32(40, 44, 52, 255), S(2));
    // sound gate LED
    float g0 = app.engine.outGain.load();
    ImVec2 led(p.x + w - S(22), slotY);
    dl->AddCircleFilled(led, S(13), WithAlpha(col::teal, 0.12f * g0), 24);
    dl->AddCircleFilled(led, S(7), g0 > 0.5f ? col::teal : col::panel3, 24);
    dl->AddText(g.ui, S(10), ImVec2(led.x - S(16), slotY + S(14)), col::faint, "SOUND");
    dl->AddText(g.ui, S(10), ImVec2(s0.x - S(2), slotY + S(14)), col::faint, "REST");
    dl->AddText(g.ui, S(10), ImVec2(s1.x - S(22), slotY + S(14)), col::faint, "PULLED");
    ImGui::Dummy(ImVec2(w, S(48)));
}

static void DrawRightPanel(App& app) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    InputSystem& in = app.ui;
    InputConfig& cfg = in.cfg;
    float w = ImGui::GetContentRegionAvail().x;

    SectionHeader("SCRATCH MODE");
    static const char* modes[] = {"Circle", "Position", "Speed"};
    int mode = int(cfg.mode);
    if (Segmented("mode", modes, 3, &mode)) cfg.mode = ScratchMode(mode);
    ImGui::PushStyleColor(ImGuiCol_Text, V4(col::dim));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
    ImGui::TextUnformatted(ModeHelp(cfg.mode));
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();

    // Controller visual
    ImGui::Dummy(ImVec2(1, S(4)));
    ImVec2 vp = ImGui::GetCursorScreenPos();
    float vs = std::min(S(170), w - S(110));
    DrawStickViz(app, vp, vs);
    const char* ltRole = cfg.ltRole == LtRole::Scratch ? "scratch" : cfg.ltRole == LtRole::Fader ? "fader" : "off";
    float bx = vp.x + vs + S(26);
    ImVec2 barSize(S(24), vs * 0.72f);
    DrawTriggerBar(dl, ImVec2(bx, vp.y + S(6)), barSize, in.lt, "LT", ltRole, col::teal,
                   cfg.ltRole == LtRole::Fader ? cfg.cutIn : -1.0f);
    DrawTriggerBar(dl, ImVec2(bx + S(46), vp.y + S(6)), barSize, in.rt, "RT", "fader", col::accent, cfg.cutIn);
    ImGui::Dummy(ImVec2(w, vs + S(4)));
    char sticktxt[48];
    std::snprintf(sticktxt, sizeof sticktxt, "%s stick  %+.2f  %+.2f", cfg.useRightStick ? "R" : "L", in.sx, -in.sy);
    ImGui::PushFont(g.mono, 12.5f);
    ImGui::TextColored(V4(col::faint), "%s", sticktxt);
    ImGui::PopFont();

    // Fader
    ImGui::Dummy(ImVec2(1, S(6)));
    SectionHeader("CROSSFADER");
    DrawFaderViz(app, ImGui::GetCursorScreenPos(), w);
    static const char* idle[] = {"Open at rest", "Closed at rest"};
    int idleIdx = cfg.faderIdleOpen ? 0 : 1;
    if (Segmented("idle", idle, 2, &idleIdx)) cfg.faderIdleOpen = idleIdx == 0;
    ImGui::Dummy(ImVec2(1, S(2)));
    static const char* curves[] = {"Cut", "Fast", "Smooth"};
    int cv = int(cfg.curve);
    if (Segmented("curve", curves, 3, &cv)) cfg.curve = FaderCurve(cv);
    ImGui::Dummy(ImVec2(1, S(2)));
    LabeledSlider("Cut-in", &cfg.cutIn, 0.02f, 0.6f, "%.2f", 0.12f, "How far the trigger travels before the sound switches");

    // Feel
    ImGui::Dummy(ImVec2(1, S(8)));
    SectionHeader("FEEL");
    switch (cfg.mode) {
        case ScratchMode::Circle:
            LabeledSlider("Gearing", &cfg.gearing, 0.1f, 2.0f, "%.2f turn", 0.5f, "Record turns per full stick circle");
            LabeledSlider("Grab radius", &cfg.engage, 0.3f, 0.9f, "%.2f", 0.55f, "How far out the stick must be to hold the record");
            break;
        case ScratchMode::Position:
            LabeledSlider("Throw", &cfg.posRange, 0.05f, 1.0f, "%.2f turn", 0.25f, "Record travel for a full stick push");
            ImGui::Checkbox("Grab when stick moves", &cfg.positionAutoTouch);
            break;
        case ScratchMode::Speed:
            LabeledSlider("Top speed", &cfg.maxSpeed, 0.5f, 6.0f, "%.1fx", 2.5f);
            break;
        default: break;
    }
    static const char* lt[] = {"LT scratch", "LT fader", "LT off"};
    int lr = int(cfg.ltRole);
    if (Segmented("lt", lt, 3, &lr)) cfg.ltRole = LtRole(lr);
    ImGui::Dummy(ImVec2(1, S(2)));
    if (cfg.ltRole == LtRole::Scratch)
        LabeledSlider("LT throw", &cfg.trigRange, 0.05f, 0.6f, "%.2f turn", 0.2f, "Record travel for a full LT pull");
    float resp = app.engine.response;
    if (LabeledSlider("Response", &resp, 20, 200, "%.0f Hz", 70, "How tightly the record follows your hand. Higher = snappier, lower = smoother"))
        app.engine.response = resp;
    float ms = app.engine.motorStart, mstop = app.engine.motorStop;
    if (LabeledSlider("Motor start", &ms, 0.01f, 1.5f, "%.2f s", 0.12f)) app.engine.motorStart = ms;
    if (LabeledSlider("Motor brake", &mstop, 0.01f, 3.0f, "%.2f s", 0.35f)) app.engine.motorStop = mstop;
    LabeledSlider("Pitch", &app.pitch, 1.0f - app.PitchSpan(), 1.0f + app.PitchSpan(), "%.3fx", 1.0f, "Double-click to reset");
    static const char* rpms[] = {"33 RPM", "45 RPM"};
    int ri = app.rpm > 40 ? 1 : 0;
    if (Segmented("rpm", rpms, 2, &ri)) app.rpm = ri ? 45.0f : 33.333f;

    // Controller map
    ImGui::Dummy(ImVec2(1, S(8)));
    SectionHeader("CONTROLS");
    auto bindText = [&](Bind b) {
        std::string t;
        for (int k = 0; k < kBindSlots; ++k) {
            int btn = cfg.binds[int(b)][k];
            if (btn < 0) continue;
            if (!t.empty()) t += " / ";
            t += ButtonName(btn);
        }
        return t.empty() ? std::string("-") : t;
    };
    std::string stickName = cfg.useRightStick ? "R stick" : "L stick";
    std::string rows[][2] = {
        {stickName, "scratch (mode above)"},
        {"LT", cfg.ltRole == LtRole::Scratch ? "baby scratch" : cfg.ltRole == LtRole::Fader ? "fader" : "off"},
        {"RT", "crossfader"},
        {bindText(Bind::Cut), "cut (hold)"},
        {bindText(Bind::Hand), "hand on record (hold)"},
        {bindText(Bind::Motor), "motor start / stop"},
        {bindText(Bind::SetCue) + "  /  " + bindText(Bind::JumpCue), "set cue / back to cue"},
        {bindText(Bind::PrevSample) + " / " + bindText(Bind::NextSample), "prev / next sample"},
        {bindText(Bind::PrevMode) + " / " + bindText(Bind::NextMode), "scratch mode"},
        {bindText(Bind::Beat), "beat on / off"},
        {bindText(Bind::Record), "record"},
    };
    for (auto& r : rows) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        dl->PushClipRect(p, p + ImVec2(w * 0.5f - S(4), S(16)), true);
        dl->AddText(g.ui, S(12.5f), p, col::text, r[0].c_str());
        dl->PopClipRect();
        dl->AddText(g.ui, S(12.5f), p + ImVec2(w * 0.5f, 0), col::dim, r[1].c_str());
        ImGui::Dummy(ImVec2(w, S(13)));
    }
    ImGui::Dummy(ImVec2(1, S(2)));
    ImGui::PushStyleColor(ImGuiCol_Text, V4(col::faint));
    ImGui::TextWrapped("Keys: Space cut, Enter motor, C/V cue, arrows, 1-3 modes, B beat, R record. Remap buttons in Settings.");
    ImGui::PopStyleColor();
}

// ---------------------------------------------------------------------------
// Settings window (tabbed)
// ---------------------------------------------------------------------------
void Note(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, V4(col::faint));
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

void Gap(float px) { ImGui::Dummy(ImVec2(1, S(px))); }

static void TabAudio(App& app) {
    SectionHeader("OUTPUT DEVICE");
    float w = ImGui::GetContentRegionAvail().x;
    std::string cur = app.audioDevice < 0 || app.audioDevice >= (int)g.devices.size() ? "System default"
                                                                                       : g.devices[app.audioDevice].name;
    ImGui::SetNextItemWidth(w - S(96));
    if (ImGui::BeginCombo("##dev", cur.c_str())) {
        if (ImGui::Selectable("System default", app.audioDevice < 0)) app.audioDevice = -1;
        for (auto& d : g.devices) {
            ImGui::PushID(d.index);
            if (ImGui::Selectable(d.name.c_str(), app.audioDevice == d.index)) app.audioDevice = d.index;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (PillButton("##refresh", "Refresh", ImVec2(S(88), S(30)), false, col::accent)) g.devices = app.engine.ListDevices();
    Gap(4);
    ImGui::PushStyleColor(ImGuiCol_Text, V4(col::dim));
    ImGui::TextUnformatted("Buffer size (frames). Smaller = less delay, but may crackle on slow systems.");
    ImGui::PopStyleColor();
    static const char* bufs[] = {"64", "128", "256", "512", "1024"};
    static const int bufVals[] = {64, 128, 256, 512, 1024};
    int bi = 2;
    for (int i = 0; i < 5; ++i) if (bufVals[i] == app.bufferFrames) bi = i;
    if (Segmented("buf", bufs, 5, &bi)) app.bufferFrames = bufVals[bi];
    Gap(6);
    if (PillButton("##apply", "Apply audio settings", ImVec2(S(180), S(32)), true, col::accent)) {
        app.RestartAudio();
        app.PushToast("Audio: " + app.engine.DeviceName());
    }
    ImGui::SameLine();
    uint32_t per = app.engine.PeriodFrames();
    ImGui::PushStyleColor(ImGuiCol_Text, V4(col::faint));
    ImGui::Text("  Now: %s, %.1f ms", app.engine.DeviceName().c_str(), per * 1000.0 / app.engine.SampleRate());
    ImGui::PopStyleColor();

    Gap(14);
    SectionHeader("PLAYBACK");
    ImGui::PushStyleColor(ImGuiCol_Text, V4(col::dim));
    ImGui::TextUnformatted("When the record reaches either end of the sample");
    ImGui::PopStyleColor();
    static const char* ends[] = {"Stop at the edge", "Loop around"};
    int ei = app.engine.loopDeck ? 1 : 0;
    if (Segmented("ends", ends, 2, &ei)) app.engine.loopDeck = ei == 1;
    Gap(4);
    ImGui::PushStyleColor(ImGuiCol_Text, V4(col::dim));
    ImGui::TextUnformatted("Output protection");
    ImGui::PopStyleColor();
    static const char* lims[] = {"Soft limiter", "Hard clip"};
    int li = app.engine.limiter ? 0 : 1;
    if (Segmented("lim", lims, 2, &li)) app.engine.limiter = li == 0;
    Gap(4);
    float mv = app.engine.masterVol;
    if (LabeledSlider("Master volume", &mv, 0, 1, "%.2f", 0.85f)) app.engine.masterVol = mv;
}

static void DrawStickViz(App& app, ImVec2 p, float size);

static void TabController(App& app) {
    InputConfig& cfg = app.ui.cfg;
    float w = ImGui::GetContentRegionAvail().x;
    SectionHeader("CONTROLLER");
    ImVec2 p = ImGui::GetCursorScreenPos();
    float vs = S(150);
    DrawStickViz(app, p, vs);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float tx = p.x + vs + S(18);
    std::string name = app.ui.connected ? app.ui.padName : "No controller connected";
    dl->AddText(g.ui, S(15), ImVec2(tx, p.y + S(8)), app.ui.connected ? col::text : col::dim, name.c_str());
    char buf[96];
    std::snprintf(buf, sizeof buf, "Stick %+.2f %+.2f   LT %.2f   RT %.2f", app.ui.sx, -app.ui.sy, app.ui.lt, app.ui.rt);
    dl->AddText(g.mono, S(12), ImVec2(tx, p.y + S(32)), col::dim, buf);
    const char* hint = "Move the stick: the dot should rest inside the inner ring. If it drifts, raise the deadzone.";
    ImGui::SetCursorScreenPos(ImVec2(tx, p.y + S(56)));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + (w - vs - S(18)));
    ImGui::PushStyleColor(ImGuiCol_Text, V4(col::faint));
    ImGui::TextUnformatted(hint);
    ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
    ImGui::SetCursorScreenPos(p + ImVec2(0, vs + S(8)));
    ImGui::Dummy(ImVec2(w, 1));

    static const char* sticks[] = {"Scratch with left stick", "Right stick"};
    int si = cfg.useRightStick ? 1 : 0;
    if (Segmented("stick", sticks, 2, &si)) cfg.useRightStick = si == 1;
    Gap(2);
    static const char* dirs[] = {"Clockwise = forward", "Counter-clockwise = forward"};
    int di = cfg.circleReverse ? 1 : 0;
    if (Segmented("dir", dirs, 2, &di)) cfg.circleReverse = di == 1;
    Gap(2);
    static const char* axes[] = {"Position/Speed: left-right", "up-down"};
    int ai = cfg.positionAxisY ? 1 : 0;
    if (Segmented("axis", axes, 2, &ai)) cfg.positionAxisY = ai == 1;
    Gap(4);
    LabeledSlider("Deadzone", &cfg.deadzone, 0.02f, 0.35f, "%.2f", 0.10f, "Stick movement ignored around the center");
    LabeledSlider("Grab radius (circle)", &cfg.engage, 0.3f, 0.9f, "%.2f", 0.55f, "How far out the stick must be to hold the record");
    LabeledSlider("Release gap (circle)", &cfg.releaseGap, 0.02f, 0.4f, "%.2f", 0.15f,
                  "How far back inside the grab radius before the record is released. Bigger = fewer accidental releases");
    LabeledSlider("Speed curve", &cfg.speedCurve, 1.0f, 3.0f, "%.1f", 1.6f, "Speed mode response. 1 = linear, higher = finer control near center");
    Gap(2);
    static const char* rum[] = {"Rumble feedback on", "Off"};
    int ri = cfg.rumble ? 0 : 1;
    if (Segmented("rumble", rum, 2, &ri)) cfg.rumble = ri == 0;
}

static void TabTurntable(App& app) {
    TurntableConfig& tc = app.ui.cfg.tt;
    float w = ImGui::GetContentRegionAvail().x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    SectionHeader("HARDWARE TURNTABLE");
    {
        ImVec2 p = ImGui::GetCursorScreenPos();
        bool on = app.turntable.Connected();
        ImU32 dot = on ? col::green : col::faint;
        dl->AddCircleFilled(p + ImVec2(S(6), S(10)), S(4.5f), dot, 16);
        std::string dev = app.turntable.DeviceName();
        std::string status = on ? "Connected: " + (dev.empty() ? app.turntable.PortName() : dev + " (" + app.turntable.PortName() + ")")
                           : !app.turntable.Available() ? "MIDI isn't available on this system"
                           : tc.port == "off" ? "Turned off"
                                              : "Not connected. Plug in a ScratchPad Turntable, or a phone running ScratchPad Touch.";
        dl->PushClipRect(p, p + ImVec2(w, S(22)), true);
        dl->AddText(g.ui, S(14), p + ImVec2(S(18), S(2)), on ? col::text : col::dim, status.c_str());
        dl->PopClipRect();
        ImGui::Dummy(ImVec2(w, S(24)));
    }
    static std::vector<std::string> ports;
    static double lastList = -10;
    double t = ImGui::GetTime();
    if (t - lastList > 2.0) { ports = app.turntable.ListPorts(); lastList = t; }
    std::string cur = tc.port == "auto" ? "Automatic (finds ScratchPad)" : tc.port == "off" ? "Off" : tc.port;
    ImGui::SetNextItemWidth(w);
    if (ImGui::BeginCombo("##ttport", cur.c_str())) {
        if (ImGui::Selectable("Automatic (finds ScratchPad)", tc.port == "auto")) tc.port = "auto";
        if (ImGui::Selectable("Off", tc.port == "off")) tc.port = "off";
        for (size_t i = 0; i < ports.size(); ++i) {
            ImGui::PushID(int(i));
            if (ImGui::Selectable(ports[i].c_str(), tc.port == ports[i])) tc.port = ports[i];
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    Gap(4);
    // Live readout
    {
        ImVec2 p = ImGui::GetCursorScreenPos();
        char buf[96];
        std::snprintf(buf, sizeof buf, "Platter %+6.1f RPM", app.ui.ttRpm);
        dl->AddText(g.mono, S(13), p, app.ui.ttTouched ? col::accent : col::dim, buf);
        float fx = p.x + S(190), fw = w - S(190);
        dl->AddText(g.mono, S(13), ImVec2(fx, p.y), col::dim, "Fader");
        ImVec2 b0(fx + S(52), p.y + S(5)), b1(fx + fw, p.y + S(11));
        dl->AddRectFilled(b0, b1, col::panel3, S(3));
        if (app.ui.ttFader >= 0)
            dl->AddRectFilled(b0, ImVec2(b0.x + (b1.x - b0.x) * app.ui.ttFader, b1.y), col::teal, S(3));
        std::string held;
        for (int i = 0; i < kTurntableButtons; ++i)
            if (app.ui.ttHeld & (1u << i)) { held += TurntableButtonLabel(i); held += "  "; }
        dl->AddText(g.mono, S(12), p + ImVec2(0, S(20)), col::faint, held.empty() ? "Buttons: none held" : held.c_str());
        ImGui::Dummy(ImVec2(w, S(40)));
    }

    SectionHeader("PLATTER");
    float cpr = float(tc.countsPerRev);
    if (LabeledSlider("Steps per turn", &cpr, 400, 10000, "%.0f", 4000,
                      "4 x your encoder's pulses per revolution (1000 P/R = 4000). Must match for 1:1 scratching"))
        tc.countsPerRev = int(cpr + 0.5f);
    static const char* dirs[] = {"Normal direction", "Reversed"};
    int di = tc.reverse ? 1 : 0;
    if (Segmented("ttdir", dirs, 2, &di)) tc.reverse = di == 1;
    Gap(2);
    static const char* touch[] = {"Moving the platter grabs", "Only the hand button grabs"};
    int ti = tc.autoTouch ? 0 : 1;
    if (Segmented("tttouch", touch, 2, &ti)) tc.autoTouch = ti == 0;
    Gap(4);
    if (tc.autoTouch)
        LabeledSlider("Let go after", &tc.releaseMs, 10, 300, "%.0f ms", 80,
                      "How long the platter must be still before the record plays on by itself");
    Gap(6);
    SectionHeader("FADER");
    static const char* fd[] = {"Normal", "Reversed"};
    int fi = tc.faderReverse ? 1 : 0;
    if (Segmented("ttfader", fd, 2, &fi)) tc.faderReverse = fi == 1;
    Gap(2);
    Note("The turntable's fader works like RT: curve, cut-in and rest state are on the Fader tab.");

    Gap(8);
    SectionHeader("TURNTABLE BUTTONS");
    float comboW = S(230);
    for (int i = 0; i < kTurntableButtons; ++i) {
        ImGui::PushID(1000 + i);
        ImVec2 p = ImGui::GetCursorScreenPos();
        bool down = app.ui.ttHeld & (1u << i);
        dl->AddText(g.ui, S(14), p + ImVec2(0, S(5)), down ? col::accent : col::text, TurntableButtonLabel(i));
        ImGui::SetCursorScreenPos(p + ImVec2(w - comboW, 0));
        ImGui::SetNextItemWidth(comboW);
        int b = tc.buttons[i];
        if (ImGui::BeginCombo("##fn", b < 0 ? "-" : BindName(Bind(b)))) {
            if (ImGui::Selectable("-", b < 0)) tc.buttons[i] = -1;
            for (int k = 0; k < kBindCount; ++k)
                if (ImGui::Selectable(BindName(Bind(k)), b == k)) tc.buttons[i] = k;
            ImGui::EndCombo();
        }
        ImGui::SetCursorScreenPos(p + ImVec2(0, S(34)));
        ImGui::Dummy(ImVec2(w, 0));
        ImGui::PopID();
    }
    Gap(4);
    if (PillButton("##ttreset", "Reset turntable buttons", ImVec2(S(210), S(30)), false, col::accent)) tc.ResetButtons();
}

static void TabButtons(App& app) {
    InputConfig& cfg = app.ui.cfg;
    SectionHeader("BUTTON MAPPING");
    Note("Click a slot, then press a controller button. Right-click a slot to clear it. Esc cancels.");
    Gap(4);
    if (g.rebindBind >= 0 && ImGui::IsKeyPressed(ImGuiKey_Escape)) g.rebindBind = g.rebindSlot = -1;
    float w = ImGui::GetContentRegionAvail().x;
    float slotW = S(130);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int b = 0; b < kBindCount; ++b) {
        ImGui::PushID(b);
        ImVec2 p = ImGui::GetCursorScreenPos();
        if (b % 2 == 0) dl->AddRectFilled(p - ImVec2(S(6), S(2)), p + ImVec2(w + S(6), S(32)), WithAlpha(col::panel2, 0.5f), S(6));
        dl->AddText(g.ui, S(14), p + ImVec2(0, S(6)), col::text, BindName(Bind(b)));
        for (int k = 0; k < kBindSlots; ++k) {
            ImGui::SetCursorScreenPos(p + ImVec2(w - (kBindSlots - k) * (slotW + S(8)) + S(8), 0));
            ImGui::PushID(k);
            bool capturing = g.rebindBind == b && g.rebindSlot == k;
            int btn = cfg.binds[b][k];
            const char* label = capturing ? "Press a button..." : btn < 0 ? "+ add" : ButtonName(btn);
            if (PillButton("##slot", label, ImVec2(slotW, S(28)), capturing, col::accent)) {
                if (capturing) g.rebindBind = g.rebindSlot = -1;
                else { g.rebindBind = b; g.rebindSlot = k; }
            }
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) { cfg.binds[b][k] = -1; g.rebindBind = g.rebindSlot = -1; }
            ImGui::PopID();
        }
        ImGui::SetCursorScreenPos(p + ImVec2(0, S(36)));
        ImGui::Dummy(ImVec2(w, 0));
        ImGui::PopID();
    }
    Gap(6);
    if (PillButton("##resetbinds", "Reset buttons to defaults", ImVec2(S(210), S(30)), false, col::accent)) {
        cfg.ResetBindings();
        g.rebindBind = g.rebindSlot = -1;
    }
    Gap(6);
    Note("The sticks and triggers are set on the Controller and Feel tabs. Keyboard: Space cut, Enter motor, C / V cue, "
         "Left / Right samples, Up / Down or 1-3 modes, B beat, R record, Ctrl+O add samples.");
}

static void TabFeel(App& app) {
    InputConfig& cfg = app.ui.cfg;
    SectionHeader("SCRATCH MODES");
    LabeledSlider("Circle gearing", &cfg.gearing, 0.1f, 2.0f, "%.2f turn", 0.5f, "Record turns per full stick circle");
    LabeledSlider("Position throw", &cfg.posRange, 0.05f, 1.0f, "%.2f turn", 0.25f, "Record travel for a full stick push");
    ImGui::Checkbox("Position mode: grab when the stick moves", &cfg.positionAutoTouch);
    LabeledSlider("Speed mode top speed", &cfg.maxSpeed, 0.5f, 6.0f, "%.1fx", 2.5f);
    Gap(8);
    SectionHeader("LEFT TRIGGER");
    static const char* lt[] = {"Baby scratch", "Second fader", "Off"};
    int lr = int(cfg.ltRole);
    if (Segmented("lt", lt, 3, &lr)) cfg.ltRole = LtRole(lr);
    Gap(2);
    LabeledSlider("LT throw", &cfg.trigRange, 0.05f, 0.6f, "%.2f turn", 0.2f, "Record travel for a full LT pull");
    Gap(8);
    SectionHeader("PLATTER");
    float resp = app.engine.response;
    if (LabeledSlider("Hand response", &resp, 20, 200, "%.0f Hz", 70,
                      "How tightly the record follows your hand. Higher = snappier, lower = smoother"))
        app.engine.response = resp;
    float ms = app.engine.motorStart, mstop = app.engine.motorStop;
    if (LabeledSlider("Motor start time", &ms, 0.01f, 1.5f, "%.2f s", 0.12f)) app.engine.motorStart = ms;
    if (LabeledSlider("Motor brake time", &mstop, 0.01f, 3.0f, "%.2f s", 0.35f)) app.engine.motorStop = mstop;
    static const char* rpms[] = {"33 RPM", "45 RPM"};
    int ri = app.rpm > 40 ? 1 : 0;
    if (Segmented("rpm", rpms, 2, &ri)) app.rpm = ri ? 45.0f : 33.333f;
    Gap(2);
    static const char* ranges[] = {"Pitch +/-8%", "+/-16%", "+/-50%"};
    if (Segmented("prange", ranges, 3, &app.pitchRange))
        app.pitch = std::clamp(app.pitch, 1.0f - app.PitchSpan(), 1.0f + app.PitchSpan());
    Gap(2);
    LabeledSlider("Pitch", &app.pitch, 1.0f - app.PitchSpan(), 1.0f + app.PitchSpan(), "%.3fx", 1.0f, "Double-click to reset");
}

static void TabFader(App& app) {
    InputConfig& cfg = app.ui.cfg;
    SectionHeader("CROSSFADER");
    float w = ImGui::GetContentRegionAvail().x;
    void DrawFaderVizFwd(App&, ImVec2, float);
    DrawFaderVizFwd(app, ImGui::GetCursorScreenPos(), w);
    static const char* idle[] = {"Sound on at rest", "Sound off at rest"};
    int idleIdx = cfg.faderIdleOpen ? 0 : 1;
    if (Segmented("idle", idle, 2, &idleIdx)) cfg.faderIdleOpen = idleIdx == 0;
    Gap(2);
    static const char* curves[] = {"Cut (instant)", "Fast", "Smooth"};
    int cv = int(cfg.curve);
    if (Segmented("curve", curves, 3, &cv)) cfg.curve = FaderCurve(cv);
    Gap(4);
    LabeledSlider("Cut-in", &cfg.cutIn, 0.02f, 0.6f, "%.2f", 0.12f, "How far the trigger travels before the sound switches");
    float ramp = app.engine.faderRampMs;
    if (LabeledSlider("Cut softness", &ramp, 0.1f, 5.0f, "%.1f ms", 0.6f,
                      "Tiny fade on every cut. Lower = sharper clicks-and-all, higher = rounder"))
        app.engine.faderRampMs = ramp;
    Gap(6);
    Note("RT is always a fader. Set LT to \"Second fader\" on the Feel tab to cut with either trigger. "
         "The cut button (A by default) and Space flip the fader while held.");
}

static void TabDisplay(App& app) {
    SectionHeader("INTERFACE SIZE");
    float sc = g.pendingScale > 0 ? g.pendingScale : app.uiScale;
    LabeledSlider("Scale", &sc, 0.75f, 1.6f, "%.2fx", 1.0f, "Applied when you let go of the slider");
    if (ImGui::IsItemActive() || sc != app.uiScale) g.pendingScale = sc;
    if (!ImGui::IsItemActive() && g.pendingScale > 0) {
        app.uiScale = g.pendingScale;
        g.pendingScale = -1;
        app.themeDirty = true;
    }
    Gap(8);
    SectionHeader("ACCENT COLOUR");
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    for (int i = 0; i < 6; ++i) {
        ImVec2 c = p + ImVec2(S(22) + i * S(64), S(22));
        ImGui::SetCursorScreenPos(c - ImVec2(S(22), S(22)));
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("acc", ImVec2(S(44), S(44)))) { app.accent = i; app.themeDirty = true; }
        bool hov = ImGui::IsItemHovered();
        ImGui::PopID();
        if (app.accent == i) dl->AddCircle(c, S(19), col::text, 32, S(2));
        dl->AddCircleFilled(c, hov ? S(15) : S(14), kAccents[i].c, 32);
        float tw = TextWidth(g.ui, S(11), kAccents[i].name);
        dl->AddText(g.ui, S(11), c + ImVec2(-tw * 0.5f, S(24)), col::dim, kAccents[i].name);
    }
    ImGui::SetCursorScreenPos(p + ImVec2(0, S(66)));
    ImGui::Dummy(ImVec2(1, 1));
    Gap(8);
    SectionHeader("VIEWS");
    LabeledSlider("Scratch trace length", &app.traceSeconds, 1.0f, 8.0f, "%.1f s", 4.0f);
    LabeledSlider("Waveform zoom", &app.waveSeconds, 0.5f, 20.0f, "%.1f s", 3.0f, "Also: scroll over the waveform");
    Gap(2);
    static const char* tips[] = {"Tooltips on", "Off"};
    int ti = app.tooltips ? 0 : 1;
    if (Segmented("tips", tips, 2, &ti)) app.tooltips = ti == 0;
    Gap(6);
    if (PillButton("##welcome", "Show quick start", ImVec2(S(160), S(30)), false, col::accent)) g.openWelcome = true;
}

static void TabAbout(App& app, double now) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    SpacedText(dl, g.ui, S(22), p, col::text, "SCRATCHPAD", S(4));
    dl->AddText(g.mono, S(13), p + ImVec2(0, S(32)), col::accent, "Version " SCRATCHPAD_VERSION);
    ImGui::Dummy(ImVec2(1, S(56)));
    ImGui::TextWrapped("An open-source digital turntable you scratch with a game controller.");
    Gap(4);
    Note("Released under the MIT License. Built with SDL3 (zlib), Dear ImGui (MIT), miniaudio (MIT-0) and the "
         "Roboto and Cousine fonts (Apache 2.0).");
    Gap(6);
    if (PillButton("##gh", "Project page on GitHub", ImVec2(S(200), S(30)), false, col::accent))
        SDL_OpenURL("https://github.com/d3isui/scratchpad");
    ImGui::SameLine();
    if (PillButton("##data", "Open settings folder", ImVec2(S(180), S(30)), false, col::accent)) {
        if (char* pref = SDL_GetPrefPath("ScratchPad", "ScratchPad")) {
            std::string dir = pref;
            SDL_free(pref);
            SDL_OpenURL(("file:///" + (dir.size() && dir[0] == '/' ? dir.substr(1) : dir)).c_str());
        }
    }
    Gap(16);
    SectionHeader("RESET");
    bool armed = now < g.resetArmedUntil;
    if (PillButton("##resetall", armed ? "Click again to confirm" : "Reset all settings", ImVec2(S(200), S(30)), armed, col::rec)) {
        if (armed) {
            app.ResetSettings();
            g.resetArmedUntil = 0;
        } else {
            g.resetArmedUntil = now + 3.0;
        }
    }
    Gap(2);
    Note("Restores every setting and button to its default. Your loaded samples are kept.");
}

static void DrawSettings(App& app, double now) {
    if (g.openSettings) {
        ImGui::OpenPopup("Settings");
        g.openSettings = false;
    }
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImVec2 size(std::min(S(760), ds.x - S(40)), std::min(S(640), ds.y - S(40)));
    ImGui::SetNextWindowSize(size);
    ImGui::SetNextWindowPos(ds * 0.5f, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(22), S(20)));
    if (!ImGui::BeginPopupModal("Settings", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove)) {
        ImGui::PopStyleVar();
        if (g.rebindBind >= 0) g.rebindBind = g.rebindSlot = -1;
        return;
    }
    ImGui::PopStyleVar();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 hp = ImGui::GetCursorScreenPos();
    dl->AddText(g.ui, S(20), hp, col::text, "Settings");
    float w = ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorScreenPos(hp + ImVec2(w - S(96), -S(2)));
    bool close = PillButton("##done", "Done", ImVec2(S(96), S(30)), true, col::accent);
    ImGui::SetCursorScreenPos(hp + ImVec2(0, S(40)));
    static const char* tabs[] = {"Audio", "Controller", "Turntable", "Buttons", "Feel", "Fader", "Display", "About"};
    int prevTab = g.settingsTab;
    Segmented("tabs", tabs, 8, &g.settingsTab);
    if (prevTab != g.settingsTab) g.rebindBind = g.rebindSlot = -1;
    Gap(10);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::BeginChild("tabbody", ImVec2(0, 0), 0);
    switch (g.settingsTab) {
        case 0: TabAudio(app); break;
        case 1: TabController(app); break;
        case 2: TabTurntable(app); break;
        case 3: TabButtons(app); break;
        case 4: TabFeel(app); break;
        case 5: TabFader(app); break;
        case 6: TabDisplay(app); break;
        default: TabAbout(app, now); break;
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    if (close || (g.rebindBind < 0 && ImGui::IsKeyPressed(ImGuiKey_Escape))) {
        g.rebindBind = g.rebindSlot = -1;
        app.SaveSettings();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// ---------------------------------------------------------------------------
// First-run quick start
// ---------------------------------------------------------------------------
static void DrawWelcome(App& app) {
    if (app.showWelcome) {
        g.openWelcome = true;
        app.showWelcome = false;
    }
    if (g.openWelcome) {
        ImGui::OpenPopup("Welcome");
        g.openWelcome = false;
    }
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(ImVec2(std::min(S(560), ds.x - S(40)), 0));
    ImGui::SetNextWindowPos(ds * 0.5f, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(28), S(24)));
    if (!ImGui::BeginPopupModal("Welcome", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove)) {
        ImGui::PopStyleVar();
        return;
    }
    ImGui::PopStyleVar();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    SpacedText(dl, g.ui, S(13), p, col::accent, "WELCOME TO", S(2));
    SpacedText(dl, g.ui, S(26), p + ImVec2(0, S(20)), col::text, "SCRATCHPAD", S(5));
    ImGui::Dummy(ImVec2(1, S(60)));
    struct Step { const char* t; const char* d; };
    const Step steps[] = {
        {"Plug in a controller", app.ui.connected ? "Found it. You're ready." : "Xbox, PlayStation, Switch Pro, 8BitDo... any SDL controller. No controller? Drag the record with your mouse."},
        {"Roll the left stick around its rim", "That's Circle mode: the stick angle is the record. Clockwise pushes forward, back pulls it back."},
        {"Cut with RT (or hold A / Space)", "The right trigger is your crossfader. Pull LT for a quick baby scratch."},
        {"Make it yours", "Load your own samples with + Add or drag and drop. Tune the feel and remap buttons in Settings."},
    };
    float w = ImGui::GetContentRegionAvail().x;
    for (int i = 0; i < 4; ++i) {
        ImVec2 q = ImGui::GetCursorScreenPos();
        dl->AddCircleFilled(q + ImVec2(S(14), S(14)), S(14), WithAlpha(col::accent, 0.16f), 24);
        char n[4];
        std::snprintf(n, sizeof n, "%d", i + 1);
        dl->AddText(g.ui, S(14), q + ImVec2(S(10), S(6)), col::accent, n);
        dl->AddText(g.ui, S(15), q + ImVec2(S(42), S(5)), col::text, steps[i].t);
        ImGui::SetCursorScreenPos(q + ImVec2(S(42), S(26)));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w - S(42));
        ImGui::PushStyleColor(ImGuiCol_Text, V4(col::dim));
        ImGui::TextUnformatted(steps[i].d);
        ImGui::PopStyleColor();
        ImGui::PopTextWrapPos();
        ImGui::SetCursorScreenPos(ImVec2(q.x, ImGui::GetCursorScreenPos().y + S(10)));
    }
    Gap(6);
    if (PillButton("##go", "Start scratching", ImVec2(S(180), S(36)), true, col::accent) ||
        ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsKeyPressed(ImGuiKey_Enter)) {
        app.settings.SetB("welcomed", true);
        app.SaveSettings();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------
void UiOpenSettings(App& app, int tab) {
    g.devices = app.engine.ListDevices();
    g.openSettings = true;
    g.settingsTab = std::clamp(tab, 0, 7);
}

void UiTakeMouse(bool& active, double& delta) {
    active = g.mouseScratching;
    delta = g.mouseDelta;
    g.mouseDelta = 0;
}

void UiDraw(App& app, double now) {
    ImGuiIO& io = ImGui::GetIO();
    ImVec2 ds = io.DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ds);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    const float topH = S(60), statusH = S(30), pad = S(14);
    DrawTopBar(app, ImVec2(0, 0), ImVec2(ds.x, topH), now);

    float leftW = std::clamp(ds.x * 0.2f, S(250), S(300));
    float rightW = std::clamp(ds.x * 0.24f, S(300), S(350));
    float y0 = topH, y1 = ds.y - statusH;

    // Left & right panels (scrollable children)
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(16), S(16)));
    ImGui::SetCursorScreenPos(ImVec2(pad, y0));
    ImGui::BeginChild("left", ImVec2(leftW, y1 - y0), ImGuiChildFlags_Borders);
    DrawLeftPanel(app, now);
    ImGui::EndChild();
    if (app.view == 0) {
        ImGui::SetCursorScreenPos(ImVec2(ds.x - pad - rightW, y0));
        ImGui::BeginChild("right", ImVec2(rightW, y1 - y0), ImGuiChildFlags_Borders);
        DrawRightPanel(app);
        ImGui::EndChild();
    }
    ImGui::PopStyleVar();
    if (app.view == 1) {
        DrawBeatLab(app, ImVec2(pad + leftW + pad, y0), ImVec2(ds.x - pad, y1), now);
    } else {

    // Center column
    float cx0 = pad + leftW + pad, cx1 = ds.x - pad - rightW - pad;
    float cw = cx1 - cx0;
    float waveH = S(118);
    DrawWaveform(app, ImVec2(cx0, y0), ImVec2(cx1, y0 + waveH));
    float traceH = std::clamp((y1 - y0) * 0.2f, S(120), S(180));
    float transportH = S(46);
    float platTop = y0 + waveH + S(12);
    float platBot = y1 - traceH - transportH - S(10);
    float availH = platBot - platTop;
    float R = std::max(S(80), std::min(cw / 2.5f, availH / 2.12f));
    ImVec2 pc(cx0 + cw * 0.46f, platTop + availH * 0.5f + S(4));
    DrawPlatter(app, pc, R);
    DrawTransport(app, ImVec2(cx0, platBot + S(4)), cw);
    DrawTrace(app, ImVec2(cx0, y1 - traceH), ImVec2(cx1, y1), now);
    }

    // Status bar
    float sy = ds.y - statusH;
    double tnow = SDL_GetTicks() / 1000.0;
    const Toast* latest = app.toasts.empty() ? nullptr : &app.toasts.back();
    if (latest && tnow - latest->time < 5.0) {
        float a = float(std::min(1.0, (5.0 - (tnow - latest->time)) / 0.6));
        dl->AddCircleFilled(ImVec2(pad + S(6), sy + statusH * 0.5f), S(3.5f), WithAlpha(latest->error ? col::rec : col::teal, a), 12);
        dl->AddText(g.ui, S(13), ImVec2(pad + S(18), sy + statusH * 0.5f - S(8)), WithAlpha(col::text, a), latest->text.c_str());
    } else {
        dl->AddText(g.ui, S(13), ImVec2(pad, sy + statusH * 0.5f - S(8)), col::faint,
                    "Tip: Circle mode feels most like a record. Hold A or Space for quick cuts.");
    }
    char info[200];
    uint32_t per = app.engine.PeriodFrames();
    std::snprintf(info, sizeof info, "%s  |  %u Hz  |  %u frames (%.1f ms)", app.engine.DeviceName().c_str(),
                  app.engine.SampleRate(), per, per * 1000.0 / app.engine.SampleRate());
    float iw = TextWidth(g.mono, S(12), info);
    dl->AddText(g.mono, S(12), ImVec2(ds.x - pad - iw, sy + statusH * 0.5f - S(7)), col::faint, info);

    DrawSettings(app, now);
    DrawWelcome(app);
    ImGui::End();
}
