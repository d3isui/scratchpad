// Headless engine test: runs scripted scratches through the real input + audio code
// and checks the output for NaNs, clicks and correct record motion.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "engine.h"
#include "input.h"
#include "miniaudio.h"
#include "sample.h"

namespace {
struct Result {
    bool ok = true;
    void Check(bool cond, const char* what) {
        std::printf("  [%s] %s\n", cond ? "PASS" : "FAIL", what);
        if (!cond) ok = false;
    }
};
} // namespace

int RunSelfTest(const char* wavOut) {
    const uint32_t sr = 48000, block = 256;
    AudioEngine eng;
    InputSystem in;
    auto ahh = SynthAhh(sr);
    auto tone = SynthTone(sr); // 2.5 s, long enough for the motor test
    auto beat = SynthBeat(sr, 90);
    eng.deckSample = tone.get();
    eng.beatSample = beat.get();
    std::vector<float> all, buf(block * 2);
    Result r;

    auto run = [&](double seconds, double& t) {
        int blocks = int(seconds * sr / block);
        for (int b = 0; b < blocks; ++b) {
            in.Update(t, double(block) / sr, eng);
            eng.Render(buf.data(), block);
            all.insert(all.end(), buf.begin(), buf.end());
            t += double(block) / sr;
        }
    };

    std::printf("ScratchPad engine self-test\n");
    double t = 0;

    // 1) Motor: one second of normal play should advance ~1 s of audio
    eng.motorStart = 0.01f;
    eng.motorOn = true;
    double p0 = eng.outPos.load();
    run(1.0, t);
    double adv = (eng.outPos.load() - p0) / sr;
    std::printf("  motor advanced %.3f s in 1.0 s\n", adv);
    r.Check(adv > 0.95 && adv < 1.01, "motor plays at normal speed");
    eng.motorOn = false;
    run(0.5, t);
    r.Check(std::fabs(eng.outVel.load()) < 1e-6, "motor brake stops the record");

    // 2) Circle-mode scratching driven by the simulated stick
    eng.deckSample = ahh.get();
    eng.Render(buf.data(), block);
    eng.seekPos = 0.3 * sr;
    eng.seekSeq.fetch_add(1);
    in.simulate = true;
    in.cfg.mode = ScratchMode::Circle;
    double mn = 1e18, mx = -1e18;
    float maxVel = 0, minVel = 0;
    int blocks = int(3.0 * sr / block);
    for (int b = 0; b < blocks; ++b) {
        in.Update(t, double(block) / sr, eng);
        eng.Render(buf.data(), block);
        all.insert(all.end(), buf.begin(), buf.end());
        t += double(block) / sr;
        double p = eng.outPos.load();
        mn = std::min(mn, p);
        mx = std::max(mx, p);
        maxVel = std::max(maxVel, eng.outVel.load());
        minVel = std::min(minVel, eng.outVel.load());
    }
    std::printf("  circle scratch: travel %.3f s, speed range %.2fx .. %.2fx\n", (mx - mn) / sr, minVel, maxVel);
    r.Check(maxVel > 0.5f && minVel < -0.5f, "record moves forward and backward");
    r.Check((mx - mn) / sr > 0.1 && (mx - mn) / sr < 1.0, "stroke length is sensible");
    in.simulate = false;
    in.Update(t, 0.001, eng); // stick released
    eng.Render(buf.data(), block);

    // 3) Position mode: a scripted 0.6-deflection push = 0.15 turns
    in.cfg.mode = ScratchMode::Position;
    in.holdTouch = true;
    in.Update(t, 0.001, eng);
    eng.Render(buf.data(), block);
    double before = eng.outPos.load();
    // feed the stick value directly by moving "hand" like the input system would
    double fpr = sr * 60.0 / eng.rpm.load();
    in.hand += 0.6 * in.cfg.posRange;
    eng.hand = in.hand;
    for (int b = 0; b < 40; ++b) { eng.Render(buf.data(), block); all.insert(all.end(), buf.begin(), buf.end()); }
    double moved = (eng.outPos.load() - before) / fpr;
    std::printf("  position push moved %.4f turns (expected 0.1500)\n", moved);
    r.Check(std::fabs(moved - 0.15) < 0.002, "record follows the hand exactly");
    in.holdTouch = false;

    // 4) Fader gate
    in.simulate = false;
    in.cfg.faderIdleOpen = true;
    in.keyCut = true;
    in.Update(t, 0.001, eng);
    r.Check(eng.faderGain.load() < 0.01f, "cut button closes the fader");
    in.keyCut = false;
    in.Update(t, 0.001, eng);
    r.Check(eng.faderGain.load() > 0.99f, "fader reopens");

    // 5) Beat + audio sanity
    eng.beatPlaying = true;
    run(1.0, t);
    bool finite = true;
    float peak = 0, maxStep = 0;
    for (size_t i = 0; i < all.size(); ++i) {
        if (!std::isfinite(all[i])) finite = false;
        peak = std::max(peak, std::fabs(all[i]));
        if (i >= 2) maxStep = std::max(maxStep, std::fabs(all[i] - all[i - 2]));
    }
    std::printf("  output peak %.3f, largest sample step %.3f\n", peak, maxStep);
    r.Check(finite, "no NaN/Inf in output");
    r.Check(peak > 0.05f && peak <= 1.0f, "output level in range");
    r.Check(maxStep < 1.0f, "no hard clicks");

    if (wavOut) {
        ma_encoder_config cfg = ma_encoder_config_init(ma_encoding_format_wav, ma_format_f32, 2, sr);
        ma_encoder enc;
        if (ma_encoder_init_file(wavOut, &cfg, &enc) == MA_SUCCESS) {
            ma_encoder_write_pcm_frames(&enc, all.data(), all.size() / 2, nullptr);
            ma_encoder_uninit(&enc);
            std::printf("  wrote %s (%.1f s)\n", wavOut, all.size() / 2.0 / sr);
        }
    }
    std::printf(r.ok ? "ALL TESTS PASSED\n" : "SOME TESTS FAILED\n");
    return r.ok ? 0 : 1;
}
