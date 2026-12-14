#include "beat.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <sstream>

namespace beat {

const char* StyleName(Style s) {
    static const char* n[] = {"Boom bap", "Lo-fi", "Trap", "Funk", "Electro"};
    return n[std::clamp(int(s), 0, int(Style::Count) - 1)];
}
const char* ScaleName(Scale s) {
    static const char* n[] = {"Minor", "Major", "Dorian", "Phrygian", "Mixolydian", "Harmonic minor"};
    return n[std::clamp(int(s), 0, int(Scale::Count) - 1)];
}
const char* DrumName(int d) {
    static const char* n[] = {"Kick", "Snare", "Clap", "Closed hat", "Open hat", "Rim", "Tom", "Perc"};
    return d >= 0 && d < kDrumTracks ? n[d] : "?";
}
const char* TrackName(int t) {
    if (t == kBassTrack) return "Bass";
    if (t == kKeysTrack) return "Keys";
    return DrumName(t);
}
const char* KeyName(int k) {
    static const char* n[] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
    return n[((k % 12) + 12) % 12];
}
const char* BassSoundName(BassSound s) {
    static const char* n[] = {"Sub", "Saw", "Square", "808"};
    return n[std::clamp(int(s), 0, int(BassSound::Count) - 1)];
}
const char* KeysSoundName(KeysSound s) {
    static const char* n[] = {"Electric piano", "Pad", "Organ"};
    return n[std::clamp(int(s), 0, int(KeysSound::Count) - 1)];
}

bool Pattern::IsEmpty() const {
    for (int s = 0; s < kMaxSteps; ++s) {
        if (bass[s].on || keys[s].on) return false;
        for (int d = 0; d < kDrumTracks; ++d)
            if (drums[d][s].vel) return false;
    }
    return true;
}

void Pattern::Clear() {
    int len = length;
    *this = Pattern();
    length = len;
}

Project::Project() {
    for (int t = 0; t < kTracks; ++t) trackVol[t] = 0.8f;
}

bool Project::TrackAudible(int t) const {
    if (mute[t]) return false;
    bool anySolo = false;
    for (int i = 0; i < kTracks; ++i) anySolo = anySolo || solo[i];
    return !anySolo || solo[t];
}

// ---------------------------------------------------------------------------
// Music helpers
// ---------------------------------------------------------------------------
static const int kScales[int(Scale::Count)][7] = {
    {0, 2, 3, 5, 7, 8, 10}, // minor
    {0, 2, 4, 5, 7, 9, 11}, // major
    {0, 2, 3, 5, 7, 9, 10}, // dorian
    {0, 1, 3, 5, 7, 8, 10}, // phrygian
    {0, 2, 4, 5, 7, 9, 10}, // mixolydian
    {0, 2, 3, 5, 7, 8, 11}, // harmonic minor
};

int ScaleDegreeSemis(Scale s, int degree) {
    int oct = degree >= 0 ? degree / 7 : -((-degree + 6) / 7);
    int idx = degree - 7 * oct;
    return kScales[std::clamp(int(s), 0, int(Scale::Count) - 1)][idx] + 12 * oct;
}

void ChordNotes(const Project& p, const ChordSlot& c, int baseMidi, std::vector<int>& out) {
    out.clear();
    if (c.degree < 1 || c.degree > 7) return;
    int root = c.degree - 1;
    int count = 3 + std::clamp<int>(c.ext, 0, 2);
    int rootMidi = baseMidi + p.key + ScaleDegreeSemis(p.scale, root);
    int shift = 0;
    while (rootMidi + shift > baseMidi + 7) shift -= 12; // keep chords in a comfortable register
    for (int j = 0; j < count; ++j) {
        int n = baseMidi + p.key + ScaleDegreeSemis(p.scale, root + 2 * j) + shift;
        if (j == 4) n -= 12; // tuck the 9th inside the voicing
        out.push_back(n);
    }
    std::sort(out.begin(), out.end());
}

std::string ChordName(const Project& p, const ChordSlot& c) {
    if (c.degree < 1 || c.degree > 7) return "-";
    int r = c.degree - 1;
    int s0 = ScaleDegreeSemis(p.scale, r);
    int third = ScaleDegreeSemis(p.scale, r + 2) - s0;
    int fifth = ScaleDegreeSemis(p.scale, r + 4) - s0;
    int seventh = ScaleDegreeSemis(p.scale, r + 6) - s0;
    std::string name = KeyName(p.key + s0);
    bool minor = third == 3, dim = fifth == 6, aug = fifth == 8;
    if (c.ext == 0) {
        if (dim) name += "dim";
        else if (aug) name += "aug";
        else if (minor) name += "m";
        return name;
    }
    const char* ext = c.ext == 2 ? "9" : "7";
    if (dim) name += seventh == 10 ? std::string("m") + ext + "b5" : "dim7";
    else if (minor) name += seventh == 11 ? std::string("m(maj") + ext + ")" : std::string("m") + ext;
    else name += seventh == 11 ? std::string("maj") + ext : std::string(ext);
    return name;
}

int BassMidi(const Project& p, int degree) {
    int root = 36 + p.key;
    if (p.key > 6) root -= 12;
    return root + 12 * p.bass.octave + ScaleDegreeSemis(p.scale, degree);
}

// ---------------------------------------------------------------------------
// Serialization
// ---------------------------------------------------------------------------
static void Hex(std::string& out, unsigned v) {
    static const char* d = "0123456789abcdef";
    out += d[(v >> 4) & 15];
    out += d[v & 15];
}
static bool ReadHex(const std::string& s, size_t i, unsigned& v) {
    if (i + 2 > s.size()) return false;
    auto h = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    int a = h(s[i]), b = h(s[i + 1]);
    if (a < 0 || b < 0) return false;
    v = unsigned(a * 16 + b);
    return true;
}

std::string Serialize(const Project& p) {
    std::ostringstream o;
    o << "SPBEAT 1\n";
    o << "bpm " << p.bpm << "\nswing " << p.swing << "\nhumanize " << p.humanize << "\n";
    o << "key " << p.key << "\nscale " << int(p.scale) << "\nstyle " << int(p.style) << "\n";
    if (!p.kit.empty()) o << "kit " << p.kit << "\n";
    for (int d = 0; d < kDrumTracks; ++d) {
        const DrumParams& q = p.drums[d];
        o << "drum " << d << ' ' << q.tune << ' ' << q.decay << ' ' << q.tone << ' ' << q.level << ' ' << q.pan << ' '
          << q.send << " |" << q.sample << "\n";
    }
    const BassParams& b = p.bass;
    o << "bass " << int(b.sound) << ' ' << b.cutoff << ' ' << b.reso << ' ' << b.envAmt << ' ' << b.decay << ' '
      << b.glide << ' ' << b.drive << ' ' << b.level << ' ' << b.octave << "\n";
    const KeysParams& k = p.keys;
    o << "keys " << int(k.sound) << ' ' << k.tone << ' ' << k.release << ' ' << k.level << ' ' << k.send << ' '
      << k.octave << "\n";
    for (int t = 0; t < kTracks; ++t)
        o << "mix " << t << ' ' << p.trackVol[t] << ' ' << int(p.mute[t]) << ' ' << int(p.solo[t]) << "\n";
    o << "bus " << p.reverbSize << ' ' << p.filter << ' ' << p.drive << ' ' << p.glue << ' ' << p.crackle << ' '
      << p.master << "\n";
    o << "current " << p.current << "\n";
    o << "chain " << int(p.chainOn) << ' ' << p.chainLen;
    for (int i = 0; i < p.chainLen; ++i) o << ' ' << p.chain[i];
    o << "\n";
    for (int i = 0; i < kPatterns; ++i) {
        const Pattern& pt = p.patterns[i];
        o << "pattern " << i << ' ' << pt.length << "\n";
        for (int d = 0; d < kDrumTracks; ++d) {
            std::string h;
            for (int s = 0; s < kMaxSteps; ++s) { Hex(h, pt.drums[d][s].vel); Hex(h, pt.drums[d][s].prob); Hex(h, pt.drums[d][s].ratchet); }
            o << "d " << d << ' ' << h << "\n";
        }
        std::string hb, hk;
        for (int s = 0; s < kMaxSteps; ++s) {
            const NoteStep& n = pt.bass[s];
            Hex(hb, unsigned(n.on) | unsigned(n.tie) << 1 | unsigned(n.slide) << 2);
            Hex(hb, unsigned(n.degree + 64));
            Hex(hb, n.vel);
            const ChordStep& c = pt.keys[s];
            Hex(hk, unsigned(c.on) | unsigned(c.tie) << 1);
            Hex(hk, c.vel);
        }
        o << "b " << hb << "\nk " << hk << "\nc";
        for (int c = 0; c < kChordSlots; ++c) o << ' ' << int(pt.chords[c].degree) << ' ' << int(pt.chords[c].ext);
        o << "\n";
    }
    o << "end\n";
    return o.str();
}

bool Deserialize(const std::string& text, Project& out, std::string& err) {
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line.rfind("SPBEAT", 0) != 0) {
        err = "Not a ScratchPad beat file";
        return false;
    }
    Project p;
    int pat = -1;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream ls(line);
        std::string tag;
        ls >> tag;
        if (tag == "bpm") ls >> p.bpm;
        else if (tag == "swing") ls >> p.swing;
        else if (tag == "humanize") ls >> p.humanize;
        else if (tag == "key") ls >> p.key;
        else if (tag == "scale") { int v; ls >> v; p.scale = Scale(std::clamp(v, 0, int(Scale::Count) - 1)); }
        else if (tag == "style") { int v; ls >> v; p.style = Style(std::clamp(v, 0, int(Style::Count) - 1)); }
        else if (tag == "kit") p.kit = line.size() > 4 ? line.substr(4) : "";
        else if (tag == "drum") {
            int d;
            ls >> d;
            if (d < 0 || d >= kDrumTracks) continue;
            DrumParams& q = p.drums[d];
            ls >> q.tune >> q.decay >> q.tone >> q.level >> q.pan >> q.send;
            size_t bar = line.find('|');
            q.sample = bar == std::string::npos ? "" : line.substr(bar + 1);
        } else if (tag == "bass") {
            int s;
            BassParams& b = p.bass;
            ls >> s >> b.cutoff >> b.reso >> b.envAmt >> b.decay >> b.glide >> b.drive >> b.level >> b.octave;
            b.sound = BassSound(std::clamp(s, 0, int(BassSound::Count) - 1));
        } else if (tag == "keys") {
            int s;
            KeysParams& k = p.keys;
            ls >> s >> k.tone >> k.release >> k.level >> k.send >> k.octave;
            k.sound = KeysSound(std::clamp(s, 0, int(KeysSound::Count) - 1));
        } else if (tag == "mix") {
            int t, m, so;
            float v;
            ls >> t >> v >> m >> so;
            if (t >= 0 && t < kTracks) { p.trackVol[t] = v; p.mute[t] = m; p.solo[t] = so; }
        } else if (tag == "bus") {
            ls >> p.reverbSize >> p.filter >> p.drive >> p.glue >> p.crackle >> p.master;
        } else if (tag == "current") {
            ls >> p.current;
            p.current = std::clamp(p.current, 0, kPatterns - 1);
        } else if (tag == "chain") {
            int on;
            ls >> on >> p.chainLen;
            p.chainOn = on;
            p.chainLen = std::clamp(p.chainLen, 0, kMaxChain);
            for (int i = 0; i < p.chainLen; ++i) { ls >> p.chain[i]; p.chain[i] = std::clamp(p.chain[i], 0, kPatterns - 1); }
        } else if (tag == "pattern") {
            int len;
            ls >> pat >> len;
            if (pat < 0 || pat >= kPatterns) { err = "Bad pattern index"; return false; }
            p.patterns[pat].length = std::clamp(len / 16 * 16, 16, kMaxSteps);
        } else if (tag == "d" && pat >= 0) {
            int d;
            std::string h;
            ls >> d >> h;
            if (d < 0 || d >= kDrumTracks || h.size() < size_t(kMaxSteps * 6)) { err = "Bad drum row"; return false; }
            for (int s = 0; s < kMaxSteps; ++s) {
                unsigned v, pr, r;
                if (!ReadHex(h, s * 6, v) || !ReadHex(h, s * 6 + 2, pr) || !ReadHex(h, s * 6 + 4, r)) { err = "Bad drum data"; return false; }
                p.patterns[pat].drums[d][s] = {uint8_t(std::min(v, 127u)), uint8_t(std::min(pr, 100u)), uint8_t(std::clamp(r, 1u, 4u))};
            }
        } else if (tag == "b" && pat >= 0) {
            std::string h;
            ls >> h;
            if (h.size() < size_t(kMaxSteps * 6)) { err = "Bad bass row"; return false; }
            for (int s = 0; s < kMaxSteps; ++s) {
                unsigned f, dg, v;
                if (!ReadHex(h, s * 6, f) || !ReadHex(h, s * 6 + 2, dg) || !ReadHex(h, s * 6 + 4, v)) { err = "Bad bass data"; return false; }
                NoteStep& n = p.patterns[pat].bass[s];
                n.on = f & 1; n.tie = f & 2; n.slide = f & 4;
                n.degree = int8_t(std::clamp(int(dg) - 64, -14, 21));
                n.vel = uint8_t(std::min(v, 127u));
            }
        } else if (tag == "k" && pat >= 0) {
            std::string h;
            ls >> h;
            if (h.size() < size_t(kMaxSteps * 4)) { err = "Bad keys row"; return false; }
            for (int s = 0; s < kMaxSteps; ++s) {
                unsigned f, v;
                if (!ReadHex(h, s * 4, f) || !ReadHex(h, s * 4 + 2, v)) { err = "Bad keys data"; return false; }
                ChordStep& c = p.patterns[pat].keys[s];
                c.on = f & 1; c.tie = f & 2;
                c.vel = uint8_t(std::min(v, 127u));
            }
        } else if (tag == "c" && pat >= 0) {
            for (int c = 0; c < kChordSlots; ++c) {
                int dg = 0, e = 1;
                ls >> dg >> e;
                p.patterns[pat].chords[c] = {int8_t(std::clamp(dg, 0, 7)), uint8_t(std::clamp(e, 0, 2))};
            }
        }
    }
    p.bpm = std::clamp(p.bpm, 50.0f, 200.0f);
    p.swing = std::clamp(p.swing, 0.5f, 0.75f);
    out = p;
    return true;
}

} // namespace beat
