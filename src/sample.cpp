#include "sample.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <random>

#include "miniaudio.h"

static constexpr double kPi = 3.14159265358979323846;

// ---------------------------------------------------------------------------
// Peaks
// ---------------------------------------------------------------------------
void ComputePeaks(Sample& s) {
    s.peakBucket = 64;
    size_t buckets = (s.frames + s.peakBucket - 1) / s.peakBucket;
    s.peakMin.assign(buckets, 0.0f);
    s.peakMax.assign(buckets, 0.0f);
    for (size_t b = 0; b < buckets; ++b) {
        size_t start = b * s.peakBucket;
        size_t end = std::min<size_t>(start + s.peakBucket, s.frames);
        float mn = 0.0f, mx = 0.0f;
        for (size_t i = start; i < end; ++i) {
            float m = 0.5f * (s.data[i * 2] + s.data[i * 2 + 1]);
            mn = std::min(mn, m);
            mx = std::max(mx, m);
        }
        s.peakMin[b] = mn;
        s.peakMax[b] = mx;
    }
}

static void Normalize(std::vector<float>& d, float target) {
    float peak = 0.0f;
    for (float v : d) peak = std::max(peak, std::fabs(v));
    if (peak < 1e-6f) return;
    float g = target / peak;
    for (float& v : d) v *= g;
}

static std::string BaseName(const std::string& path) {
    size_t slash = path.find_last_of("/\\");
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    size_t dot = name.find_last_of('.');
    if (dot != std::string::npos && dot > 0) name = name.substr(0, dot);
    return name;
}

// ---------------------------------------------------------------------------
// File loading (SDL reads the file so UTF-8 paths work on Windows too)
// ---------------------------------------------------------------------------
std::unique_ptr<Sample> LoadSampleFile(const std::string& path, uint32_t sampleRate, std::string& err) {
    size_t size = 0;
    void* bytes = SDL_LoadFile(path.c_str(), &size);
    if (!bytes) {
        err = std::string("Could not read file: ") + SDL_GetError();
        return nullptr;
    }
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 2, sampleRate);
    ma_decoder dec;
    if (ma_decoder_init_memory(bytes, size, &cfg, &dec) != MA_SUCCESS) {
        SDL_free(bytes);
        err = "Unsupported or damaged audio file (use WAV, MP3 or FLAC).";
        return nullptr;
    }
    auto s = std::make_unique<Sample>();
    s->sampleRate = sampleRate;
    const ma_uint64 maxFrames = (ma_uint64)sampleRate * 60 * 20; // 20 min cap
    std::vector<float> chunk(4096 * 2);
    for (;;) {
        ma_uint64 got = 0;
        ma_result r = ma_decoder_read_pcm_frames(&dec, chunk.data(), 4096, &got);
        if (got > 0) s->data.insert(s->data.end(), chunk.begin(), chunk.begin() + (size_t)got * 2);
        if (r != MA_SUCCESS || got == 0) break;
        if (s->data.size() / 2 >= maxFrames) break;
    }
    ma_decoder_uninit(&dec);
    SDL_free(bytes);
    s->frames = (uint32_t)(s->data.size() / 2);
    if (s->frames < 16) {
        err = "File decoded to no audio.";
        return nullptr;
    }
    s->path = path;
    s->name = BaseName(path);
    ComputePeaks(*s);
    return s;
}

// ---------------------------------------------------------------------------
// Tiny DSP helpers for the synths
// ---------------------------------------------------------------------------
namespace {

struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void BandPass(double sr, double f, double q) { // constant 0 dB peak gain
        double w = 2 * kPi * f / sr, al = std::sin(w) / (2 * q), c = std::cos(w);
        double a0 = 1 + al;
        b0 = al / a0; b1 = 0; b2 = -al / a0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
    }
    void HighPass(double sr, double f, double q) {
        double w = 2 * kPi * f / sr, al = std::sin(w) / (2 * q), c = std::cos(w);
        double a0 = 1 + al;
        b0 = (1 + c) / 2 / a0; b1 = -(1 + c) / a0; b2 = (1 + c) / 2 / a0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
    }
    double Run(double x) { // transposed direct form II
        double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// Chamberlin state-variable low-pass, good enough for an analog-ish synth.
struct Svf {
    double low = 0, band = 0;
    double Run(double x, double sr, double cutoff, double res) {
        double f = 2.0 * std::sin(kPi * std::min(cutoff, sr * 0.2) / sr);
        double q = 1.0 - res;
        low += f * band;
        double high = x - low - q * band;
        band += f * high;
        return low;
    }
};

// PolyBLEP band-limited sawtooth.
struct Saw {
    double phase = 0;
    double Next(double inc) {
        double v = 2.0 * phase - 1.0;
        double t = phase;
        if (t < inc) { t /= inc; v -= t + t - t * t - 1.0; }
        else if (t > 1.0 - inc) { t = (t - 1.0) / inc; v -= t * t + t + t + 1.0; }
        phase += inc;
        if (phase >= 1.0) phase -= 1.0;
        return v;
    }
};

double Smooth01(double x) { x = std::clamp(x, 0.0, 1.0); return x * x * (3 - 2 * x); }

std::unique_ptr<Sample> MakeBuiltin(const char* name, uint32_t sr, std::vector<float> mono, float peak = 0.9f) {
    Normalize(mono, peak);
    auto s = std::make_unique<Sample>();
    s->name = name;
    s->builtin = true;
    s->sampleRate = sr;
    s->frames = (uint32_t)mono.size();
    s->data.resize(mono.size() * 2);
    for (size_t i = 0; i < mono.size(); ++i) s->data[i * 2] = s->data[i * 2 + 1] = mono[i];
    ComputePeaks(*s);
    return s;
}

} // namespace

// "Ahhh" - a sung vowel made from a glottal sawtooth through vowel formants.
std::unique_ptr<Sample> SynthAhh(uint32_t sr) {
    const double dur = 0.95;
    const size_t n = size_t(dur * sr);
    std::vector<float> out(n);
    const double F[5] = {800, 1150, 2800, 3500, 4950};
    const double BW[5] = {80, 90, 120, 130, 140};
    const double G[5] = {1.0, 0.55, 0.28, 0.12, 0.06};
    Biquad bp[5];
    for (int k = 0; k < 5; ++k) bp[k].BandPass(sr, F[k], F[k] / BW[k]);
    Saw saw;
    std::mt19937 rng(7);
    std::uniform_real_distribution<double> uni(-1, 1);
    for (size_t i = 0; i < n; ++i) {
        double t = double(i) / sr;
        double f0 = 212 + 28 * std::exp(-t * 6) - 14 * t;
        f0 *= 1.0 + 0.012 * std::sin(2 * kPi * 5.6 * t) * Smooth01((t - 0.15) / 0.3);
        double src = saw.Next(f0 / sr) + 0.04 * uni(rng);
        double y = 0;
        for (int k = 0; k < 5; ++k) y += G[k] * bp[k].Run(src);
        double env = Smooth01(t / 0.025) * Smooth01((dur - t) / 0.2) * (0.85 + 0.15 * Smooth01(t / 0.25));
        out[i] = float(y * env);
    }
    return MakeBuiltin("Ahhh (synth vocal)", sr, std::move(out));
}

// Brassy B-flat chord stab.
std::unique_ptr<Sample> SynthHornStab(uint32_t sr) {
    const double dur = 0.6;
    const size_t n = size_t(dur * sr);
    std::vector<float> out(n);
    const int notes[4] = {58, 62, 65, 70};
    const double det[3] = {-0.08, 0.0, 0.07};
    Saw saws[4][3];
    Svf filt;
    for (int a = 0; a < 4; ++a)
        for (int b = 0; b < 3; ++b) saws[a][b].phase = (a * 3 + b) * 0.137;
    for (size_t i = 0; i < n; ++i) {
        double t = double(i) / sr;
        double scoop = -0.35 * std::exp(-t * 45); // semitones
        double sum = 0;
        for (int a = 0; a < 4; ++a)
            for (int b = 0; b < 3; ++b) {
                double f = 440.0 * std::pow(2.0, (notes[a] - 69 + det[b] + scoop) / 12.0);
                sum += saws[a][b].Next(f / sr);
            }
        double cutoff = 350 + 5200 * Smooth01(t / 0.02) * (0.35 + 0.65 * std::exp(-t * 6));
        double y = filt.Run(sum / 12.0, sr, cutoff, 0.25);
        double env = Smooth01(t / 0.008) * (t < 0.3 ? 1.0 : Smooth01((dur - t) / 0.3));
        out[i] = float(y * env);
    }
    return MakeBuiltin("Horn stab (synth)", sr, std::move(out));
}

namespace {
void AddKick(std::vector<float>& L, std::vector<float>& R, size_t at, uint32_t sr, double gain) {
    double ph = 0;
    size_t n = size_t(0.45 * sr);
    std::mt19937 rng(3);
    std::uniform_real_distribution<double> uni(-1, 1);
    for (size_t i = 0; i < n; ++i) {
        double t = double(i) / sr;
        double f = 46 + 95 * std::exp(-t * 28);
        ph += 2 * kPi * f / sr;
        double v = std::sin(ph) * std::exp(-t * 7.5);
        if (t < 0.003) v += 0.35 * uni(rng) * (1 - t / 0.003);
        size_t k = (at + i) % L.size();
        L[k] += float(v * gain); R[k] += float(v * gain);
    }
}
void AddSnare(std::vector<float>& L, std::vector<float>& R, size_t at, uint32_t sr, double gain, unsigned seed) {
    Biquad bp, hp;
    bp.BandPass(sr, 1900, 0.7);
    hp.HighPass(sr, 5000, 0.7);
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> uni(-1, 1);
    size_t n = size_t(0.3 * sr);
    double ph = 0;
    for (size_t i = 0; i < n; ++i) {
        double t = double(i) / sr;
        double noise = uni(rng);
        ph += 2 * kPi * 185 / sr;
        double v = 0.55 * std::sin(ph) * std::exp(-t * 26) + 1.1 * bp.Run(noise) * std::exp(-t * 15) +
                   0.35 * hp.Run(noise) * std::exp(-t * 30);
        size_t k = (at + i) % L.size();
        L[k] += float(v * gain); R[k] += float(v * gain);
    }
}
void AddHat(std::vector<float>& L, std::vector<float>& R, size_t at, uint32_t sr, double gain, double decay, unsigned seed) {
    Biquad hp;
    hp.HighPass(sr, 7500, 0.8);
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> uni(-1, 1);
    size_t n = size_t(std::min(0.5, 6.0 / decay) * sr);
    for (size_t i = 0; i < n; ++i) {
        double t = double(i) / sr;
        double v = hp.Run(uni(rng)) * std::exp(-t * decay);
        size_t k = (at + i) % L.size();
        L[k] += float(v * gain * 0.8); R[k] += float(v * gain);
    }
}
} // namespace

std::unique_ptr<Sample> SynthKickSnare(uint32_t sr) {
    size_t n = size_t(0.8 * sr);
    std::vector<float> L(n + sr, 0.0f), R(n + sr, 0.0f); // extra room so nothing wraps
    AddKick(L, R, 0, sr, 1.0);
    AddSnare(L, R, size_t(0.34 * sr), sr, 0.7, 11);
    L.resize(n);
    for (size_t i = 0; i < n; ++i) L[i] *= float(Smooth01((0.8 - double(i) / sr) / 0.05));
    return MakeBuiltin("Kick + snare", sr, std::move(L));
}

std::unique_ptr<Sample> SynthTone(uint32_t sr) {
    const double dur = 2.5;
    size_t n = size_t(dur * sr);
    std::vector<float> out(n);
    for (size_t i = 0; i < n; ++i) {
        double t = double(i) / sr;
        double v = std::sin(2 * kPi * 523.25 * t) + 0.18 * std::sin(2 * kPi * 1046.5 * t);
        out[i] = float(v * Smooth01(t / 0.006) * Smooth01((dur - t) / 0.006));
    }
    return MakeBuiltin("Tone (C5 sine)", sr, std::move(out), 0.7f);
}

// Two-bar boom-bap loop. Length is exact so it loops seamlessly.
std::unique_ptr<Sample> SynthBeat(uint32_t sr, float bpm) {
    const double beat = 60.0 / bpm;
    const double step = beat / 4.0; // 16th note
    const size_t n = size_t(std::llround(8 * beat * sr));
    std::vector<float> L(n, 0.0f), R(n, 0.0f);
    auto at = [&](int bar, double s) { return size_t(((bar * 16) + s) * step * sr) % n; };
    const int kick1[] = {0, 7, 10};
    const int kick2[] = {0, 3, 10, 13};
    for (int s : kick1) AddKick(L, R, at(0, s), sr, s == 0 ? 1.0 : 0.85);
    for (int s : kick2) AddKick(L, R, at(1, s), sr, s == 0 ? 1.0 : 0.8);
    for (int bar = 0; bar < 2; ++bar) {
        AddSnare(L, R, at(bar, 4), sr, 0.75, 21 + bar);
        AddSnare(L, R, at(bar, 12), sr, 0.75, 31 + bar);
        for (int h = 0; h < 8; ++h) {
            double swing = (h % 2) ? 0.17 : 0.0; // swung offbeat eighths
            bool open = (bar == 1 && h == 7);
            AddHat(L, R, at(bar, h * 2 + swing * 2), sr, (h % 2) ? 0.22 : 0.3, open ? 9.0 : 55.0, 100 + bar * 8 + h);
        }
    }
    // Sub bass following the kicks (E1 then G1).
    double ph = 0;
    for (size_t i = 0; i < n; ++i) {
        double t = double(i) / sr;
        int bar = int(t / (4 * beat));
        double f = bar == 0 ? 41.2 : 49.0;
        ph += 2 * kPi * f / sr;
        double inBar = std::fmod(t, 4 * beat) / (4 * beat);
        double env = 0.5 + 0.5 * std::cos(2 * kPi * inBar) * 0.4;
        double v = std::sin(ph) * 0.22 * env;
        L[i] += float(v); R[i] += float(v);
    }
    auto s = std::make_unique<Sample>();
    char name[64];
    SDL_snprintf(name, sizeof(name), "Boom bap %.0f BPM", bpm);
    s->name = name;
    s->builtin = true;
    s->sampleRate = sr;
    s->frames = (uint32_t)n;
    s->data.resize(n * 2);
    float peak = 0;
    for (size_t i = 0; i < n; ++i) peak = std::max({peak, std::fabs(L[i]), std::fabs(R[i])});
    float g = peak > 0 ? 0.8f / peak : 1.0f;
    for (size_t i = 0; i < n; ++i) { s->data[i * 2] = L[i] * g; s->data[i * 2 + 1] = R[i] * g; }
    ComputePeaks(*s);
    return s;
}
