// Beat Lab: data model for the built-in beat generator.
#pragma once
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace beat {

constexpr int kDrumTracks = 8;
constexpr int kTracks = kDrumTracks + 2; // + bass + keys
constexpr int kBassTrack = kDrumTracks;
constexpr int kKeysTrack = kDrumTracks + 1;
constexpr int kMaxSteps = 64;            // 4 bars of 16th notes
constexpr int kStepsPerBar = 16;
constexpr int kPatterns = 8;
constexpr int kChordSlots = 8;           // one per half bar
constexpr int kMaxChain = 16;

enum Drum { Kick = 0, Snare, Clap, HatClosed, HatOpen, Rim, Tom, Perc };
enum class Style { BoomBap = 0, LoFi, Trap, Funk, Electro, Count };
enum class Scale { Minor = 0, Major, Dorian, Phrygian, Mixolydian, HarmonicMinor, Count };
enum class BassSound { Sub = 0, Saw, Square, Eight08, Count };
enum class KeysSound { ElectricPiano = 0, Pad, Organ, Count };

const char* StyleName(Style s);
const char* ScaleName(Scale s);
const char* DrumName(int d);
const char* TrackName(int t);
const char* KeyName(int k);   // 0 = C ... 11 = B
const char* BassSoundName(BassSound s);
const char* KeysSoundName(KeysSound s);

struct DrumStep {
    uint8_t vel = 0;     // 0 = off, 1..127
    uint8_t prob = 100;  // % chance to play
    uint8_t ratchet = 1; // 1..4 hits in the step
};

struct NoteStep {        // bass
    bool on = false;
    bool tie = false;    // hold into the next step
    bool slide = false;  // glide into this note
    int8_t degree = 0;   // scale degree relative to the key's tonic (0 = root, 7 = octave up)
    uint8_t vel = 100;
};

struct ChordStep {       // keys rhythm
    bool on = false;
    bool tie = false;
    uint8_t vel = 90;
};

struct ChordSlot {
    int8_t degree = 0; // 1..7, 0 = no chord
    uint8_t ext = 1;   // 0 triad, 1 seventh, 2 ninth
};

struct Pattern {
    int length = 32; // steps: 16, 32, 48 or 64
    DrumStep drums[kDrumTracks][kMaxSteps];
    NoteStep bass[kMaxSteps];
    ChordStep keys[kMaxSteps];
    ChordSlot chords[kChordSlots];
    bool IsEmpty() const;
    void Clear();
};

struct DrumParams {
    float tune = 0;    // semitones
    float decay = 1;   // multiplier
    float tone = 0;    // -1 dark .. +1 bright
    float level = 0.8f;
    float pan = 0;
    float send = 0;    // reverb send
    // Sound override: "" = the kit's sound for this track (or the synth),
    // "kitfile:<name>" another file from the current kit, "file:<path>" any audio file,
    // otherwise a scratch-library sample key.
    std::string sample;
};

struct BassParams {
    BassSound sound = BassSound::Sub;
    float cutoff = 0.35f, reso = 0.25f, envAmt = 0.4f, decay = 0.35f, glide = 0.06f, drive = 0.15f;
    float level = 0.55f;
    int octave = 0;
};

struct KeysParams {
    KeysSound sound = KeysSound::ElectricPiano;
    float tone = 0.5f, release = 0.5f, level = 0.45f, send = 0.3f;
    int octave = 0;
};

struct Project {
    float bpm = 90, swing = 0.56f, humanize = 0.15f;
    int key = 9; // A
    Scale scale = Scale::Minor;
    Style style = Style::BoomBap;
    std::string kit;             // user drum kit name ("" = the style's synthesized kit)
    DrumParams drums[kDrumTracks];
    BassParams bass;
    KeysParams keys;
    float trackVol[kTracks];
    bool mute[kTracks] = {};
    bool solo[kTracks] = {};
    // Beat bus
    float reverbSize = 0.45f, filter = 0, drive = 0.15f, glue = 0.3f, crackle = 0;
    float master = 0.8f;
    Pattern patterns[kPatterns];
    int current = 0;
    bool chainOn = false;
    int chainLen = 0;
    int chain[kMaxChain] = {};

    Project();
    bool TrackAudible(int t) const;
};

// Music helpers
int ScaleDegreeSemis(Scale s, int degree); // any integer degree, octave-wrapping
void ChordNotes(const Project& p, const ChordSlot& c, int baseMidi, std::vector<int>& out);
std::string ChordName(const Project& p, const ChordSlot& c);
int BassMidi(const Project& p, int degree);

// Generator
enum class GenPart { All, Drums, Bass, Keys };
void Generate(Project& p, int pattern, Style style, GenPart part, std::mt19937& rng, bool applyStyleSound);
void MakeVariation(Project& p, int from, int to, std::mt19937& rng);
void MakeFill(Project& p, int from, int to, std::mt19937& rng);
void ApplyStyleSound(Project& p, Style style); // kit, tempo, swing, sounds and FX for a style
Project DefaultProject();

// Files (.spbeat, plain text)
std::string Serialize(const Project& p);
bool Deserialize(const std::string& text, Project& p, std::string& err);

} // namespace beat
