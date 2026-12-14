// Style-aware pattern generator: drums, chord progressions, keys rhythms and bass lines.
#include <algorithm>
#include <cmath>

#include "beat.h"

namespace beat {
namespace {

struct Rng {
    std::mt19937& r;
    float U() { return std::uniform_real_distribution<float>(0, 1)(r); }
    bool P(float p) { return U() < p; }
    int I(int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(r); } // inclusive
    template <class T, size_t N> const T& Pick(const T (&a)[N]) { return a[I(0, int(N) - 1)]; }
};

void Hit(Pattern& pt, int drum, int step, int vel, int prob = 100, int ratchet = 1) {
    if (step < 0 || step >= pt.length) return;
    pt.drums[drum][step] = {uint8_t(std::clamp(vel, 1, 127)), uint8_t(prob), uint8_t(ratchet)};
}
bool Has(const Pattern& pt, int drum, int step) { return step >= 0 && step < pt.length && pt.drums[drum][step].vel; }

// ---------------------------------------------------------------------------
// Drums
// ---------------------------------------------------------------------------
void GenDrums(Pattern& pt, Style st, Rng& g) {
    for (int d = 0; d < kDrumTracks; ++d)
        for (int s = 0; s < kMaxSteps; ++s) pt.drums[d][s] = DrumStep();
    const int bars = pt.length / 16;
    static const int bbKicks[][4] = {{0, 7, 10, -1}, {0, 3, 10, -1}, {0, 6, 10, 11}, {0, 7, 9, -1}, {0, 10, 13, -1}, {0, 2, 7, 10}};
    static const int funkKicks[][5] = {{0, 3, 8, 10, -1}, {0, 6, 10, 13, -1}, {0, 2, 7, 10, 11}, {0, 3, 6, 10, 14}};
    static const int trapExtra[] = {3, 6, 7, 10, 11, 14};
    int mainKick = g.I(0, 5), altKick = g.I(0, 5), funkMain = g.I(0, 3);
    for (int b = 0; b < bars; ++b) {
        const int o = b * 16;
        const bool last = b == bars - 1;
        switch (st) {
            case Style::BoomBap: {
                const int* k = bbKicks[(last && bars > 1 && g.P(0.6f)) ? altKick : mainKick];
                for (int i = 0; i < 4 && k[i] >= 0; ++i) Hit(pt, Kick, o + k[i], k[i] == 0 ? 122 : g.I(98, 115));
                Hit(pt, Snare, o + 4, 118);
                Hit(pt, Snare, o + 12, 120);
                if (g.P(0.45f)) Hit(pt, Snare, o + (g.P(0.5f) ? 7 : 15), g.I(38, 55));
                for (int s = 0; s < 16; s += 2) Hit(pt, HatClosed, o + s, s % 4 == 0 ? g.I(92, 104) : g.I(62, 78));
                if (g.P(0.35f)) Hit(pt, HatClosed, o + (g.P(0.5f) ? 13 : 15), g.I(40, 55));
                if (last && g.P(0.6f)) { pt.drums[HatClosed][o + 14] = DrumStep(); Hit(pt, HatOpen, o + 14, 90); }
                if (g.P(0.25f)) Hit(pt, Rim, o + 11, 70, 70);
                break;
            }
            case Style::LoFi: {
                Hit(pt, Kick, o + 0, 110);
                Hit(pt, Kick, o + (g.P(0.5f) ? 10 : 9), g.I(90, 104));
                if (g.P(0.4f)) Hit(pt, Kick, o + 7, g.I(70, 85));
                bool rim = g.P(0.35f);
                Hit(pt, rim ? Rim : Snare, o + 4, 98);
                Hit(pt, rim ? Rim : Snare, o + 12, 100);
                for (int s = 0; s < 16; s += 2) Hit(pt, HatClosed, o + s, g.I(55, 80), g.P(0.15f) ? 75 : 100);
                if (g.P(0.6f))
                    for (int s = 1; s < 16; s += 2) Hit(pt, Perc, o + s, g.I(28, 45), 75);
                if (last && g.P(0.3f)) Hit(pt, Tom, o + 14, 70);
                break;
            }
            case Style::Trap: {
                Hit(pt, Kick, o + 0, 124);
                int extras = g.I(2, 3);
                for (int i = 0; i < extras; ++i) Hit(pt, Kick, o + g.Pick(trapExtra), g.I(100, 120));
                Hit(pt, Clap, o + 8, 120);
                Hit(pt, Snare, o + 8, 78);
                bool sixteenths = g.P(0.6f);
                for (int s = 0; s < 16; s += sixteenths ? 1 : 2) Hit(pt, HatClosed, o + s, s % 4 == 0 ? 100 : g.I(60, 85));
                int rolls = g.I(1, 3);
                for (int i = 0; i < rolls; ++i) {
                    int s = o + g.I(1, 7) * 2 - (g.P(0.5f) ? 1 : 0);
                    if (s >= 0 && s < pt.length) Hit(pt, HatClosed, s, g.I(70, 95), 100, g.I(2, 4));
                }
                if (g.P(0.5f)) Hit(pt, HatOpen, o + (g.P(0.5f) ? 6 : 14), 80);
                if (last && g.P(0.5f)) Hit(pt, Perc, o + 15, 85);
                break;
            }
            case Style::Funk: {
                const int* k = funkKicks[last && g.P(0.5f) ? g.I(0, 3) : funkMain];
                for (int i = 0; i < 5 && k[i] >= 0; ++i) Hit(pt, Kick, o + k[i], k[i] == 0 ? 124 : g.I(100, 118));
                Hit(pt, Snare, o + 4, 122);
                Hit(pt, Snare, o + 12, 124);
                for (int s : {7, 9, 15})
                    if (g.P(0.45f)) Hit(pt, Snare, o + s, g.I(32, 50));
                for (int s = 0; s < 16; ++s) Hit(pt, HatClosed, o + s, s % 2 == 0 ? g.I(90, 105) : g.I(48, 66));
                int oh = g.P(0.5f) ? 6 : 14;
                pt.drums[HatClosed][o + oh] = DrumStep();
                Hit(pt, HatOpen, o + oh, 92);
                for (int s : {3, 11, 14})
                    if (g.P(0.5f)) Hit(pt, Perc, o + s, g.I(60, 85));
                break;
            }
            case Style::Electro: {
                for (int s = 0; s < 16; s += 4) Hit(pt, Kick, o + s, 122);
                Hit(pt, Clap, o + 4, 115);
                Hit(pt, Clap, o + 12, 118);
                for (int s = 0; s < 16; ++s)
                    if (s % 4 != 2) Hit(pt, HatClosed, o + s, s % 2 ? g.I(45, 60) : g.I(60, 75));
                for (int s = 2; s < 16; s += 4) Hit(pt, HatOpen, o + s, 92);
                if (g.P(0.6f)) { Hit(pt, Perc, o + 3, 70); Hit(pt, Perc, o + 11, 75); }
                if (g.P(0.35f)) Hit(pt, Rim, o + 15, 70, 80);
                break;
            }
            default: break;
        }
    }
}

// ---------------------------------------------------------------------------
// Chords + keys rhythm
// ---------------------------------------------------------------------------
void GenChords(Pattern& pt, Style st, Rng& g) {
    static const int boombap[][4] = {{1, 6, 4, 5}, {1, 1, 6, 6}, {1, 4, 1, 5}, {1, 6, 3, 7}, {2, 5, 1, 1}};
    static const int lofi[][4] = {{2, 5, 1, 6}, {1, 6, 4, 5}, {4, 3, 2, 1}, {1, 7, 6, 5}, {4, 5, 3, 6}};
    static const int trap[][4] = {{1, 6, 7, 1}, {1, 1, 6, 6}, {1, 4, 6, 5}, {1, 6, 1, 7}};
    static const int funk[][4] = {{1, 1, 4, 4}, {1, 4, 1, 4}, {2, 5, 2, 5}, {1, 7, 4, 1}};
    static const int electro[][4] = {{1, 6, 3, 7}, {1, 4, 6, 5}, {6, 4, 1, 5}, {1, 1, 6, 7}};
    const int* prog;
    int perBar; // chords per bar: 1 or 2
    int ext;
    switch (st) {
        case Style::LoFi: prog = g.Pick(lofi); perBar = g.P(0.6f) ? 1 : 2; ext = g.P(0.6f) ? 2 : 1; break;
        case Style::Trap: prog = g.Pick(trap); perBar = 1; ext = 0; break;
        case Style::Funk: prog = g.Pick(funk); perBar = g.P(0.5f) ? 1 : 2; ext = g.P(0.5f) ? 2 : 1; break;
        case Style::Electro: prog = g.Pick(electro); perBar = 1; ext = g.P(0.5f) ? 1 : 0; break;
        default: prog = g.Pick(boombap); perBar = g.P(0.7f) ? 1 : 2; ext = 1; break;
    }
    const int bars = pt.length / 16;
    // Short loops only reach the start of the progression; make sure the harmony still moves.
    int seq[4] = {prog[0], prog[1], prog[2], prog[3]};
    int used = perBar == 2 ? bars * 2 : bars;
    if (used <= 2 && seq[1] == seq[0]) seq[1] = seq[2] != seq[0] ? seq[2] : seq[3];
    for (int slot = 0; slot < kChordSlots; ++slot) {
        int idx = perBar == 2 ? slot : (bars == 1 ? slot : slot / 2);
        pt.chords[slot] = {int8_t(seq[idx % 4]), uint8_t(ext)};
    }
}

void Hold(Pattern& pt, int from, int to, int vel) { // keys chord held from..to-1
    if (from >= pt.length) return;
    to = std::min(to, pt.length);
    for (int s = from; s < to; ++s) pt.keys[s] = {s == from, s < to - 1, uint8_t(vel)};
    pt.keys[from].on = true;
}

void GenKeys(Pattern& pt, Style st, Rng& g) {
    for (auto& k : pt.keys) k = ChordStep();
    const int bars = pt.length / 16;
    for (int b = 0; b < bars; ++b) {
        const int o = b * 16;
        switch (st) {
            case Style::Funk:
            case Style::Electro: {
                static const int funkStabs[][4] = {{2, 6, 10, 13}, {3, 6, 11, 14}, {2, 7, 10, 15}};
                static const int electroStabs[4] = {2, 6, 10, 14};
                const int* stabs = st == Style::Electro ? electroStabs : g.Pick(funkStabs);
                for (int i = 0; i < 4; ++i) pt.keys[o + stabs[i]] = {true, st == Style::Electro && g.P(0.2f), uint8_t(g.I(80, 100))};
                break;
            }
            case Style::LoFi:
                Hold(pt, o, o + 8, 80);
                if (g.P(0.4f)) Hold(pt, o + 6, o + 8, 70);
                Hold(pt, o + 8, o + 16, 78);
                break;
            case Style::Trap:
                Hold(pt, o, o + 16, 80);
                break;
            default: // boom bap
                Hold(pt, o, o + (g.P(0.7f) ? 8 : 16), 88);
                if (g.P(0.6f)) Hold(pt, o + 8, o + 16, 80);
                else if (g.P(0.5f)) pt.keys[o + 14] = {true, false, 70};
                break;
        }
    }
}

// ---------------------------------------------------------------------------
// Bass
// ---------------------------------------------------------------------------
int ChordRoot(const Pattern& pt, int step) {
    int slot = std::clamp(step / 8, 0, kChordSlots - 1);
    int d = pt.chords[slot].degree;
    return d >= 1 ? d - 1 : 0;
}

void Note(Pattern& pt, int step, int degree, int len, int vel, bool slide = false) {
    if (step >= pt.length) return;
    len = std::max(1, std::min(len, pt.length - step));
    for (int s = step; s < step + len; ++s) pt.bass[s] = NoteStep();
    pt.bass[step] = {true, len > 1, slide, int8_t(degree), uint8_t(vel)};
    for (int s = step + 1; s < step + len; ++s) pt.bass[s] = {false, s < step + len - 1, false, int8_t(degree), uint8_t(vel)};
}

void GenBass(Pattern& pt, Style st, Rng& g) {
    for (auto& n : pt.bass) n = NoteStep();
    const int L = pt.length;
    std::vector<int> kicks;
    for (int s = 0; s < L; ++s)
        if (pt.drums[Kick][s].vel) kicks.push_back(s);
    auto nextKick = [&](int s) {
        for (int k : kicks) if (k > s) return k;
        return L;
    };
    switch (st) {
        case Style::Trap: // 808s on the kicks, held, with occasional octave slides
            for (int s : kicks) {
                int len = std::min(nextKick(s) - s, 8);
                bool up = g.P(0.2f);
                Note(pt, s, ChordRoot(pt, s) + (up ? 7 : 0), len, 110, up || g.P(0.15f));
            }
            break;
        case Style::LoFi:
            for (int b = 0; b < L / 16; ++b) {
                int o = b * 16;
                Note(pt, o, ChordRoot(pt, o), 6, 100);
                Note(pt, o + 8, ChordRoot(pt, o + 8), g.P(0.5f) ? 6 : 4, 95);
                if (g.P(0.5f)) {
                    int nextRoot = ChordRoot(pt, (o + 16) % L);
                    Note(pt, o + 14, nextRoot + (g.P(0.5f) ? 1 : -1), 2, 80, true);
                }
            }
            break;
        case Style::Funk:
            for (int b = 0; b < L / 16; ++b) {
                int o = b * 16;
                static const int pos[] = {0, 3, 6, 8, 10, 13, 14};
                static const int deg[] = {0, 7, 0, 4, 0, 6, 7};
                for (int i = 0; i < 7; ++i)
                    if (i == 0 || g.P(0.7f)) Note(pt, o + pos[i], ChordRoot(pt, o + pos[i]) + deg[i], i == 0 ? 2 : 1, i == 0 ? 115 : g.I(85, 105));
            }
            break;
        case Style::Electro:
            for (int s = 2; s < L; s += 4) Note(pt, s, ChordRoot(pt, s), 2, 105);
            if (g.P(0.5f))
                for (int s = 0; s < L; s += 8) Note(pt, s, ChordRoot(pt, s) - 7, 1, 90);
            break;
        default: // boom bap: follow the kick
            for (size_t i = 0; i < kicks.size(); ++i) {
                int s = kicks[i];
                int len = std::max(1, std::min(nextKick(s) - s, s % 16 == 0 ? 6 : 3));
                int deg = ChordRoot(pt, s) + (s % 16 != 0 && g.P(0.25f) ? 4 : 0);
                Note(pt, s, deg, len, s % 16 == 0 ? 112 : 98);
            }
            break;
    }
}

void PickKey(Project& p, Style st, Rng& g) {
    static const Scale boombap[] = {Scale::Minor, Scale::Minor, Scale::Dorian};
    static const Scale lofi[] = {Scale::Major, Scale::Dorian, Scale::Minor};
    static const Scale trap[] = {Scale::Minor, Scale::Phrygian, Scale::HarmonicMinor};
    static const Scale funk[] = {Scale::Dorian, Scale::Mixolydian, Scale::Minor};
    static const Scale electro[] = {Scale::Minor, Scale::Minor, Scale::Phrygian};
    switch (st) {
        case Style::LoFi: p.scale = g.Pick(lofi); break;
        case Style::Trap: p.scale = g.Pick(trap); break;
        case Style::Funk: p.scale = g.Pick(funk); break;
        case Style::Electro: p.scale = g.Pick(electro); break;
        default: p.scale = g.Pick(boombap); break;
    }
    p.key = g.I(0, 11);
}

} // namespace

void ApplyStyleSound(Project& p, Style style) {
    p.style = style;
    static const float levels[kDrumTracks] = {0.74f, 0.95f, 0.9f, 0.3f, 0.3f, 0.55f, 0.65f, 0.38f};
    static const float sends[kDrumTracks] = {0.0f, 0.15f, 0.22f, 0.02f, 0.08f, 0.12f, 0.15f, 0.08f};
    static const float pans[kDrumTracks] = {0, 0, 0, 0.18f, 0.22f, -0.15f, -0.25f, 0.3f};
    for (int d = 0; d < kDrumTracks; ++d) {
        p.drums[d] = DrumParams();
        p.drums[d].level = levels[d];
        p.drums[d].send = sends[d];
        p.drums[d].pan = pans[d];
    }
    for (int t = 0; t < kTracks; ++t) { p.trackVol[t] = 0.8f; p.mute[t] = p.solo[t] = false; }
    BassParams& b = p.bass;
    KeysParams& k = p.keys;
    b = BassParams();
    k = KeysParams();
    switch (style) {
        case Style::LoFi:
            p.bpm = 78; p.swing = 0.62f; p.humanize = 0.3f;
            b.sound = BassSound::Sub; b.decay = 0.5f;
            k.sound = KeysSound::ElectricPiano; k.tone = 0.3f; k.release = 0.7f; k.level = 0.5f; k.send = 0.35f;
            p.filter = -0.22f; p.drive = 0.25f; p.glue = 0.35f; p.crackle = 0.45f; p.reverbSize = 0.5f;
            break;
        case Style::Trap:
            p.bpm = 140; p.swing = 0.5f; p.humanize = 0.04f;
            b.sound = BassSound::Eight08; b.decay = 0.7f; b.drive = 0.4f; b.glide = 0.09f; b.level = 0.62f;
            k.sound = KeysSound::Pad; k.tone = 0.5f; k.level = 0.42f; k.send = 0.5f; k.release = 0.6f;
            p.filter = 0; p.drive = 0.1f; p.glue = 0.4f; p.crackle = 0; p.reverbSize = 0.55f;
            p.drums[Kick].decay = 1.0f;
            break;
        case Style::Funk:
            p.bpm = 100; p.swing = 0.54f; p.humanize = 0.12f;
            b.sound = BassSound::Square; b.cutoff = 0.45f; b.envAmt = 0.6f; b.reso = 0.35f; b.decay = 0.25f;
            k.sound = KeysSound::Organ; k.tone = 0.6f; k.level = 0.38f; k.send = 0.25f; k.release = 0.2f;
            p.filter = 0; p.drive = 0.15f; p.glue = 0.3f; p.crackle = 0.05f; p.reverbSize = 0.35f;
            break;
        case Style::Electro:
            p.bpm = 122; p.swing = 0.52f; p.humanize = 0.03f;
            b.sound = BassSound::Saw; b.cutoff = 0.38f; b.envAmt = 0.7f; b.reso = 0.5f; b.decay = 0.2f;
            k.sound = KeysSound::Pad; k.tone = 0.65f; k.level = 0.48f; k.send = 0.45f; k.release = 0.25f;
            p.filter = 0; p.drive = 0.1f; p.glue = 0.45f; p.crackle = 0; p.reverbSize = 0.5f;
            break;
        default: // boom bap
            p.bpm = 90; p.swing = 0.58f; p.humanize = 0.15f;
            b.sound = BassSound::Saw; b.cutoff = 0.22f; b.envAmt = 0.3f; b.reso = 0.2f; b.decay = 0.4f;
            k.sound = KeysSound::ElectricPiano; k.tone = 0.45f; k.level = 0.42f; k.send = 0.3f;
            p.filter = 0; p.drive = 0.2f; p.glue = 0.35f; p.crackle = 0.1f; p.reverbSize = 0.4f;
            break;
    }
}

void Generate(Project& p, int pattern, Style style, GenPart part, std::mt19937& rng, bool applyStyleSound) {
    Rng g{rng};
    Pattern& pt = p.patterns[std::clamp(pattern, 0, kPatterns - 1)];
    if (applyStyleSound) {
        ApplyStyleSound(p, style);
        PickKey(p, style, g);
    }
    if (part == GenPart::All && pt.length < 16) pt.length = 32;
    bool noChords = true;
    for (auto& c : pt.chords) noChords = noChords && c.degree == 0;
    if (part == GenPart::All || part == GenPart::Drums) GenDrums(pt, style, g);
    if (part == GenPart::All || part == GenPart::Keys || noChords) GenChords(pt, style, g);
    if (part == GenPart::All || part == GenPart::Keys) GenKeys(pt, style, g);
    if (part == GenPart::All || part == GenPart::Bass) GenBass(pt, style, g);
}

void MakeVariation(Project& p, int from, int to, std::mt19937& rng) {
    Rng g{rng};
    p.patterns[to] = p.patterns[from];
    Pattern& pt = p.patterns[to];
    const int L = pt.length;
    int changes = g.I(3, 6);
    for (int i = 0; i < changes; ++i) {
        switch (g.I(0, 5)) {
            case 0: { // move a kick
                std::vector<int> ks;
                for (int s = 1; s < L; ++s) if (pt.drums[Kick][s].vel) ks.push_back(s);
                if (!ks.empty()) {
                    int s = ks[g.I(0, int(ks.size()) - 1)];
                    DrumStep k = pt.drums[Kick][s];
                    pt.drums[Kick][s] = DrumStep();
                    int ns = std::clamp(s + (g.P(0.5f) ? 1 : -1) * g.I(1, 2), 1, L - 1);
                    pt.drums[Kick][ns] = k;
                }
                break;
            }
            case 1: { // ghost snare
                int s = g.I(0, L / 2 - 1) * 2 + 1;
                if (!pt.drums[Snare][s].vel) Hit(pt, Snare, s, g.I(35, 55));
                else pt.drums[Snare][s] = DrumStep();
                break;
            }
            case 2: { // hat roll
                int s = g.I(0, L - 1);
                if (pt.drums[HatClosed][s].vel) pt.drums[HatClosed][s].ratchet = uint8_t(g.I(2, 3));
                break;
            }
            case 3: { // open hat swap
                int s = g.I(0, L / 2 - 1) * 2;
                if (pt.drums[HatClosed][s].vel && s % 4 == 2) { pt.drums[HatClosed][s] = DrumStep(); Hit(pt, HatOpen, s, 85); }
                break;
            }
            case 4: { // bass note to another chord tone
                int s = g.I(0, L - 1);
                if (pt.bass[s].on) pt.bass[s].degree = int8_t(ChordRoot(pt, s) + (g.P(0.5f) ? 2 : 4));
                break;
            }
            default: { // extra perc
                int s = g.I(0, L - 1);
                if (!Has(pt, Perc, s)) Hit(pt, Perc, s, g.I(45, 70), 80);
                break;
            }
        }
    }
}

void MakeFill(Project& p, int from, int to, std::mt19937& rng) {
    Rng g{rng};
    p.patterns[to] = p.patterns[from];
    Pattern& pt = p.patterns[to];
    const int L = pt.length;
    const int start = L - (g.P(0.5f) ? 4 : 8);
    for (int s = start; s < L; ++s) {
        pt.drums[HatClosed][s] = pt.drums[HatOpen][s] = DrumStep();
        if (s > start) pt.drums[Kick][s] = DrumStep();
    }
    bool toms = g.P(0.5f);
    for (int s = start; s < L; ++s) {
        int vel = 60 + (s - start) * 60 / std::max(1, L - start);
        if (toms && s >= L - 4) Hit(pt, Tom, s, vel + 10);
        else Hit(pt, Snare, s, vel, 100, (s == L - 1 && g.P(0.5f)) ? 2 : 1);
    }
}

Project DefaultProject() {
    Project p;
    std::mt19937 rng(20261214);
    Generate(p, 0, Style::BoomBap, GenPart::All, rng, true);
    p.key = 9;
    p.scale = Scale::Minor;
    MakeVariation(p, 0, 1, rng);
    MakeFill(p, 0, 2, rng);
    p.chainLen = 4;
    p.chain[0] = 0; p.chain[1] = 1; p.chain[2] = 0; p.chain[3] = 2;
    return p;
}

} // namespace beat
