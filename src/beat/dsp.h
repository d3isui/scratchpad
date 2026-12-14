// Small DSP building blocks shared by the beat synths.
#pragma once
#include <cmath>
#include <cstdint>

namespace beat {

constexpr double kPi = 3.14159265358979323846;

inline float Clamp01(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
inline double MidiHz(double m) { return 440.0 * std::pow(2.0, (m - 69.0) / 12.0); }

struct Noise { // xorshift32 white noise, -1..1
    uint32_t s;
    explicit Noise(uint32_t seed = 0x9E3779B9u) : s(seed ? seed : 1) {}
    float Next() {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return float(int32_t(s)) * (1.0f / 2147483648.0f);
    }
    float Uni() { return 0.5f * (Next() + 1.0f); } // 0..1
};

struct Biquad { // RBJ cookbook, transposed direct form II
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void Set(double nb0, double nb1, double nb2, double a0, double na1, double na2) {
        b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0; a1 = na1 / a0; a2 = na2 / a0;
    }
    void LowPass(double sr, double f, double q) {
        f = std::fmin(f, sr * 0.45);
        double w = 2 * kPi * f / sr, al = std::sin(w) / (2 * q), c = std::cos(w);
        Set((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void HighPass(double sr, double f, double q) {
        f = std::fmin(f, sr * 0.45);
        double w = 2 * kPi * f / sr, al = std::sin(w) / (2 * q), c = std::cos(w);
        Set((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void BandPass(double sr, double f, double q) { // 0 dB peak
        f = std::fmin(f, sr * 0.45);
        double w = 2 * kPi * f / sr, al = std::sin(w) / (2 * q), c = std::cos(w);
        Set(al, 0, -al, 1 + al, -2 * c, 1 - al);
    }
    float Run(float x) {
        double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return float(y);
    }
};

// Zero-delay-feedback state variable filter (Simper). Stable under fast modulation.
struct Svf {
    double ic1 = 0, ic2 = 0;
    float LowPass(float x, double sr, double cutoff, double res) {
        cutoff = std::fmin(std::fmax(cutoff, 20.0), sr * 0.45);
        double g = std::tan(kPi * cutoff / sr);
        double k = 2.0 - 2.0 * std::fmin(res, 0.98);
        double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
        double v3 = x - ic2;
        double v1 = a1 * ic1 + a2 * v3;
        double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1;
        ic2 = 2 * v2 - ic2;
        return float(v2);
    }
};

inline double PolyBlep(double t, double dt) {
    if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
    if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
    return 0.0;
}

struct Osc { // band-limited saw / square, plain sine
    double phase = 0;
    float Saw(double inc) {
        double v = 2.0 * phase - 1.0 - PolyBlep(phase, inc);
        Advance(inc);
        return float(v);
    }
    float Square(double inc) {
        double v = (phase < 0.5 ? 1.0 : -1.0) + PolyBlep(phase, inc) - PolyBlep(std::fmod(phase + 0.5, 1.0), inc);
        Advance(inc);
        return float(v);
    }
    float Sine(double inc) {
        double v = std::sin(2 * kPi * phase);
        Advance(inc);
        return float(v);
    }
    void Advance(double inc) {
        phase += inc;
        if (phase >= 1.0) phase -= std::floor(phase);
    }
};

inline float SoftSat(float x) { return std::tanh(x); }

} // namespace beat
