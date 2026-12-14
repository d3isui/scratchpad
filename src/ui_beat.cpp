// Beat Lab: the beat generator / sequencer screen.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>

#include "app.h"
#include "beat/beat.h"
#include "ui_common.h"

using namespace beat;

namespace {

const ImU32 kBassCol = IM_COL32(52, 214, 196, 255);
const ImU32 kKeysCol = IM_COL32(150, 105, 250, 255);

struct BeatLabState {
    int sel = 0;        // selected track, kTracks = mixer
    int lane = 0;       // 0 velocity, 1 chance, 2 ratchet
    // grid painting
    int paintTrack = -1;
    bool paintOn = false;
    // piano roll
    int rollStart = -1, rollDegree = 0;
    bool editedThisFrame = false;
    Project frameStart;
    Pattern clipboard;
    bool hasClipboard = false;
    std::mt19937 rng{std::random_device{}()};
} B;

Project& P(App& app) { return app.studio->proj; }
Pattern& Cur(App& app) { return P(app).patterns[P(app).current]; }

void BeginEdit(App& app) {
    if (B.editedThisFrame) return;
    B.editedThisFrame = true;
    app.studio->CheckpointFrom(B.frameStart);
}
void Dirty(App& app) { app.studio->MarkDirty(); }
void KitCombo(App& app, float w);

// A slider confined to a box of width w at pos (LabeledSlider fills its parent's width).
bool SliderBox(App& app, const char* id, ImVec2 pos, float w, const char* label, float* v, float mn, float mx,
               const char* fmt, float def, const char* tip = nullptr) {
    ImGui::SetCursorScreenPos(pos);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::BeginChild(id, ImVec2(w, S(36)), 0,
                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    float before = *v;
    bool ch = LabeledSlider(label, v, mn, mx, fmt, def, tip);
    if (ImGui::IsItemActivated() || *v != before) BeginEdit(app);
    if (ch) Dirty(app);
    ImGui::EndChild();
    ImGui::PopStyleVar();
    return ch;
}

// Same, but inside the current layout (for editor side panels)
bool Slider(App& app, const char* label, float* v, float mn, float mx, const char* fmt, float def, const char* tip = nullptr) {
    float before = *v;
    bool ch = LabeledSlider(label, v, mn, mx, fmt, def, tip);
    if (ImGui::IsItemActivated() || *v != before) BeginEdit(app);
    if (ch) Dirty(app);
    return ch;
}

bool Seg(App& app, const char* id, const char* const* labels, int n, int* cur, float w = -1) {
    if (Segmented(id, labels, n, cur, w)) {
        BeginEdit(app);
        Dirty(app);
        return true;
    }
    return false;
}

bool Pill(const char* id, const char* label, ImVec2 pos, float w, bool active = false, ImU32 c = 0) {
    ImGui::SetCursorScreenPos(pos);
    return PillButton(id, label, ImVec2(w, S(30)), active, c ? c : col::accent);
}

void Card(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    dl->AddRectFilled(a, b, col::panel, S(12));
    dl->AddRect(a, b, col::border, S(12));
}

std::string DegreeName(const Project& p, int degree) {
    int semis = ScaleDegreeSemis(p.scale, degree);
    int midi = BassMidi(p, degree);
    char buf[16];
    std::snprintf(buf, sizeof buf, "%s%d", KeyName(p.key + semis), midi / 12 - 1);
    return buf;
}

int ChordRootAt(const Pattern& pt, int step) {
    int d = pt.chords[std::clamp(step / 8, 0, kChordSlots - 1)].degree;
    return d >= 1 ? d - 1 : 0;
}

// ---------------------------------------------------------------------------
// Header: transport, patterns, generator, files
// ---------------------------------------------------------------------------
void DrawHeader(App& app, ImVec2 a, ImVec2 b, double now) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    Project& p = P(app);
    const float pad = S(14);
    float x = a.x + pad, y = a.y + S(12);
    const float rowH = S(42);

    // Row 1: transport + musical settings
    bool beatLab = app.beatSource < 0;
    if (Pill("##blplay", app.beatOn ? "Stop" : "Play", ImVec2(x, y + S(3)), S(84), app.beatOn, col::teal)) app.ToggleBeat();
    if (app.beatOn && !beatLab) Tip("The beat source is a sample loop - pick Beat Lab in the Beat panel to hear this");
    x += S(96);
    SliderBox(app, "##bpm", ImVec2(x, y), S(170), "Tempo", &p.bpm, 50, 200, "%.1f BPM", 90);
    x += S(186);
    float sw = p.swing * 100;
    if (SliderBox(app, "##swing", ImVec2(x, y), S(140), "Swing", &sw, 50, 75, "%.0f%%", 56, "Delays every second 16th note")) p.swing = sw / 100;
    x += S(156);
    float hu = p.humanize * 100;
    if (SliderBox(app, "##hum", ImVec2(x, y), S(140), "Humanize", &hu, 0, 100, "%.0f%%", 15, "Random timing and velocity"))
        p.humanize = hu / 100;
    x += S(158);
    ImGui::SetCursorScreenPos(ImVec2(x, y + S(4)));
    ImGui::SetNextItemWidth(S(64));
    if (ImGui::BeginCombo("##key", KeyName(p.key))) {
        for (int k = 0; k < 12; ++k)
            if (ImGui::Selectable(KeyName(k), p.key == k)) { BeginEdit(app); p.key = k; Dirty(app); }
        ImGui::EndCombo();
    }
    Tip("Key: changes bass and chords together");
    x += S(70);
    ImGui::SetCursorScreenPos(ImVec2(x, y + S(4)));
    ImGui::SetNextItemWidth(S(140));
    if (ImGui::BeginCombo("##scale", ScaleName(p.scale))) {
        for (int s = 0; s < int(Scale::Count); ++s)
            if (ImGui::Selectable(ScaleName(Scale(s)), int(p.scale) == s)) { BeginEdit(app); p.scale = Scale(s); Dirty(app); }
        ImGui::EndCombo();
    }
    // Undo / redo on the right
    float rx = b.x - pad - S(76);
    ImGui::BeginDisabled(!app.studio->CanRedo());
    if (Pill("##redo", "Redo", ImVec2(rx, y + S(3)), S(76))) app.studio->Redo();
    ImGui::EndDisabled();
    rx -= S(84);
    ImGui::BeginDisabled(!app.studio->CanUndo());
    if (Pill("##undo", "Undo", ImVec2(rx, y + S(3)), S(76))) app.studio->Undo();
    ImGui::EndDisabled();

    // Row 2: pattern slots, length, chain, clipboard
    y += rowH;
    x = a.x + pad;
    int playing = app.studio->seq.playPattern.load();
    for (int i = 0; i < kPatterns; ++i) {
        char id[16], label[4];
        std::snprintf(id, sizeof id, "##pat%d", i);
        std::snprintf(label, sizeof label, "%c", 'A' + i);
        ImVec2 pp(x + i * S(36), y + S(3));
        bool sel = p.current == i;
        if (Pill(id, label, pp, S(32), sel)) app.SelectPattern(i);
        if (ImGui::IsItemHovered())
            Tip(p.patterns[i].IsEmpty() ? "Empty pattern. Click to edit; changes land at the end of the playing pattern" : "Click to switch (lands at the end of the playing pattern)");
        if (p.patterns[i].IsEmpty() && !sel) dl->AddRectFilled(pp + ImVec2(S(12), S(22)), pp + ImVec2(S(20), S(24)), col::faint);
        if (app.beatOn && playing == i) dl->AddCircleFilled(pp + ImVec2(S(27), S(6)), S(3.5f), col::teal, 12);
        if (app.beatOn && sel && playing != i && !p.chainOn) { // queued: blink
            float a2 = 0.5f + 0.5f * std::sin(float(now) * 10);
            dl->AddRect(pp, pp + ImVec2(S(32), S(30)), WithAlpha(col::accent, a2), S(15), 0, S(1.5f));
        }
    }
    x += kPatterns * S(36) + S(10);
    static const char* lens[] = {"1 bar", "2 bars", "3 bars", "4 bars"};
    int li = std::clamp(Cur(app).length / 16 - 1, 0, 3);
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (Seg(app, "len", lens, 4, &li, S(250))) {
        Pattern& pt = Cur(app);
        int old = pt.length;
        pt.length = (li + 1) * 16;
        // Growing: repeat the existing bars into the new ones
        for (int s = old; s < pt.length; ++s) {
            int src = s % old;
            for (int d = 0; d < kDrumTracks; ++d) pt.drums[d][s] = pt.drums[d][src];
            pt.bass[s] = pt.bass[src];
            pt.keys[s] = pt.keys[src];
        }
        for (int c = old / 8; c < pt.length / 8 && c < kChordSlots; ++c) pt.chords[c] = pt.chords[c % std::max(1, old / 8)];
    }
    x += S(260);
    if (Pill("##chain", "Chain", ImVec2(x, y + S(3)), S(64), p.chainOn)) {
        BeginEdit(app);
        p.chainOn = !p.chainOn;
        if (p.chainOn && p.chainLen == 0) { p.chainLen = 1; p.chain[0] = p.current; }
        Dirty(app);
    }
    Tip("Chain: play patterns in order (e.g. A A B C). Click an entry to change it, right-click to remove");
    x += S(72);
    if (p.chainOn) {
        int cp = app.studio->seq.chainPos.load();
        float maxX = b.x - pad - S(3 * 76 + 24);
        for (int i = 0; i < p.chainLen; ++i) {
            ImVec2 cpos(x + i * S(26), y + S(6));
            if (cpos.x + S(24) > maxX) break;
            char id[16], label[4];
            std::snprintf(id, sizeof id, "##ch%d", i);
            std::snprintf(label, sizeof label, "%c", 'A' + p.chain[i]);
            ImGui::SetCursorScreenPos(cpos);
            if (PillButton(id, label, ImVec2(S(24), S(24)), app.beatOn && cp == i, col::teal)) {
                BeginEdit(app);
                p.chain[i] = (p.chain[i] + 1) % kPatterns;
                Dirty(app);
            }
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && p.chainLen > 1) {
                BeginEdit(app);
                for (int k = i; k < p.chainLen - 1; ++k) p.chain[k] = p.chain[k + 1];
                p.chainLen--;
                Dirty(app);
            }
        }
        float px = x + std::min(p.chainLen, kMaxChain) * S(26);
        if (p.chainLen < kMaxChain && px + S(24) < maxX) {
            ImGui::SetCursorScreenPos(ImVec2(px, y + S(6)));
            if (PillButton("##chadd", "+", ImVec2(S(24), S(24)), false, col::accent)) {
                BeginEdit(app);
                p.chain[p.chainLen++] = p.current;
                Dirty(app);
            }
            Tip("Add the selected pattern to the chain");
        }
    }
    rx = b.x - pad - S(76);
    if (Pill("##clear", "Clear", ImVec2(rx, y + S(3)), S(76))) { BeginEdit(app); Cur(app).Clear(); Dirty(app); }
    rx -= S(84);
    ImGui::BeginDisabled(!B.hasClipboard);
    if (Pill("##paste", "Paste", ImVec2(rx, y + S(3)), S(76))) { BeginEdit(app); Cur(app) = B.clipboard; Dirty(app); }
    ImGui::EndDisabled();
    rx -= S(84);
    if (Pill("##copy", "Copy", ImVec2(rx, y + S(3)), S(76))) { B.clipboard = Cur(app); B.hasClipboard = true; app.PushToast("Pattern copied"); }

    // Row 3: generator + files
    y += rowH;
    x = a.x + pad;
    ImGui::SetCursorScreenPos(ImVec2(x, y + S(4)));
    ImGui::SetNextItemWidth(S(120));
    static int newStyle = -1;
    if (newStyle < 0) newStyle = int(p.style);
    if (ImGui::BeginCombo("##style", StyleName(Style(newStyle)))) {
        for (int s = 0; s < int(Style::Count); ++s)
            if (ImGui::Selectable(StyleName(Style(s)), newStyle == s)) newStyle = s;
        ImGui::EndCombo();
    }
    Tip("Style for New beat and Re-roll. Its synth drums play on any track your kit doesn't cover");
    x += S(128);
    if (Pill("##new", "New beat", ImVec2(x, y + S(3)), S(100), true)) app.NewBeat(Style(newStyle));
    Tip("Generate a complete beat in this style: drums, bass, chords, sounds, tempo and key (Ctrl+Z to undo)");
    x += S(108);
    if (Pill("##reroll", "Re-roll...", ImVec2(x, y + S(3)), S(96))) ImGui::OpenPopup("reroll");
    if (ImGui::BeginPopup("reroll")) {
        struct { const char* n; GenPart part; } items[] = {{"Drums", GenPart::Drums}, {"Bass line", GenPart::Bass}, {"Chords + keys", GenPart::Keys}, {"Whole pattern", GenPart::All}};
        for (auto& it : items)
            if (ImGui::MenuItem(it.n)) {
                BeginEdit(app);
                Generate(p, p.current, Style(newStyle), it.part, B.rng, false);
                Dirty(app);
            }
        ImGui::Separator();
        if (ImGui::MenuItem("Use this style's kit and sounds")) {
            BeginEdit(app);
            float bpm = p.bpm;
            int key = p.key;
            Scale sc = p.scale;
            ApplyStyleSound(p, Style(newStyle));
            p.bpm = bpm; p.key = key; p.scale = sc;
            p.kit.clear();
            Dirty(app);
        }
        ImGui::EndPopup();
    }
    Tip("Regenerate part of the selected pattern, keeping the rest");
    x += S(104);
    auto nextEmpty = [&]() {
        for (int i = 1; i <= kPatterns; ++i) {
            int k = (p.current + i) % kPatterns;
            if (p.patterns[k].IsEmpty()) return k;
        }
        return (p.current + 1) % kPatterns;
    };
    if (Pill("##var", "Variation", ImVec2(x, y + S(3)), S(92))) {
        BeginEdit(app);
        int to = nextEmpty();
        MakeVariation(p, p.current, to, B.rng);
        p.current = to;
        Dirty(app);
    }
    Tip("Copy the pattern to the next empty slot with small changes");
    x += S(100);
    if (Pill("##fill", "Fill", ImVec2(x, y + S(3)), S(64))) {
        BeginEdit(app);
        int to = nextEmpty();
        MakeFill(p, p.current, to, B.rng);
        p.current = to;
        Dirty(app);
    }
    Tip("Copy the pattern to the next empty slot with a drum fill at the end");
    x += S(72);

    rx = b.x - pad - S(96);
    if (Pill("##export", "Export WAV", ImVec2(rx, y + S(3)), S(96), true, col::teal)) app.ExportBeat();
    Tip("Render a seamless loop of this pattern (or the chain) to WAV and add it to your samples (Ctrl+E)");
    rx -= S(84);
    if (Pill("##save", "Save", ImVec2(rx, y + S(3)), S(76))) app.SaveBeatDialog();
    Tip("Save as a .spbeat file (Ctrl+S)");
    rx -= S(84);
    if (Pill("##open", "Open", ImVec2(rx, y + S(3)), S(76))) app.OpenBeatDialog();
    Tip("Open a .spbeat file");

    // Drum kit picker in the space between
    float kw = std::min(S(240), rx - x - S(8));
    if (kw > S(90)) {
        ImGui::SetCursorScreenPos(ImVec2(x, y + S(4)));
        KitCombo(app, kw);
    }
}

// ---------------------------------------------------------------------------
// Step grid
// ---------------------------------------------------------------------------
void DrawGrid(App& app, ImVec2 a, ImVec2 b) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    Project& p = P(app);
    Pattern& pt = Cur(app);
    ImGuiIO& io = ImGui::GetIO();
    const float pad = S(14), nameW = S(176);
    const float top = a.y + S(30);
    const float rowH = std::min(S(30), (b.y - top - S(10)) / kTracks);
    const float gx0 = a.x + pad + nameW, gx1 = b.x - pad;
    const int L = pt.length;
    const float barGap = S(6);
    const int bars = L / 16;
    const float cellW = (gx1 - gx0 - barGap * (bars - 1)) / L;
    auto cellX = [&](int s) { return gx0 + s * cellW + (s / 16) * barGap; };
    const bool showPlay = app.beatOn && app.beatSource < 0 && app.studio->seq.playPattern.load() == p.current;
    const int playStep = showPlay ? app.studio->seq.playStep.load() : -1;

    // Step numbers
    for (int s = 0; s < L; s += 4) {
        char n[16];
        std::snprintf(n, sizeof n, "%d.%d", s / 16 + 1, (s % 16) / 4 + 1);
        dl->AddText(MonoFont(), S(11), ImVec2(cellX(s) + S(2), a.y + S(10)), s % 16 == 0 ? col::dim : col::faint, n);
    }
    SpacedText(dl, UiFont(), S(10.5f), ImVec2(a.x + pad, a.y + S(11)), col::dim, "PATTERN", S(1.4f));
    char pn[8];
    std::snprintf(pn, sizeof pn, "%c", 'A' + p.current);
    dl->AddText(UiFont(), S(15), ImVec2(a.x + pad + S(70), a.y + S(7)), col::accent, pn);

    if (!io.MouseDown[0]) B.paintTrack = -1;

    for (int t = 0; t < kTracks; ++t) {
        const float y = top + t * rowH;
        const bool selRow = B.sel == t;
        ImU32 tc = t == kBassTrack ? kBassCol : t == kKeysTrack ? kKeysCol : col::accent;
        if (selRow) dl->AddRectFilled(ImVec2(a.x + S(6), y), ImVec2(b.x - S(6), y + rowH - S(2)), WithAlpha(tc, 0.07f), S(6));
        // Name + mute/solo
        ImGui::PushID(t);
        float fl = app.studio->seq.flash[t].load();
        dl->AddCircleFilled(ImVec2(a.x + pad + S(5), y + rowH * 0.5f), S(3.5f), fl > 0.05f ? WithAlpha(tc, 0.3f + 0.7f * fl) : col::panel3, 12);
        ImGui::SetCursorScreenPos(ImVec2(a.x + pad + S(14), y));
        if (ImGui::InvisibleButton("name", ImVec2(nameW - S(70), rowH - S(2)))) {
            B.sel = t;
            app.studio->seq.Audition(t);
        }
        if (ImGui::IsItemHovered()) Tip("Click to edit and hear this track. Right-click for more");
        if (ImGui::BeginPopupContextItem("trackctx")) {
            if (ImGui::MenuItem("Clear this row")) {
                BeginEdit(app);
                for (int s = 0; s < kMaxSteps; ++s) {
                    if (t < kDrumTracks) pt.drums[t][s] = DrumStep();
                    else if (t == kBassTrack) pt.bass[s] = NoteStep();
                    else pt.keys[s] = ChordStep();
                }
                Dirty(app);
            }
            GenPart part = t < kDrumTracks ? GenPart::Drums : t == kBassTrack ? GenPart::Bass : GenPart::Keys;
            if (ImGui::MenuItem(t < kDrumTracks ? "Re-roll all drums" : t == kBassTrack ? "Re-roll bass line" : "Re-roll chords + keys")) {
                BeginEdit(app);
                Generate(p, p.current, p.style, part, B.rng, false);
                Dirty(app);
            }
            ImGui::EndPopup();
        }
        dl->AddText(UiFont(), S(13.5f), ImVec2(a.x + pad + S(16), y + rowH * 0.5f - S(8)), selRow ? col::text : IM_COL32(200, 204, 214, 255), TrackName(t));
        float mx = a.x + pad + nameW - S(60);
        ImGui::SetCursorScreenPos(ImVec2(mx, y + (rowH - S(22)) * 0.5f));
        if (PillButton("##m", "M", ImVec2(S(24), S(22)), p.mute[t], col::rec)) { BeginEdit(app); p.mute[t] = !p.mute[t]; Dirty(app); }
        ImGui::SetCursorScreenPos(ImVec2(mx + S(28), y + (rowH - S(22)) * 0.5f));
        if (PillButton("##s", "S", ImVec2(S(24), S(22)), p.solo[t], IM_COL32(250, 204, 21, 255))) { BeginEdit(app); p.solo[t] = !p.solo[t]; Dirty(app); }
        const bool audible = p.TrackAudible(t);

        // Cells
        for (int s = 0; s < L; ++s) {
            ImVec2 c0(cellX(s) + S(1), y + S(2)), c1(cellX(s) + cellW - S(1), y + rowH - S(3));
            bool beatShade = (s / 4) % 2 == 0;
            dl->AddRectFilled(c0, c1, beatShade ? col::panel2 : IM_COL32(23, 26, 32, 255), S(3));
            if (s == playStep) dl->AddRectFilled(c0, c1, WithAlpha(col::text, 0.08f), S(3));
        }
        ImGui::SetCursorScreenPos(ImVec2(gx0, y));
        ImGui::InvisibleButton("cells", ImVec2(gx1 - gx0, rowH - S(2)), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
        bool hovered = ImGui::IsItemHovered();
        int hs = -1;
        if (hovered || B.paintTrack == t) {
            float mxp = io.MousePos.x;
            for (int s = 0; s < L; ++s)
                if (mxp >= cellX(s) && mxp < cellX(s) + cellW + barGap) { hs = s; break; }
        }
        if (hovered && hs >= 0) dl->AddRect(ImVec2(cellX(hs) + S(1), y + S(2)), ImVec2(cellX(hs) + cellW - S(1), y + rowH - S(3)), WithAlpha(col::text, 0.35f), S(3));

        if (t < kDrumTracks) {
            for (int s = 0; s < L; ++s) {
                const DrumStep& st = pt.drums[t][s];
                if (!st.vel) continue;
                ImVec2 c0(cellX(s) + S(1), y + S(2)), c1(cellX(s) + cellW - S(1), y + rowH - S(3));
                float alpha = (0.3f + 0.7f * st.vel / 127.0f) * (audible ? 1.0f : 0.35f);
                dl->AddRectFilled(c0, c1, WithAlpha(tc, alpha), S(3));
                if (st.prob < 100) dl->AddRectFilled(ImVec2(c0.x, c1.y - S(3)), ImVec2(c0.x + (c1.x - c0.x) * st.prob / 100.0f, c1.y), col::teal, S(1));
                for (int r = 1; r < st.ratchet; ++r)
                    dl->AddCircleFilled(ImVec2(c0.x + S(4) + (r - 1) * S(5), c0.y + S(4)), S(1.6f), col::text, 6);
            }
            if (hs >= 0) {
                DrumStep& st = pt.drums[t][hs];
                if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
                    BeginEdit(app);
                    if (io.KeyShift && st.vel) {
                        st.ratchet = uint8_t(st.ratchet % 4 + 1);
                    } else {
                        B.paintTrack = t;
                        B.paintOn = st.vel == 0;
                        st = B.paintOn ? DrumStep{100, 100, 1} : DrumStep();
                        if (B.paintOn) app.studio->seq.Audition(t);
                    }
                    Dirty(app);
                } else if (B.paintTrack == t && io.MouseDown[0]) {
                    bool want = B.paintOn;
                    if ((st.vel != 0) != want) { st = want ? DrumStep{100, 100, 1} : DrumStep(); Dirty(app); }
                }
                if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && st.vel) {
                    BeginEdit(app);
                    st.vel = st.vel >= 120 ? 50 : st.vel < 80 ? 100 : 127; // normal -> accent -> ghost -> normal
                    Dirty(app);
                }
                if (hovered) Tip("Click: on/off (drag to paint)  Right-click: accent / ghost  Shift+click: roll");
            }
        } else if (t == kBassTrack) {
            for (int s = 0; s < L; ++s) {
                const NoteStep& n = pt.bass[s];
                if (!n.on) continue;
                int e = s;
                while (e + 1 < L && pt.bass[e].tie && !pt.bass[e + 1].on) ++e;
                ImVec2 c0(cellX(s) + S(1), y + S(4)), c1(cellX(e) + cellW - S(1), y + rowH - S(5));
                dl->AddRectFilled(c0, c1, WithAlpha(tc, audible ? 0.8f : 0.3f), S(3));
                if (n.slide) dl->AddTriangleFilled(ImVec2(c0.x, c1.y), ImVec2(c0.x + S(6), c1.y), ImVec2(c0.x, c1.y - S(6)), col::text);
                if (c1.x - c0.x > S(22)) {
                    std::string nm = DegreeName(p, n.degree);
                    dl->AddText(MonoFont(), S(10.5f), c0 + ImVec2(S(3), S(2)), IM_COL32(4, 40, 36, 255), nm.c_str());
                }
            }
            if (hs >= 0 && ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
                BeginEdit(app);
                B.sel = t;
                NoteStep& n = pt.bass[hs];
                if (n.on) { n = NoteStep(); }
                else { n = {true, false, false, int8_t(ChordRootAt(pt, hs)), 105}; app.studio->seq.AuditionBass(n.degree); }
                Dirty(app);
            }
            if (hovered) Tip("Click: add/remove a note on the chord root. Edit notes in the piano roll below");
        } else {
            for (int s = 0; s < L; ++s) {
                const ChordStep& c = pt.keys[s];
                if (!c.on) continue;
                int e = s;
                while (e + 1 < L && pt.keys[e].tie && !pt.keys[e + 1].on) ++e;
                ImVec2 c0(cellX(s) + S(1), y + S(4)), c1(cellX(e) + cellW - S(1), y + rowH - S(5));
                dl->AddRectFilled(c0, c1, WithAlpha(tc, audible ? 0.75f : 0.3f), S(3));
                if (c1.x - c0.x > S(30)) {
                    std::string nm = ChordName(p, pt.chords[std::clamp(s / 8, 0, kChordSlots - 1)]);
                    dl->PushClipRect(c0, c1, true);
                    dl->AddText(MonoFont(), S(10.5f), c0 + ImVec2(S(3), S(2)), IM_COL32(30, 20, 70, 255), nm.c_str());
                    dl->PopClipRect();
                }
            }
            if (hs >= 0 && ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
                BeginEdit(app);
                B.sel = t;
                ChordStep& c = pt.keys[hs];
                if (io.KeyShift) c.tie = !c.tie;
                else c = c.on ? ChordStep() : ChordStep{true, false, 90};
                Dirty(app);
            }
            if (hovered) Tip("Click: chord hit on/off  Shift+click: hold into the next step");
        }
        ImGui::PopID();
    }
    // Mixer button under the tracks
    float my = top + kTracks * rowH + S(2);
    if (my + S(26) < b.y) {
        ImGui::SetCursorScreenPos(ImVec2(a.x + pad, my));
        if (PillButton("##mixsel", "Mixer + FX", ImVec2(S(110), S(26)), B.sel == kTracks, col::accent)) B.sel = kTracks;
    }
}


// ---------------------------------------------------------------------------
// Drum kits: picker, import / edit dialog, manager
// ---------------------------------------------------------------------------
struct KitEditorState {
    bool open = false, requestOpen = false;
    bool editing = false;          // editing an installed kit (vs importing a folder)
    std::string folder;            // import source / installed kit dir
    char name[64] = "";
    std::vector<KitCandidate> cands;
    int picks[kDrumTracks];
    bool copyAll = true;
    std::string error;
    bool manageRequest = false;
    std::string confirmDelete;
} K;

std::string Ellipsize(const std::string& s, size_t n) {
    if (s.size() <= n) return s;
    return "..." + s.substr(s.size() - (n - 3));
}

void OpenKitImport(App& app, const std::string& folder) {
    K = KitEditorState();
    K.folder = folder;
    K.cands = KitManager::ScanFolder(folder);
    KitManager::AutoMap(K.cands, K.picks);
    std::string nm = BaseName(folder);
    if (nm.empty()) nm = "My kit";
    SDL_strlcpy(K.name, KitManager::SafeName(nm).c_str(), sizeof K.name);
    K.copyAll = K.cands.size() <= 300;
    if (K.cands.empty()) {
        app.PushToast("No WAV, MP3 or FLAC files found in " + BaseName(folder), true);
        return;
    }
    K.requestOpen = true;
}

void OpenKitEdit(const KitInfo& k) {
    K = KitEditorState();
    K.editing = true;
    K.folder = k.dir;
    SDL_strlcpy(K.name, k.name.c_str(), sizeof K.name);
    for (auto& f : k.files) {
        KitCandidate c;
        c.path = JoinPath(k.dir, f);
        c.rel = f;
        c.slot = KitManager::GuessSlot(f, &c.score);
        K.cands.push_back(c);
    }
    for (int s = 0; s < kDrumTracks; ++s) {
        K.picks[s] = -1;
        for (size_t i = 0; i < K.cands.size(); ++i)
            if (K.cands[i].rel == k.slots[s]) K.picks[s] = int(i);
    }
    K.requestOpen = true;
}

void PreviewFile(App& app, const std::string& path) {
    const Sample* s = app.kits.GetSample(path, app.engine.sampleRate);
    if (s) app.PreviewSound(s);
    else app.PushToast("Couldn't read " + BaseName(path), true);
}

// Small round play button; returns true when clicked
bool PlayButton(const char* id, float size) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool hit = ImGui::InvisibleButton(id, ImVec2(size, size));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 c = ImGui::IsItemHovered() ? col::accent : col::dim;
    dl->AddCircleFilled(p + ImVec2(size, size) * 0.5f, size * 0.5f, ImGui::IsItemHovered() ? WithAlpha(col::accent, 0.15f) : col::panel3, 20);
    float r = size * 0.22f;
    ImVec2 m = p + ImVec2(size * 0.53f, size * 0.5f);
    dl->AddTriangleFilled(m + ImVec2(-r * 0.8f, -r), m + ImVec2(-r * 0.8f, r), m + ImVec2(r, 0), c);
    return hit;
}

void KitCombo(App& app, float w) {
    Project& p = P(app);
    std::string label = p.kit.empty() ? std::string(StyleName(p.style)) + " synth" : p.kit;
    if (!p.kit.empty() && !app.kits.Find(p.kit)) label += " (missing)";
    ImGui::SetNextItemWidth(w);
    if (ImGui::BeginCombo("##kit", ("Kit: " + label).c_str(), ImGuiComboFlags_HeightLarge)) {
        std::string synth = std::string(StyleName(p.style)) + " synth kit";
        if (ImGui::Selectable(synth.c_str(), p.kit.empty())) app.SetKit("");
        if (!app.kits.Kits().empty()) {
            ImGui::Separator();
            for (auto& k : app.kits.Kits())
                if (ImGui::Selectable(k.name.c_str(), p.kit == k.name)) app.SetKit(k.name);
        }
        ImGui::Separator();
        if (ImGui::Selectable("Import kit from folder...")) app.ImportKitDialog();
        if (ImGui::Selectable("Manage kits...")) K.manageRequest = true;
        ImGui::EndCombo();
    }
    Tip("Drum kit for the eight drum tracks. Import any folder of one-shots: sounds are matched to tracks by name (kick, snare, hh, oh, clap...)");
}

const char* SlotHint(int s) {
    switch (s) {
        case Kick: return "kick, bd";
        case Snare: return "snare, sd";
        case Clap: return "clap, cp";
        case HatClosed: return "hh, chh, hat";
        case HatOpen: return "oh, open hat";
        case Rim: return "rim, stick";
        case Tom: return "tom";
        default: return "perc, shaker...";
    }
}

void DrawKitEditor(App& app) {
    if (K.requestOpen) {
        ImGui::OpenPopup("Kit editor");
        K.requestOpen = false;
        K.open = true;
    }
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(ImVec2(std::min(S(640), ds.x - S(40)), 0));
    ImGui::SetNextWindowPos(ds * 0.5f, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(24), S(20)));
    if (!ImGui::BeginPopupModal("Kit editor", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove)) {
        ImGui::PopStyleVar();
        K.open = false;
        return;
    }
    ImGui::PopStyleVar();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 hp = ImGui::GetCursorScreenPos();
    SpacedText(dl, UiFont(), S(13), hp, col::accent, K.editing ? "EDIT KIT" : "IMPORT KIT", S(2));
    ImGui::Dummy(ImVec2(1, S(22)));
    char found[200];
    std::snprintf(found, sizeof found, K.editing ? "%d sounds in this kit" : "Found %d sounds in %s", int(K.cands.size()),
                  Ellipsize(K.folder, 60).c_str());
    Note(found);
    Gap(6);

    const float w = ImGui::GetContentRegionAvail().x;
    ImGui::TextUnformatted("Name");
    ImGui::SameLine(S(90));
    ImGui::SetNextItemWidth(w - S(66));
    ImGui::BeginDisabled(K.editing);
    ImGui::InputText("##kitname", K.name, sizeof K.name);
    ImGui::EndDisabled();
    std::string safe = KitManager::SafeName(K.name);
    if (!K.editing && app.kits.Find(safe)) Note("A kit with this name exists - installing replaces it.");
    Gap(8);

    for (int s = 0; s < kDrumTracks; ++s) {
        ImGui::PushID(s);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(DrumName(s));
        ImGui::SameLine(S(90));
        int pick = K.picks[s];
        std::string cur = pick >= 0 ? Ellipsize(K.cands[pick].rel, 64) : std::string("Synth sound");
        ImGui::SetNextItemWidth(w - S(66) - S(36));
        if (ImGui::BeginCombo("##pick", cur.c_str(), ImGuiComboFlags_HeightLarge)) {
            if (ImGui::Selectable("Synth sound", pick < 0)) K.picks[s] = -1;
            // Likely matches first, then everything else
            for (int pass = 0; pass < 2; ++pass) {
                bool any = false;
                for (size_t i = 0; i < K.cands.size(); ++i) {
                    bool match = K.cands[i].slot == s;
                    if (match != (pass == 0)) continue;
                    if (!any) { ImGui::Separator(); any = true; }
                    ImGui::PushID(int(i));
                    if (ImGui::Selectable(Ellipsize(K.cands[i].rel, 72).c_str(), pick == int(i))) {
                        K.picks[s] = int(i);
                        PreviewFile(app, K.cands[i].path);
                    }
                    ImGui::PopID();
                }
            }
            ImGui::EndCombo();
        }
        if (pick < 0) Tip(SlotHint(s));
        ImGui::SameLine();
        if (PlayButton("##play", ImGui::GetFrameHeight()) && pick >= 0) PreviewFile(app, K.cands[pick].path);
        ImGui::PopID();
    }
    Gap(6);
    if (!K.editing) {
        int extra = 0;
        for (size_t i = 0; i < K.cands.size(); ++i) {
            bool used = false;
            for (int s = 0; s < kDrumTracks; ++s) used = used || K.picks[s] == int(i);
            extra += used ? 0 : 1;
        }
        if (extra > 0) {
            char lbl[120];
            std::snprintf(lbl, sizeof lbl, "Also copy the other %d sounds (to swap in per track later)", extra);
            ImGui::Checkbox(lbl, &K.copyAll);
        }
        Note("Sounds are copied into ScratchPad's kits folder, so the original folder can move or go away.");
    }
    if (!K.error.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, V4(col::rec));
        ImGui::TextWrapped("%s", K.error.c_str());
        ImGui::PopStyleColor();
    }
    Gap(10);
    float bw = S(120);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + w - bw * 2 - S(8));
    if (PillButton("##kcancel", "Cancel", ImVec2(bw, S(32)), false, col::accent)) {
        app.studio->seq.StopPreview();
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine(0, S(8));
    if (PillButton("##kok", K.editing ? "Save" : "Install kit", ImVec2(bw, S(32)), true, col::accent)) {
        std::string err;
        bool ok;
        if (K.editing) {
            std::string slots[kDrumTracks];
            for (int s = 0; s < kDrumTracks; ++s) slots[s] = K.picks[s] >= 0 ? K.cands[K.picks[s]].rel : "";
            ok = app.kits.SaveSlots(K.name, slots, err);
        } else {
            std::string paths[kDrumTracks];
            for (int s = 0; s < kDrumTracks; ++s) paths[s] = K.picks[s] >= 0 ? K.cands[K.picks[s]].path : "";
            std::vector<std::string> extra;
            if (K.copyAll)
                for (auto& c : K.cands) extra.push_back(c.path);
            ok = app.kits.Install(safe, paths, extra, err);
        }
        if (ok) {
            app.studio->seq.StopPreview();
            std::string name = K.editing ? std::string(K.name) : safe;
            if (P(app).kit != name) app.SetKit(name);
            else app.PushToast(K.editing ? "Kit saved" : "Kit installed: " + name);
            app.studio->MarkDirty(); // reload the sounds
            ImGui::CloseCurrentPopup();
        } else {
            K.error = err;
        }
    }
    ImGui::EndPopup();
}

void DrawKitManager(App& app) {
    if (K.manageRequest) {
        ImGui::OpenPopup("Kits");
        K.manageRequest = false;
        K.confirmDelete.clear();
    }
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(ImVec2(std::min(S(560), ds.x - S(40)), 0));
    ImGui::SetNextWindowPos(ds * 0.5f, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(24), S(20)));
    if (!ImGui::BeginPopupModal("Kits", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove)) {
        ImGui::PopStyleVar();
        return;
    }
    ImGui::PopStyleVar();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    SpacedText(dl, UiFont(), S(13), ImGui::GetCursorScreenPos(), col::accent, "DRUM KITS", S(2));
    ImGui::Dummy(ImVec2(1, S(22)));
    const float w = ImGui::GetContentRegionAvail().x;
    if (app.kits.Kits().empty()) Note("No kits yet. Import a folder of drum one-shots to make one.");
    std::string editName, delName;
    for (auto& k : app.kits.Kits()) {
        ImGui::PushID(k.name.c_str());
        ImVec2 q = ImGui::GetCursorScreenPos();
        dl->AddRectFilled(q, q + ImVec2(w, S(44)), col::panel2, S(8));
        dl->AddText(UiFont(), S(15), q + ImVec2(S(12), S(6)), col::text, k.name.c_str());
        int used = 0;
        for (auto& sl : k.slots) used += sl.empty() ? 0 : 1;
        char info[96];
        std::snprintf(info, sizeof info, "%d of 8 tracks, %d sounds%s", used, int(k.files.size()), P(app).kit == k.name ? "  -  in use" : "");
        dl->AddText(UiFont(), S(12), q + ImVec2(S(12), S(25)), col::dim, info);
        float bx = q.x + w - S(8);
        bool confirming = K.confirmDelete == k.name;
        bx -= S(confirming ? 92 : 70);
        ImGui::SetCursorScreenPos(ImVec2(bx, q.y + S(8)));
        if (PillButton("##del", confirming ? "Really?" : "Delete", ImVec2(S(confirming ? 92 : 70), S(28)), confirming, col::rec)) {
            if (confirming) delName = k.name;
            else K.confirmDelete = k.name;
        }
        bx -= S(78);
        ImGui::SetCursorScreenPos(ImVec2(bx, q.y + S(8)));
        if (PillButton("##folder", "Folder", ImVec2(S(70), S(28)), false, col::accent)) {
            std::string url = k.dir;
            for (auto& ch : url) if (ch == '\\') ch = '/';
            url = (url[0] == '/' ? "file://" : "file:///") + url;
            SDL_OpenURL(url.c_str());
        }
        bx -= S(70);
        ImGui::SetCursorScreenPos(ImVec2(bx, q.y + S(8)));
        if (PillButton("##edit", "Edit", ImVec2(S(62), S(28)), false, col::accent)) editName = k.name;
        ImGui::SetCursorScreenPos(q + ImVec2(0, S(50)));
        ImGui::PopID();
    }
    if (!delName.empty()) {
        std::string err;
        bool inUse = P(app).kit == delName;
        if (app.kits.Remove(delName, err)) {
            if (inUse) app.SetKit("");
            app.PushToast("Deleted kit " + delName);
        } else {
            app.PushToast("Couldn't delete the kit: " + err, true);
        }
        K.confirmDelete.clear();
    }
    Gap(8);
    if (PillButton("##kimport", "Import from folder...", ImVec2(S(190), S(32)), true, col::accent)) {
        app.ImportKitDialog();
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine(w - S(100) + ImGui::GetStyle().WindowPadding.x);
    if (PillButton("##kdone", "Done", ImVec2(S(100), S(32)), false, col::accent)) ImGui::CloseCurrentPopup();
    if (!editName.empty()) {
        if (const KitInfo* k = app.kits.Find(editName)) OpenKitEdit(*k);
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// What the drum editor's sound picker shows for a track
std::string SoundLabel(App& app, int t) {
    const Project& p = P(app);
    const std::string& k = p.drums[t].sample;
    std::string synth = std::string("Synth (") + StyleName(p.style) + ")";
    if (k.empty()) {
        const KitInfo* kit = p.kit.empty() ? nullptr : app.kits.Find(p.kit);
        if (kit && !kit->slots[t].empty()) return "Kit: " + StripExtension(kit->slots[t]);
        return synth;
    }
    if (k == "synth") return synth;
    if (k.rfind("kitfile:", 0) == 0) return StripExtension(k.substr(8));
    if (k.rfind("builtin:", 0) == 0) return k.substr(8);
    if (k.rfind("file:", 0) == 0) return StripExtension(BaseName(k.substr(5)));
    return StripExtension(BaseName(k));
}

// ---------------------------------------------------------------------------
// Editors
// ---------------------------------------------------------------------------
void DrumEditor(App& app, ImVec2 a, ImVec2 b) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    Project& p = P(app);
    Pattern& pt = Cur(app);
    const int t = B.sel;
    DrumParams& dp = p.drums[t];
    const float pad = S(16), sideW = S(300);

    // Side panel: sound
    ImGui::SetCursorScreenPos(a + ImVec2(pad, pad));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::BeginChild("##drumside", ImVec2(sideW, b.y - a.y - pad * 2), 0, ImGuiWindowFlags_NoBackground);
    std::string title = DrumName(t);
    for (auto& ch : title) ch = char(std::toupper((unsigned char)ch));
    SectionHeader(title.c_str());
    std::string src = SoundLabel(app, t);
    const float playW = ImGui::GetFrameHeight();
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - playW - S(6));
    if (ImGui::BeginCombo("##src", src.c_str(), ImGuiComboFlags_HeightLarge)) {
        auto pick = [&](const std::string& key) { BeginEdit(app); dp.sample = key; Dirty(app); app.studio->seq.Audition(t); };
        const KitInfo* kit = p.kit.empty() ? nullptr : app.kits.Find(p.kit);
        std::string kitLabel = kit && !kit->slots[t].empty() ? "Kit sound (" + StripExtension(kit->slots[t]) + ")"
                                                              : std::string("Kit sound (") + StyleName(p.style) + " synth)";
        if (ImGui::Selectable(kitLabel.c_str(), dp.sample.empty())) pick("");
        if (kit && !kit->slots[t].empty())
            if (ImGui::Selectable((std::string("Synth (") + StyleName(p.style) + ")").c_str(), dp.sample == "synth")) pick("synth");
        if (kit && !kit->files.empty()) {
            ImGui::SeparatorText(kit->name.c_str());
            for (auto& f : kit->files) {
                std::string key = "kitfile:" + f;
                if (ImGui::Selectable(StripExtension(f).c_str(), dp.sample == key)) pick(key);
            }
        }
        if (!app.library.empty()) {
            ImGui::SeparatorText("Sample library");
            for (auto& s : app.library) {
                std::string key = App::SampleKey(*s);
                ImGui::PushID(key.c_str());
                if (ImGui::Selectable(s->name.c_str(), dp.sample == key)) pick(key);
                ImGui::PopID();
            }
        }
        if (dp.sample.rfind("file:", 0) == 0) {
            ImGui::SeparatorText("File");
            ImGui::Selectable(BaseName(dp.sample.substr(5)).c_str(), true);
        }
        ImGui::Separator();
        if (ImGui::Selectable("Choose file...")) app.ChooseDrumFileDialog(t);
        ImGui::EndCombo();
    }
    Tip("The kit's sound for this track, another sound from the kit, a library sample, or any WAV / MP3 / FLAC file");
    ImGui::SameLine(0, S(6));
    if (PlayButton("##aud", playW)) app.studio->seq.Audition(t);
    Tip("Play this sound");
    Gap(4);
    Slider(app, "Tune", &dp.tune, -12, 12, "%+.1f st", 0);
    Slider(app, "Decay", &dp.decay, 0.25f, 3.0f, "%.2fx", 1, "Length of the sound (samples can only be made shorter)");
    Slider(app, "Tone", &dp.tone, -1, 1, "%+.2f", 0, "Darker / brighter");
    Slider(app, "Level", &dp.level, 0, 1, "%.2f", 0.8f);
    Slider(app, "Pan", &dp.pan, -1, 1, "%+.2f", 0);
    Slider(app, "Reverb", &dp.send, 0, 1, "%.2f", 0);
    ImGui::EndChild();
    ImGui::PopStyleVar();

    // Lane editor
    const float lx0 = a.x + pad * 2 + sideW, lx1 = b.x - pad;
    ImGui::SetCursorScreenPos(ImVec2(lx0, a.y + pad));
    static const char* lanes[] = {"Velocity", "Chance", "Roll"};
    Segmented("lane", lanes, 3, &B.lane, S(300));
    Note("");
    const float ly0 = a.y + pad + S(44), ly1 = b.y - pad;
    if (ly1 - ly0 < S(30)) return;
    const int L = pt.length;
    const float cw = (lx1 - lx0) / L;
    dl->AddRectFilled(ImVec2(lx0, ly0), ImVec2(lx1, ly1), IM_COL32(15, 17, 21, 255), S(6));
    for (int s = 0; s < L; ++s) {
        const DrumStep& st = pt.drums[t][s];
        float x0 = lx0 + s * cw + S(1.5f), x1 = lx0 + (s + 1) * cw - S(1.5f);
        if (s % 4 == 0) dl->AddLine(ImVec2(lx0 + s * cw, ly0), ImVec2(lx0 + s * cw, ly1), WithAlpha(col::text, s % 16 == 0 ? 0.1f : 0.04f));
        if (!st.vel) continue;
        float v = B.lane == 0 ? st.vel / 127.0f : B.lane == 1 ? st.prob / 100.0f : (st.ratchet - 1) / 3.0f;
        float h = std::max(S(3), (ly1 - ly0 - S(8)) * (B.lane == 2 ? 0.15f + 0.85f * v : v));
        ImU32 c = B.lane == 1 ? col::teal : col::accent;
        dl->AddRectFilled(ImVec2(x0, ly1 - S(4) - h), ImVec2(x1, ly1 - S(4)), WithAlpha(c, 0.85f), S(2));
        if (B.lane == 2 && cw > S(14)) {
            char r[4];
            std::snprintf(r, sizeof r, "%d", st.ratchet);
            dl->AddText(MonoFont(), S(11), ImVec2(x0 + S(2), ly1 - S(18) - h), col::text, r);
        }
    }
    ImGui::SetCursorScreenPos(ImVec2(lx0, ly0));
    ImGui::InvisibleButton("##lane", ImVec2(lx1 - lx0, ly1 - ly0));
    if (ImGui::IsItemActivated()) BeginEdit(app);
    if (ImGui::IsItemActive()) {
        ImVec2 m = ImGui::GetIO().MousePos;
        int s = std::clamp(int((m.x - lx0) / cw), 0, L - 1);
        float v = std::clamp((ly1 - S(4) - m.y) / (ly1 - ly0 - S(8)), 0.0f, 1.0f);
        DrumStep& st = pt.drums[t][s];
        if (st.vel) {
            if (B.lane == 0) st.vel = uint8_t(std::clamp(int(v * 127 + 0.5f), 1, 127));
            else if (B.lane == 1) st.prob = uint8_t(std::clamp(int(v * 100 + 0.5f), 0, 100));
            else st.ratchet = uint8_t(std::clamp(1 + int(v * 3.99f), 1, 4));
            Dirty(app);
        }
    }
    if (ImGui::IsItemHovered()) Tip("Drag across the bars to draw values for the steps that are on");
}

void BassEditor(App& app, ImVec2 a, ImVec2 b) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    Project& p = P(app);
    Pattern& pt = Cur(app);
    BassParams& bp = p.bass;
    const float pad = S(16), sideW = S(300);
    ImGuiIO& io = ImGui::GetIO();

    ImGui::SetCursorScreenPos(a + ImVec2(pad, pad));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::BeginChild("##bassside", ImVec2(sideW, b.y - a.y - pad * 2), 0, ImGuiWindowFlags_NoBackground);
    SectionHeader("BASS");
    static const char* sounds[] = {"Sub", "Saw", "Square", "808"};
    int so = int(bp.sound);
    if (Seg(app, "bsnd", sounds, 4, &so)) bp.sound = BassSound(so);
    Gap(2);
    bool filt = bp.sound == BassSound::Saw || bp.sound == BassSound::Square;
    ImGui::BeginDisabled(!filt);
    Slider(app, "Cutoff", &bp.cutoff, 0, 1, "%.2f", 0.35f);
    Slider(app, "Resonance", &bp.reso, 0, 1, "%.2f", 0.25f);
    Slider(app, "Envelope", &bp.envAmt, 0, 1, "%.2f", 0.4f, "How much the filter opens on each note");
    ImGui::EndDisabled();
    Slider(app, "Decay", &bp.decay, 0, 1, "%.2f", 0.35f);
    Slider(app, "Glide", &bp.glide, 0.005f, 0.3f, "%.3f s", 0.06f, "Slide time for notes marked with slide (right-click a note)");
    Slider(app, "Drive", &bp.drive, 0, 1, "%.2f", 0.15f);
    Slider(app, "Level", &bp.level, 0, 1, "%.2f", 0.55f);
    static const char* octs[] = {"Oct -1", "0", "+1"};
    int oi = bp.octave + 1;
    if (Seg(app, "boct", octs, 3, &oi)) bp.octave = oi - 1;
    ImGui::EndChild();
    ImGui::PopStyleVar();

    // Piano roll: rows are scale degrees
    const int lo = -3, hi = 10, rows = hi - lo + 1;
    const float keyW = S(44);
    const float rx0 = a.x + pad * 2 + sideW, rx1 = b.x - pad;
    const float ry0 = a.y + pad, ry1 = b.y - pad;
    const int L = pt.length;
    const float gx0 = rx0 + keyW;
    const float cw = (rx1 - gx0) / L, rh = (ry1 - ry0) / rows;
    if (rh < S(6)) return;
    for (int r = 0; r < rows; ++r) {
        int deg = hi - r;
        float y = ry0 + r * rh;
        bool root = ((deg % 7) + 7) % 7 == 0;
        dl->AddRectFilled(ImVec2(rx0, y), ImVec2(rx1, y + rh - S(1)), root ? IM_COL32(26, 30, 37, 255) : IM_COL32(18, 20, 25, 255));
        std::string nm = DegreeName(p, deg);
        dl->AddText(MonoFont(), std::min(S(11), rh - S(2)), ImVec2(rx0 + S(4), y + (rh - S(11)) * 0.5f), root ? col::text : col::dim, nm.c_str());
    }
    // Chord-root guide per step
    for (int s = 0; s < L; ++s) {
        int cr = ChordRootAt(pt, s);
        for (int deg : {cr, cr + 7, cr - 7})
            if (deg >= lo && deg <= hi) {
                float y = ry0 + (hi - deg) * rh;
                dl->AddRectFilled(ImVec2(gx0 + s * cw, y), ImVec2(gx0 + (s + 1) * cw, y + rh - S(1)), WithAlpha(kBassCol, 0.07f));
            }
        if (s % 4 == 0) dl->AddLine(ImVec2(gx0 + s * cw, ry0), ImVec2(gx0 + s * cw, ry1), WithAlpha(col::text, s % 16 == 0 ? 0.12f : 0.05f));
    }
    // Notes
    for (int s = 0; s < L; ++s) {
        const NoteStep& n = pt.bass[s];
        if (!n.on || n.degree < lo || n.degree > hi) continue;
        int e = s;
        while (e + 1 < L && pt.bass[e].tie && !pt.bass[e + 1].on) ++e;
        float y = ry0 + (hi - n.degree) * rh;
        ImVec2 c0(gx0 + s * cw + S(1), y + S(1)), c1(gx0 + (e + 1) * cw - S(1), y + rh - S(2));
        dl->AddRectFilled(c0, c1, WithAlpha(kBassCol, 0.4f + 0.6f * n.vel / 127.0f), S(3));
        if (n.slide) dl->AddTriangleFilled(ImVec2(c0.x, c1.y), ImVec2(c0.x + S(7), c1.y), ImVec2(c0.x, c0.y), col::text);
    }
    int playStep = (app.beatOn && app.beatSource < 0 && app.studio->seq.playPattern.load() == p.current) ? app.studio->seq.playStep.load() : -1;
    if (playStep >= 0) dl->AddRectFilled(ImVec2(gx0 + playStep * cw, ry0), ImVec2(gx0 + (playStep + 1) * cw, ry1), WithAlpha(col::text, 0.06f));

    ImGui::SetCursorScreenPos(ImVec2(gx0, ry0));
    ImGui::InvisibleButton("##roll", ImVec2(rx1 - gx0, ry1 - ry0), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    ImVec2 m = io.MousePos;
    int s = std::clamp(int((m.x - gx0) / cw), 0, L - 1);
    int deg = std::clamp(hi - int((m.y - ry0) / rh), lo, hi);
    // Which note (if any) covers step s?
    auto noteStart = [&](int step) {
        for (int k = step; k >= 0; --k) {
            if (pt.bass[k].on) {
                int e = k;
                while (e + 1 < L && pt.bass[e].tie && !pt.bass[e + 1].on) ++e;
                return e >= step ? k : -1;
            }
            if (k < step && !pt.bass[k].tie) return -1;
        }
        return -1;
    };
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
        BeginEdit(app);
        int ns = noteStart(s);
        if (ns >= 0 && pt.bass[ns].degree == deg) { // remove the note
            int e = ns;
            while (e + 1 < L && pt.bass[e].tie && !pt.bass[e + 1].on) ++e;
            for (int k = ns; k <= e; ++k) pt.bass[k] = NoteStep();
            if (ns > 0) pt.bass[ns - 1].tie = false;
            B.rollStart = -1;
        } else {
            if (ns >= 0 && ns < s) pt.bass[s - 1].tie = false; // cut the previous note here
            pt.bass[s] = {true, false, false, int8_t(deg), 105};
            B.rollStart = s;
            B.rollDegree = deg;
            app.studio->seq.AuditionBass(deg);
        }
        Dirty(app);
    }
    if (B.rollStart >= 0 && ImGui::IsItemActive() && io.MouseDown[0]) { // drag right to lengthen
        int limit = L - 1;
        for (int k = B.rollStart + 1; k < L; ++k)
            if (pt.bass[k].on) { limit = k - 1; break; }
        int end = std::clamp(s, B.rollStart, limit);
        for (int k = B.rollStart; k <= limit; ++k) {
            if (k == B.rollStart) pt.bass[k].tie = end > k;
            else if (k <= end) pt.bass[k] = {false, k < end, false, int8_t(B.rollDegree), 105};
            else pt.bass[k] = NoteStep();
        }
        Dirty(app);
    }
    if (!io.MouseDown[0]) B.rollStart = -1;
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
        int ns = noteStart(s);
        if (ns >= 0) { BeginEdit(app); pt.bass[ns].slide = !pt.bass[ns].slide; Dirty(app); }
    }
    if (ImGui::IsItemHovered()) Tip("Click to add a note (drag right to hold it), click a note to delete it, right-click: slide. Shaded rows = chord root");
}

void KeysEditor(App& app, ImVec2 a, ImVec2 b) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    Project& p = P(app);
    Pattern& pt = Cur(app);
    KeysParams& kp = p.keys;
    const float pad = S(16), sideW = S(300);
    ImGui::SetCursorScreenPos(a + ImVec2(pad, pad));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::BeginChild("##keysside", ImVec2(sideW, b.y - a.y - pad * 2), 0, ImGuiWindowFlags_NoBackground);
    SectionHeader("KEYS");
    static const char* sounds[] = {"E. piano", "Pad", "Organ"};
    int so = int(kp.sound);
    if (Seg(app, "ksnd", sounds, 3, &so)) kp.sound = KeysSound(so);
    Gap(2);
    Slider(app, "Tone", &kp.tone, 0, 1, "%.2f", 0.5f);
    Slider(app, "Release", &kp.release, 0, 1, "%.2f", 0.5f);
    Slider(app, "Level", &kp.level, 0, 1, "%.2f", 0.45f);
    Slider(app, "Reverb", &kp.send, 0, 1, "%.2f", 0.3f);
    static const char* octs[] = {"Oct -1", "0", "+1"};
    int oi = kp.octave + 1;
    if (Seg(app, "koct", octs, 3, &oi)) kp.octave = oi - 1;
    ImGui::EndChild();
    ImGui::PopStyleVar();

    // Chord slots (one per half bar)
    const float x0 = a.x + pad * 2 + sideW, x1 = b.x - pad;
    const int L = pt.length, slots = std::min(kChordSlots, L / 8);
    const float sw = (x1 - x0) / slots;
    float y = a.y + pad;
    SpacedText(dl, UiFont(), S(10.5f), ImVec2(x0, y), col::dim, "CHORDS (EACH HALF BAR)", S(1.4f));
    y += S(20);
    for (int c = 0; c < slots; ++c) {
        ImGui::PushID(c);
        std::string nm = ChordName(p, pt.chords[c]);
        ImGui::SetCursorScreenPos(ImVec2(x0 + c * sw + S(2), y));
        if (PillButton("##slot", nm.c_str(), ImVec2(sw - S(4), S(34)), pt.chords[c].degree > 0, kKeysCol)) ImGui::OpenPopup("chord");
        if (ImGui::BeginPopup("chord")) {
            static const char* roman[] = {"I", "II", "III", "IV", "V", "VI", "VII"};
            for (int d = 1; d <= 7; ++d) {
                ChordSlot cs{int8_t(d), pt.chords[c].ext};
                std::string label = std::string(roman[d - 1]) + "   " + ChordName(p, cs);
                if (ImGui::Selectable(label.c_str(), pt.chords[c].degree == d)) {
                    BeginEdit(app);
                    pt.chords[c].degree = int8_t(d);
                    Dirty(app);
                    app.studio->seq.Audition(kKeysTrack);
                }
            }
            if (ImGui::Selectable("No chord", pt.chords[c].degree == 0)) { BeginEdit(app); pt.chords[c].degree = 0; Dirty(app); }
            ImGui::Separator();
            static const char* exts[] = {"Triad", "7th", "9th"};
            for (int e = 0; e < 3; ++e)
                if (ImGui::Selectable(exts[e], pt.chords[c].ext == e, ImGuiSelectableFlags_NoAutoClosePopups)) {
                    BeginEdit(app);
                    pt.chords[c].ext = uint8_t(e);
                    Dirty(app);
                }
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    y += S(46);
    // Rhythm lane: click to hit, drag to hold
    SpacedText(dl, UiFont(), S(10.5f), ImVec2(x0, y), col::dim, "RHYTHM (CLICK = HIT, DRAG = HOLD)", S(1.4f));
    y += S(20);
    const float ly1 = std::min(b.y - pad, y + S(60));
    if (ly1 - y < S(16)) return;
    const float cw = (x1 - x0) / L;
    dl->AddRectFilled(ImVec2(x0, y), ImVec2(x1, ly1), IM_COL32(15, 17, 21, 255), S(6));
    for (int s = 0; s < L; ++s) {
        if (s % 4 == 0) dl->AddLine(ImVec2(x0 + s * cw, y), ImVec2(x0 + s * cw, ly1), WithAlpha(col::text, s % 16 == 0 ? 0.12f : 0.05f));
        if (!pt.keys[s].on) continue;
        int e = s;
        while (e + 1 < L && pt.keys[e].tie && !pt.keys[e + 1].on) ++e;
        dl->AddRectFilled(ImVec2(x0 + s * cw + S(1), y + S(4)), ImVec2(x0 + (e + 1) * cw - S(1), ly1 - S(4)), WithAlpha(kKeysCol, 0.8f), S(3));
    }
    static int dragStart = -1;
    ImGui::SetCursorScreenPos(ImVec2(x0, y));
    ImGui::InvisibleButton("##krhythm", ImVec2(x1 - x0, ly1 - y));
    ImGuiIO& io = ImGui::GetIO();
    int s = std::clamp(int((io.MousePos.x - x0) / cw), 0, L - 1);
    if (ImGui::IsItemClicked()) {
        BeginEdit(app);
        if (pt.keys[s].on) { // remove this hit and its hold
            int e = s;
            while (e + 1 < L && pt.keys[e].tie && !pt.keys[e + 1].on) ++e;
            for (int k = s; k <= e; ++k) pt.keys[k] = ChordStep();
            dragStart = -1;
        } else {
            if (s > 0) pt.keys[s - 1].tie = false;
            pt.keys[s] = {true, false, 90};
            dragStart = s;
        }
        Dirty(app);
    }
    if (dragStart >= 0 && ImGui::IsItemActive()) {
        int end = std::max(dragStart, s);
        for (int k = dragStart + 1; k <= end; ++k) if (pt.keys[k].on) { end = k - 1; break; }
        for (int k = dragStart; k <= end; ++k) {
            if (k > dragStart) pt.keys[k] = {false, false, 90};
            pt.keys[k].tie = k < end;
        }
        Dirty(app);
    }
    if (!io.MouseDown[0]) dragStart = -1;
}

void MixEditor(App& app, ImVec2 a, ImVec2 b) {
    Project& p = P(app);
    const float pad = S(16);
    const float colW = (b.x - a.x - pad * 4) / 3;
    for (int column = 0; column < 3; ++column) {
        ImGui::SetCursorScreenPos(ImVec2(a.x + pad + column * (colW + pad), a.y + pad));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        char id[16];
        std::snprintf(id, sizeof id, "##mixcol%d", column);
        ImGui::BeginChild(id, ImVec2(colW, b.y - a.y - pad * 2), 0, ImGuiWindowFlags_NoBackground);
        if (column < 2) {
            SectionHeader(column == 0 ? "DRUMS" : "DRUMS + MUSIC");
            int t0 = column == 0 ? 0 : 5, t1 = column == 0 ? 5 : kTracks;
            for (int t = t0; t < t1; ++t) Slider(app, TrackName(t), &p.trackVol[t], 0, 1, "%.2f", 0.8f);
        } else {
            SectionHeader("BEAT BUS");
            Slider(app, "Filter", &p.filter, -1, 1, "%+.2f", 0, "Left: low-pass (muffled), right: high-pass (thin). Double-click to reset");
            Slider(app, "Drive", &p.drive, 0, 1, "%.2f", 0.15f, "Tape-style saturation");
            Slider(app, "Glue", &p.glue, 0, 1, "%.2f", 0.3f, "Bus compression");
            Slider(app, "Reverb size", &p.reverbSize, 0, 1, "%.2f", 0.45f);
            Slider(app, "Vinyl crackle", &p.crackle, 0, 1, "%.2f", 0);
            Slider(app, "Beat master", &p.master, 0, 1.2f, "%.2f", 0.8f);
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
    }
}

} // namespace

void BeatLabShowKitDialog(App& app, const char* importFolder) {
    if (importFolder) OpenKitImport(app, importFolder);
    else K.manageRequest = true;
}

void BeatLabSelectTrack(int t) { B.sel = std::clamp(t, 0, kTracks); }

void BeatLabKeys(App& app) {
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) return;
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z, false)) { io.KeyShift ? app.studio->Redo() : app.studio->Undo(); }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Y, false)) app.studio->Redo();
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false)) {
        if (app.beatPath.empty()) app.SaveBeatDialog();
        else app.SaveBeat(app.beatPath);
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_E, false)) app.ExportBeat();
    if (!io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Space, false)) app.ToggleBeat();
    for (int i = 0; i < kPatterns; ++i)
        if (!io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey(ImGuiKey_1 + i), false)) app.SelectPattern(i);
}

void DrawBeatLab(App& app, ImVec2 a, ImVec2 b, double now) {
    B.editedThisFrame = false;
    B.frameStart = app.studio->proj;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float gap = S(12);
    const float headerH = S(12 + 42 * 3);
    ImVec2 h0 = a, h1(b.x, a.y + headerH);
    Card(dl, h0, h1);
    DrawHeader(app, h0, h1, now);

    float rest = b.y - h1.y - gap;
    float gridH = std::min(rest * 0.52f, S(30 + 30 * kTracks + 40));
    ImVec2 g0(a.x, h1.y + gap), g1(b.x, h1.y + gap + gridH);
    Card(dl, g0, g1);
    DrawGrid(app, g0, g1);

    ImVec2 e0(a.x, g1.y + gap), e1 = b;
    if (e1.y - e0.y > S(60)) {
        Card(dl, e0, e1);
        if (B.sel < kDrumTracks) DrumEditor(app, e0, e1);
        else if (B.sel == kBassTrack) BassEditor(app, e0, e1);
        else if (B.sel == kKeysTrack) KeysEditor(app, e0, e1);
        else MixEditor(app, e0, e1);
    }

    std::string folder;
    if (app.TakeKitImport(folder)) OpenKitImport(app, folder);
    DrawKitEditor(app);
    DrawKitManager(app);
}
