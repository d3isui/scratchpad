// Synthesized drum kits. Every sound is generated from scratch (no samples), so the kits are
// fully tweakable and free of licensing questions.
#include "drums.h"

#include <algorithm>
#include <cmath>

#include "dsp.h"

namespace beat {
namespace {

struct KickP { double f0, f1, pitchDecay, ampDecay, click, drive, lowpass; };
struct SnareP { double tone, toneDecay, noiseDecay, bpFreq, bpQ, snap, body; };
struct ClapP { double bpFreq, decay, tail, spread; int bursts; };
struct HatP { double baseFreq, decay, hp, metal; };
struct RimP { double f1, f2, decay; };
struct TomP { double f0, f1, decay; };
enum PercType { Shaker, Cowbell, Conga, Snap };

struct Kit {
    KickP kick;
    SnareP snare;
    ClapP clap;
    HatP hatC, hatO;
    RimP rim;
    TomP tom;
    PercType perc;
    double dust;  // lo-fi character: band-limit + bit-crush (0..1)
    double sat;   // saturation
};

const Kit& GetKit(Style s) {
    static const Kit kits[] = {
        // Boom bap: punchy, slightly dusty
        {{150, 48, 0.045, 0.42, 0.35, 1.4, 9000}, {190, 0.06, 0.19, 1900, 0.8, 0.35, 0.6},
         {1300, 0.13, 0.25, 0.011, 4}, {6800, 0.045, 7000, 0.55}, {6800, 0.42, 7000, 0.55},
         {820, 1650, 0.05}, {140, 90, 0.35}, Shaker, 0.35, 1.3},
        // Lo-fi: soft, warm, crunchy
        {{120, 45, 0.05, 0.38, 0.12, 1.1, 4500}, {180, 0.05, 0.16, 1500, 0.9, 0.15, 0.5},
         {1100, 0.12, 0.2, 0.012, 3}, {6000, 0.035, 5500, 0.35}, {6000, 0.35, 5500, 0.35},
         {760, 1500, 0.045}, {120, 85, 0.3}, Shaker, 1.0, 1.2},
        // Trap / 808: long boomy kick, crisp hats, snappy clap
        {{115, 45, 0.06, 0.55, 0.3, 1.6, 12000}, {230, 0.05, 0.14, 2600, 0.7, 0.55, 0.45},
         {1500, 0.1, 0.35, 0.009, 4}, {8000, 0.04, 8500, 0.8}, {8000, 0.5, 8500, 0.8},
         {900, 1800, 0.03}, {160, 100, 0.45}, Snap, 0.0, 1.0},
        // Funk break: tight kick, cracking snare, bright hats
        {{170, 55, 0.035, 0.3, 0.45, 1.2, 12000}, {210, 0.07, 0.22, 2300, 0.7, 0.6, 0.65},
         {1400, 0.12, 0.25, 0.01, 4}, {7600, 0.05, 7500, 0.5}, {7600, 0.38, 7500, 0.5},
         {850, 1700, 0.05}, {180, 110, 0.32}, Conga, 0.15, 1.15},
        // Electro / 909-ish
        {{200, 52, 0.03, 0.5, 0.6, 1.5, 14000}, {240, 0.05, 0.18, 3200, 0.6, 0.6, 0.5},
         {1250, 0.13, 0.3, 0.01, 4}, {9000, 0.05, 9000, 0.9}, {9000, 0.45, 9000, 0.9},
         {950, 1900, 0.035}, {150, 95, 0.4}, Cowbell, 0.0, 1.1},
    };
    int i = std::clamp(int(s), 0, int(Style::Count) - 1);
    return kits[i];
}

inline double Env(double t, double decay) { return std::exp(-t / std::max(1e-4, decay)); }

std::vector<float> SynthKick(const KickP& k, double tune, double dm, double tone, uint32_t sr) {
    double amp = k.ampDecay * dm;
    size_t n = size_t((amp * 6 + 0.02) * sr);
    std::vector<float> o(n);
    Noise nz(11);
    Biquad lp;
    lp.LowPass(sr, k.lowpass * std::pow(2.0, tone * 1.5), 0.7);
    double ph = 0;
    for (size_t i = 0; i < n; ++i) {
        double t = double(i) / sr;
        double f = (k.f1 + (k.f0 - k.f1) * Env(t, k.pitchDecay)) * tune;
        ph += 2 * kPi * f / sr;
        double v = std::sin(ph) * Env(t, amp);
        if (t < 0.004) v += k.click * (0.6 + 0.4 * tone) * nz.Next() * (1 - t / 0.004);
        v = std::tanh(v * k.drive) / std::tanh(k.drive);
        o[i] = lp.Run(float(v));
    }
    return o;
}

std::vector<float> SynthSnare(const SnareP& s, double tune, double dm, double tone, uint32_t sr) {
    size_t n = size_t((s.noiseDecay * dm * 6 + 0.02) * sr);
    std::vector<float> o(n);
    Noise nz(21);
    Biquad bp, hp;
    bp.BandPass(sr, s.bpFreq * tune * std::pow(2.0, tone * 0.7), s.bpQ);
    hp.HighPass(sr, 4500 * std::pow(2.0, tone), 0.7);
    double ph1 = 0, ph2 = 0;
    for (size_t i = 0; i < n; ++i) {
        double t = double(i) / sr;
        double fTone = s.tone * tune * (1 + 0.25 * Env(t, 0.01));
        ph1 += 2 * kPi * fTone / sr;
        ph2 += 2 * kPi * fTone * 1.62 / sr;
        double body = (std::sin(ph1) + 0.5 * std::sin(ph2)) * Env(t, s.toneDecay * dm);
        float w = nz.Next();
        double noise = 1.4 * bp.Run(w) * Env(t, s.noiseDecay * dm) + s.snap * (0.7 + 0.3 * tone) * hp.Run(w) * Env(t, 0.03 * dm);
        o[i] = float(s.body * body + noise);
    }
    return o;
}

std::vector<float> SynthClap(const ClapP& c, double tune, double dm, double tone, uint32_t sr) {
    size_t n = size_t(((c.tail * dm) * 6 + c.spread * c.bursts + 0.02) * sr);
    std::vector<float> o(n);
    Noise nz(31);
    Biquad bp, bp2;
    bp.BandPass(sr, c.bpFreq * tune * std::pow(2.0, tone * 0.8), 1.2);
    bp2.BandPass(sr, c.bpFreq * 1.8 * tune * std::pow(2.0, tone * 0.8), 1.5);
    for (size_t i = 0; i < n; ++i) {
        double t = double(i) / sr;
        double e = 0;
        for (int b = 0; b < c.bursts; ++b) {
            double tb = t - b * c.spread;
            if (tb >= 0) e = std::max(e, (b == c.bursts - 1 ? Env(tb, c.tail * dm) : Env(tb, c.decay * 0.06)));
        }
        float w = nz.Next();
        o[i] = float(e * (bp.Run(w) * 1.6 + 0.6 * bp2.Run(w)));
    }
    return o;
}

std::vector<float> SynthHat(const HatP& h, double tune, double dm, double tone, uint32_t sr, uint32_t seed) {
    size_t n = size_t((h.decay * dm * 6 + 0.01) * sr);
    std::vector<float> o(n);
    Noise nz(seed);
    // 808-style metallic tone: six detuned square waves
    static const double ratios[6] = {1.0, 1.4471, 1.6170, 1.9265, 2.5028, 2.6637};
    double ph[6] = {0, 0.1, 0.2, 0.3, 0.4, 0.5};
    Biquad hp, bp;
    hp.HighPass(sr, h.hp * std::pow(2.0, tone * 0.6) * std::sqrt(tune), 0.8);
    bp.BandPass(sr, 10000 * std::pow(2.0, tone * 0.5), 0.8);
    double base = h.baseFreq / 20.0 * tune; // ~300-450 Hz fundamentals
    for (size_t i = 0; i < n; ++i) {
        double t = double(i) / sr;
        double m = 0;
        for (int k = 0; k < 6; ++k) {
            ph[k] += base * ratios[k] / sr;
            ph[k] -= std::floor(ph[k]);
            m += ph[k] < 0.5 ? 1.0 : -1.0;
        }
        double src = h.metal * m / 6.0 + (1 - h.metal) * nz.Next();
        float v = hp.Run(bp.Run(float(src)) * 2.0f);
        o[i] = float(v * Env(t, h.decay * dm) * (t < 0.0008 ? t / 0.0008 : 1.0));
    }
    return o;
}

std::vector<float> SynthRim(const RimP& r, double tune, double dm, double tone, uint32_t sr) {
    size_t n = size_t((r.decay * dm * 6 + 0.01) * sr);
    std::vector<float> o(n);
    Noise nz(41);
    Biquad hp;
    hp.HighPass(sr, 2000 * std::pow(2.0, tone), 0.7);
    for (size_t i = 0; i < n; ++i) {
        double t = double(i) / sr;
        double v = (std::sin(2 * kPi * r.f1 * tune * t) + 0.6 * std::sin(2 * kPi * r.f2 * tune * t)) * Env(t, r.decay * dm);
        if (t < 0.002) v += 0.8 * hp.Run(nz.Next());
        o[i] = float(v);
    }
    return o;
}

std::vector<float> SynthTom(const TomP& tm, double tune, double dm, double tone, uint32_t sr) {
    size_t n = size_t((tm.decay * dm * 6 + 0.01) * sr);
    std::vector<float> o(n);
    Noise nz(51);
    Biquad lp;
    lp.LowPass(sr, 3000 * std::pow(2.0, tone), 0.7);
    double ph = 0;
    for (size_t i = 0; i < n; ++i) {
        double t = double(i) / sr;
        double f = (tm.f1 + (tm.f0 - tm.f1) * Env(t, 0.06)) * tune;
        ph += 2 * kPi * f / sr;
        double v = std::sin(ph) * Env(t, tm.decay * dm) + 0.15 * lp.Run(nz.Next()) * Env(t, 0.02);
        o[i] = float(v);
    }
    return o;
}

std::vector<float> SynthPerc(PercType type, double tune, double dm, double tone, uint32_t sr) {
    double dec = type == Shaker ? 0.06 : type == Cowbell ? 0.18 : type == Conga ? 0.22 : 0.05;
    size_t n = size_t((dec * dm * 6 + 0.02) * sr);
    std::vector<float> o(n);
    Noise nz(61);
    Biquad f1, f2;
    switch (type) {
        case Shaker: f1.HighPass(sr, 5500 * std::pow(2.0, tone) * std::sqrt(tune), 0.8); break;
        case Cowbell: f1.BandPass(sr, 2600 * std::pow(2.0, tone * 0.5), 1.2); break;
        case Snap: f1.BandPass(sr, 2800 * tune * std::pow(2.0, tone * 0.6), 1.0); f2.HighPass(sr, 1200, 0.7); break;
        default: f1.LowPass(sr, 4000 * std::pow(2.0, tone), 0.7); break;
    }
    Osc a, b;
    double ph = 0;
    for (size_t i = 0; i < n; ++i) {
        double t = double(i) / sr;
        double v = 0;
        switch (type) {
            case Shaker: {
                double att = std::min(1.0, t / 0.012);
                v = f1.Run(nz.Next()) * att * Env(t, dec * dm) * 1.5;
                break;
            }
            case Cowbell:
                v = f1.Run(0.6f * a.Square(540 * tune / sr) + 0.6f * b.Square(800 * tune / sr)) * Env(t, dec * dm) * 2.0;
                break;
            case Conga: {
                double f = (330 + 80 * Env(t, 0.01)) * tune;
                ph += 2 * kPi * f / sr;
                v = std::sin(ph) * Env(t, dec * dm) + 0.3 * f1.Run(nz.Next()) * Env(t, 0.006);
                break;
            }
            case Snap: {
                float w = nz.Next();
                v = (f1.Run(w) * 1.5 + 0.3 * f2.Run(w)) * Env(t, dec * dm);
                break;
            }
        }
        o[i] = float(v);
    }
    return o;
}

void Dust(std::vector<float>& d, double amount, uint32_t sr) {
    if (amount <= 0) return;
    Biquad lp;
    lp.LowPass(sr, 16000 - 9500 * amount, 0.7);
    double levels = std::pow(2.0, 16 - 6 * amount); // bit depth reduction
    int hold = 1 + int(amount * 2.0);              // mild sample-rate reduction
    float held = 0;
    for (size_t i = 0; i < d.size(); ++i) {
        if (i % hold == 0) held = float(std::round(d[i] * levels) / levels);
        d[i] = lp.Run(held);
    }
}

} // namespace

std::vector<float> RenderDrum(Style kitStyle, int drum, const DrumParams& p, uint32_t sr) {
    const Kit& k = GetKit(kitStyle);
    double tune = std::pow(2.0, p.tune / 12.0);
    double dm = std::clamp<double>(p.decay, 0.1, 6.0);
    double tone = std::clamp<double>(p.tone, -1.0, 1.0);
    std::vector<float> o;
    switch (drum) {
        case Kick: o = SynthKick(k.kick, tune, dm, tone, sr); break;
        case Snare: o = SynthSnare(k.snare, tune, dm, tone, sr); break;
        case Clap: o = SynthClap(k.clap, tune, dm, tone, sr); break;
        case HatClosed: o = SynthHat(k.hatC, tune, dm, tone, sr, 71); break;
        case HatOpen: o = SynthHat(k.hatO, tune, dm, tone, sr, 73); break;
        case Rim: o = SynthRim(k.rim, tune, dm, tone, sr); break;
        case Tom: o = SynthTom(k.tom, tune, dm, tone, sr); break;
        default: o = SynthPerc(k.perc, tune, dm, tone, sr); break;
    }
    if (k.sat > 1.0)
        for (float& v : o) v = float(std::tanh(v * k.sat) / std::tanh(k.sat));
    Dust(o, k.dust * (drum == HatClosed || drum == HatOpen ? 0.7 : 1.0), sr);
    // Trim the silent tail and normalize
    float peak = 0;
    for (float v : o) peak = std::max(peak, std::fabs(v));
    if (peak > 1e-6f) for (float& v : o) v /= peak;
    size_t end = o.size();
    while (end > 64 && std::fabs(o[end - 1]) < 2e-4f) --end;
    o.resize(end);
    size_t fade = std::min<size_t>(end, sr / 200);
    for (size_t i = 0; i < fade; ++i) o[end - 1 - i] *= float(i) / fade;
    return o;
}

} // namespace beat
