// Headless engine test: runs scripted scratches through the real input + audio code
// and checks the output for NaNs, clicks and correct record motion.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

#include "engine.h"
#include "input.h"
#include "midi_turntable.h"
#include "kits.h"
#include "beat/beat.h"
#include "beat/sequencer.h"
#include "beat/studio.h"
#include "miniaudio.h"
#include "sample.h"

namespace {
// Minimal 16-bit mono WAV writer for test files
bool WriteTestWav(const std::string& path, const std::vector<float>& x, uint32_t sr) {
    std::vector<uint8_t> b(44 + x.size() * 2);
    auto u32 = [&](size_t o, uint32_t v) { for (int i = 0; i < 4; ++i) b[o + i] = uint8_t(v >> (8 * i)); };
    auto u16 = [&](size_t o, uint16_t v) { b[o] = uint8_t(v); b[o + 1] = uint8_t(v >> 8); };
    std::memcpy(&b[0], "RIFF", 4); u32(4, uint32_t(36 + x.size() * 2)); std::memcpy(&b[8], "WAVEfmt ", 8);
    u32(16, 16); u16(20, 1); u16(22, 1); u32(24, sr); u32(28, sr * 2); u16(32, 2); u16(34, 16);
    std::memcpy(&b[36], "data", 4); u32(40, uint32_t(x.size() * 2));
    for (size_t i = 0; i < x.size(); ++i) {
        int v = int(std::lround(std::clamp(x[i], -1.0f, 1.0f) * 32767));
        u16(44 + i * 2, uint16_t(int16_t(v)));
    }
    std::string dir = path.substr(0, path.find_last_of("/\\"));
    SDL_CreateDirectory(dir.c_str());
    return SDL_SaveFile(path.c_str(), b.data(), b.size());
}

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

    // 5) Hardware turntable over MIDI: one platter turn = one record turn
    {
        MidiTurntable tt;
        in.turntable = &tt;
        in.simulate = false;
        in.holdTouch = false;
        in.cfg.tt = TurntableConfig();
        eng.deckSample = tone.get();
        eng.motorOn = false;
        eng.Render(buf.data(), block);
        eng.seekPos = 0.2 * sr;
        eng.seekSeq.fetch_add(1);
        in.Update(t, 0.001, eng);
        eng.Render(buf.data(), block);
        const double fpr2 = sr * 60.0 / eng.rpm.load();
        double start = eng.outPos.load();
        bool touchedWhileMoving = true;
        // 500 ms of 8 steps/ms = 4000 steps = one turn of a 1000 P/R encoder
        double frameAcc = 0;
        for (int ms = 0; ms < 500; ++ms) {
            unsigned char cc[3] = {0xB0, 0x10, 64 + 8};
            tt.HandleMessage(cc, 3, t);
            in.Update(t, 0.001, eng);
            touchedWhileMoving = touchedWhileMoving && in.touched;
            frameAcc += sr / 1000.0;
            while (frameAcc >= block) { eng.Render(buf.data(), block); all.insert(all.end(), buf.begin(), buf.end()); frameAcc -= block; }
            t += 0.001;
        }
        for (int b = 0; b < 4; ++b) { in.Update(t, 0.001, eng); eng.Render(buf.data(), block); t += double(block) / sr; }
        double turns = (eng.outPos.load() - start) / fpr2;
        std::printf("  turntable: 4000 steps moved the record %.4f turns\n", turns);
        r.Check(touchedWhileMoving, "turning the platter grabs the record");
        r.Check(std::fabs(turns - 1.0) < 0.002, "platter is 1:1 with the record");
        for (int b = 0; b < 30; ++b) { in.Update(t, 0.005, eng); t += 0.005; }
        r.Check(!in.touched, "record is released once the platter stops (auto-touch)");

        unsigned char lsb[3] = {0xB0, 0x27, 0}, msbHi[3] = {0xB0, 0x07, 127}, msbLo[3] = {0xB0, 0x07, 0};
        in.cfg.faderIdleOpen = true;
        tt.HandleMessage(lsb, 3, t); tt.HandleMessage(msbHi, 3, t); in.Update(t, 0.001, eng);
        r.Check(eng.faderGain.load() < 0.01f, "turntable fader cuts the sound");
        tt.HandleMessage(lsb, 3, t); tt.HandleMessage(msbLo, 3, t); in.Update(t, 0.001, eng);
        r.Check(eng.faderGain.load() > 0.99f, "turntable fader opens the sound");

        unsigned char handOn[3] = {0x90, 0x34, 127}, handOff[3] = {0x90, 0x34, 0}, play[3] = {0x90, 0x30, 127};
        tt.HandleMessage(handOn, 3, t); in.Update(t, 0.001, eng);
        r.Check(in.touched, "P1 holds the record while the platter is still");
        tt.HandleMessage(handOff, 3, t); in.Update(t, 0.001, eng);
        r.Check(!in.touched, "releasing P1 lets go");
        tt.TakePresses(); // discard the P1 press from above
        tt.HandleMessage(play, 3, t);
        auto presses = tt.TakePresses();
        r.Check(presses.size() == 1 && presses[0] == 0 && in.cfg.tt.buttons[0] == int(Bind::Motor),
                "K1 press is reported (mapped to motor start/stop)");

        // Phone (ScratchPad Touch): hello sets the resolution, the touch note holds the record
        const unsigned char hello[] = {0xF0, 0x7D, 'S', 'P', 'T', 1, 0, 0x08, 0x00, 'P', 'h', 'o', 'n', 'e', 0xF7}; // 1024
        tt.HandleMessage(hello, sizeof hello, t);
        unsigned char touchOn[3] = {0x90, kTurntableTouchNote, 127}, touchOff[3] = {0x80, kTurntableTouchNote, 0};
        tt.HandleMessage(touchOn, 3, t);
        for (int b = 0; b < 40; ++b) { in.Update(t, 0.005, eng); t += 0.005; }
        bool heldStill = in.touched;
        double h0 = in.hand;
        for (int i = 0; i < 16; ++i) { unsigned char cc[3] = {0xB0, 0x10, 64 + 32}; tt.HandleMessage(cc, 3, t); } // 512 counts
        in.Update(t, 0.001, eng);
        double moved = in.hand - h0;
        tt.HandleMessage(touchOff, 3, t);
        for (int b = 0; b < 40; ++b) { in.Update(t, 0.005, eng); t += 0.005; }
        r.Check(tt.announcedCpr.load() == 1024 && tt.DeviceName() == "Phone" && std::fabs(moved - 0.5) < 1e-9,
                "phone hello sets the platter resolution");
        r.Check(heldStill && !in.touched, "phone touch note holds and releases the record");
        in.turntable = nullptr;
        eng.deckSample = ahh.get();
    }

    // 6) Beat + audio sanity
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

    // 7) Beat Lab
    {
        using namespace beat;
        // Generator: every style yields a complete pattern
        bool allStyles = true;
        for (int st = 0; st < int(Style::Count); ++st) {
            Project gp;
            std::mt19937 grng(100 + st);
            Generate(gp, 0, Style(st), GenPart::All, grng, true);
            const Pattern& pt = gp.patterns[0];
            int kicks = 0, bassNotes = 0, keyHits = 0;
            for (int k = 0; k < pt.length; ++k) {
                kicks += pt.drums[Kick][k].vel > 0;
                bassNotes += pt.bass[k].on;
                keyHits += pt.keys[k].on;
            }
            bool ok = kicks > 0 && bassNotes > 0 && keyHits > 0 && pt.chords[0].degree > 0;
            if (!ok) std::printf("  style %s: kicks %d bass %d keys %d\n", StyleName(Style(st)), kicks, bassNotes, keyHits);
            allStyles = allStyles && ok;
        }
        r.Check(allStyles, "generator builds drums, bass, chords and keys for all 5 styles");

        // Save / load round trip
        Project dp = DefaultProject();
        dp.drums[2].sample = "builtin:Horn stab (synth)";
        dp.patterns[3].bass[5] = {true, true, true, -3, 77};
        std::string text = Serialize(dp), err;
        Project back;
        bool parsed = Deserialize(text, back, err);
        r.Check(parsed && Serialize(back) == text, "beat files save and load without changes");

        // Sample-accurate timing with an impulse "drum"
        const uint32_t sr2 = 48000;
        static float impulse[64] = {1.0f};
        auto onsets = [&](Snapshot& snap, uint32_t frames) {
            Sequencer sq(sr2);
            sq.Publish(&snap);
            std::vector<float> o(size_t(frames) * 2);
            for (uint32_t done = 0; done < frames; done += 256) sq.Render(o.data() + size_t(done) * 2, std::min(256u, frames - done), true);
            std::vector<uint32_t> on;
            for (uint32_t k = 0; k < frames; ++k)
                if (std::fabs(o[size_t(k) * 2]) > 0.05f && (on.empty() || k - on.back() > 100)) on.push_back(k);
            return on;
        };
        Snapshot snap;
        Project& tp = snap.proj;
        tp.bpm = 120; tp.swing = 0.5f; tp.humanize = 0; tp.drive = 0; tp.glue = 0; tp.crackle = 0; tp.filter = 0; tp.master = 1;
        for (int d = 0; d < kDrumTracks; ++d) { tp.drums[d].send = 0; tp.drums[d].pan = 0; snap.drums[d] = {impulse, 64, 1, 1.0f}; }
        Pattern& t0 = tp.patterns[0];
        t0.length = 16;
        t0.drums[Kick][0] = {127, 100, 1};
        t0.drums[Kick][8] = {127, 100, 1};
        t0.drums[Snare][5] = {127, 100, 1};  // swung step
        t0.drums[Snare][12] = {127, 100, 2}; // roll of 2
        t0.drums[Rim][14] = {127, 0, 1};     // 0% chance: never plays
        const uint32_t step = 6000;          // 48 kHz, 120 BPM, 16th notes
        auto on = onsets(snap, 16 * step);
        std::vector<uint32_t> want = {0, 5 * step, 8 * step, 12 * step, 12 * step + step / 2};
        r.Check(on == want, "steps land on the exact sample (incl. roll, 0% chance skipped)");
        tp.swing = 0.6f;
        on = onsets(snap, 16 * step);
        uint32_t swung = uint32_t(4 * step + 1.2 * step);
        r.Check(on.size() == 5 && on[1] >= swung && on[1] <= swung + 1, "swing delays the off-beat 16ths");
        tp.swing = 0.5f;

        // Chain A -> B
        Pattern& t1 = tp.patterns[1];
        t1.length = 16;
        t1.drums[Kick][4] = {127, 100, 1};
        tp.chainOn = true; tp.chainLen = 2; tp.chain[0] = 0; tp.chain[1] = 1;
        on = onsets(snap, 32 * step);
        r.Check(on.size() == 6 && on[5] == 16 * step + 4 * step, "chain plays pattern B after A");
        tp.chainOn = false;

        // Synths make sound
        Pattern& t2 = tp.patterns[2];
        t2.length = 16;
        t2.bass[0] = {true, true, false, 0, 110};
        t2.bass[1] = {false, false, false, 0, 110};
        t2.keys[0] = {true, false, 100};
        t2.chords[0] = {1, 1};
        tp.current = 2;
        for (int bs = 0; bs < int(BassSound::Count); ++bs)
            for (int ks = 0; ks < int(KeysSound::Count); ++ks) {
                tp.bass.sound = BassSound(bs);
                tp.keys.sound = KeysSound(ks);
                Sequencer sq(sr2);
                sq.Publish(&snap);
                std::vector<float> o(4800 * 2);
                sq.Render(o.data(), 4800, true);
                double e = 0;
                bool fin = true;
                for (float v : o) { e += v * v; fin = fin && std::isfinite(v); }
                if (!(e > 1.0 && fin)) { r.Check(false, "bass/keys synths produce sound"); bs = 99; break; }
            }
        r.Check(true, "every bass and keys sound renders");

        // Studio: publish, export a seamless loop, undo
        BeatStudio studio(sr2);
        studio.proj = DefaultProject();
        studio.MarkDirty();
        studio.Publish(nullptr);
        std::string e2;
        auto loop = studio.RenderLoop(e2);
        double stepF = sr2 * 60.0 / (studio.proj.bpm * 4.0);
        bool exact = loop && loop->frames == uint32_t(std::llround(studio.proj.patterns[0].length * stepF));
        float lpeak = 0;
        if (loop) for (float v : loop->data) lpeak = std::max(lpeak, std::fabs(v));
        std::printf("  exported loop: %u frames, peak %.2f\n", loop ? loop->frames : 0, lpeak);
        r.Check(exact && lpeak > 0.1f && lpeak <= 0.981f, "exported loop is exactly one pattern long");
        studio.Checkpoint();
        studio.proj.bpm = 133;
        studio.Undo();
        bool undone = studio.proj.bpm != 133;
        studio.Redo();
        r.Check(undone && studio.proj.bpm == 133, "undo / redo");
    }

    // ------------------------------------------------------------------
    // Drum kits
    // ------------------------------------------------------------------
    std::printf("Drum kit tests\n");
    {
        using namespace beat;
        struct G { const char* n; int slot; } guesses[] = {
            {"Kicks/Kick 01.wav", Kick}, {"BD_808_long.wav", Kick}, {"Snares/SD Crack.wav", Snare},
            {"snare_tight.wav", Snare}, {"Clap 3.wav", Clap}, {"hh_closed_01.wav", HatClosed},
            {"Hats/HiHat 2.wav", HatClosed}, {"Hats/OH Long.wav", HatOpen}, {"Open Hat.wav", HatOpen},
            {"Rimshot.wav", Rim}, {"Toms/Low Tom.wav", Tom}, {"Perc/Shaker.wav", Perc},
            {"FX/riser.wav", Perc}, {"pad C minor.wav", -1}};
        bool allGuess = true;
        for (auto& g : guesses) {
            int got = KitManager::GuessSlot(g.n);
            if (got != g.slot) { std::printf("  '%s' -> %d (want %d)\n", g.n, got, g.slot); allGuess = false; }
        }
        r.Check(allGuess, "file names map to the right drum tracks");

        // A folder of drum one-shots, like a downloaded pack
        const char* tmpEnv = SDL_getenv("TEMP") ? SDL_getenv("TEMP") : SDL_getenv("TMPDIR") ? SDL_getenv("TMPDIR") : "/tmp";
        std::string root = JoinPath(tmpEnv, "scratchpad-kittest-" + std::to_string(SDL_GetTicksNS() % 1000000007ull));
        std::string pack = JoinPath(root, "Test Pack");
        const uint32_t ksr = 44100;
        std::mt19937 rng(3);
        std::uniform_real_distribution<float> U(-1, 1);
        auto tone = [&](double f, double secs, double dec) {
            std::vector<float> v(size_t(secs * ksr));
            for (size_t i = 0; i < v.size(); ++i) v[i] = float(0.8 * std::sin(2 * 3.14159265 * f * i / ksr) * std::exp(-double(i) / ksr * dec));
            return v;
        };
        auto noise = [&](double secs, double dec) {
            std::vector<float> v(size_t(secs * ksr));
            for (size_t i = 0; i < v.size(); ++i) v[i] = float(0.6 * U(rng) * std::exp(-double(i) / ksr * dec));
            return v;
        };
        bool wrote = WriteTestWav(JoinPath(pack, "Kicks/Kick 01.wav"), tone(60, 0.5, 6), ksr) &&
                     WriteTestWav(JoinPath(pack, "Kicks/Kick 02.wav"), tone(55, 0.5, 6), ksr) &&
                     WriteTestWav(JoinPath(pack, "Snares/SD Crack.wav"), noise(0.3, 12), ksr) &&
                     WriteTestWav(JoinPath(pack, "Hats/HH 1.wav"), noise(0.1, 40), ksr) &&
                     WriteTestWav(JoinPath(pack, "Hats/OH.wav"), noise(0.6, 5), ksr) &&
                     WriteTestWav(JoinPath(pack, "Clap.wav"), noise(0.4, 15), ksr) &&
                     WriteTestWav(JoinPath(pack, "pad.wav"), tone(220, 1.0, 1), ksr);
        SDL_SaveFile(JoinPath(pack, "readme.txt").c_str(), "hi", 2);
        auto cands = KitManager::ScanFolder(pack);
        int picks[kDrumTracks];
        KitManager::AutoMap(cands, picks);
        auto pickName = [&](int s) { return picks[s] >= 0 ? cands[picks[s]].rel : std::string("-"); };
        r.Check(wrote && cands.size() == 7, "kit import finds every audio file in the folder tree (and skips others)");
        r.Check(pickName(Kick) == "Kicks/Kick 01.wav" && pickName(Snare) == "Snares/SD Crack.wav" &&
                    pickName(HatClosed) == "Hats/HH 1.wav" && pickName(HatOpen) == "Hats/OH.wav" &&
                    pickName(Clap) == "Clap.wav" && pickName(Rim) == "-" && pickName(Perc) == "pad.wav",
                "auto-mapping picks one sound per track");

        KitManager km;
        km.Scan(JoinPath(root, "kits"));
        std::string paths[kDrumTracks], err;
        for (int s = 0; s < kDrumTracks; ++s) paths[s] = picks[s] >= 0 ? cands[picks[s]].path : "";
        std::vector<std::string> extra;
        for (auto& c : cands) extra.push_back(c.path);
        bool inst = km.Install("Test Kit", paths, extra, err);
        const KitInfo* k = km.Find("Test Kit");
        r.Check(inst && k && k->files.size() == 7 && k->slots[Kick] == "Kick 01.wav" && k->slots[Rim].empty(),
                "kit installs as a self-contained folder");

        // The kit plays through Beat Lab
        BeatStudio studio(sr);
        studio.proj = DefaultProject();
        studio.proj.kit = "Test Kit";
        auto lookup = [&](const std::string& key) -> const Sample* {
            const KitInfo* kk = km.Find(studio.proj.kit);
            if (key.rfind("kit:", 0) == 0 && kk) {
                int t = std::atoi(key.c_str() + 4);
                return kk->slots[t].empty() ? nullptr : km.GetSample(JoinPath(kk->dir, kk->slots[t]), sr);
            }
            if (key.rfind("kitfile:", 0) == 0 && kk) return km.GetSample(JoinPath(kk->dir, key.substr(8)), sr);
            if (key.rfind("file:", 0) == 0) return km.GetSample(key.substr(5), sr);
            return nullptr;
        };
        for (auto& d : studio.proj.drums) { d.decay = 1; d.tone = 0; d.tune = 0; }
        studio.MarkDirty();
        studio.Publish(lookup);
        const Snapshot* snap = studio.Latest();
        const Sample* kickS = lookup("kit:0");
        bool usesKit = snap && kickS && snap->drums[Kick].frames == kickS->frames && std::fabs(snap->drums[Kick].rate - 1.0f) < 1e-4f;
        // Rim has no kit sound, so it stays synthesized
        bool rimSynth = snap && snap->drums[Rim].frames > 0 && snap->drums[Rim].frames != snap->drums[Kick].frames;
        r.Check(usesKit && rimSynth, "kit sounds replace the synth per track, empty slots stay synth");

        // Decay shortens, tone darkens
        uint32_t fullLen = snap ? snap->drums[HatOpen].frames : 0;
        auto hfEnergy = [](const float* d, uint32_t n) {
            double e = 0;
            for (uint32_t i = 1; i < n; ++i) e += double(d[i] - d[i - 1]) * (d[i] - d[i - 1]);
            return e;
        };
        double hfBefore = snap ? hfEnergy(snap->drums[HatOpen].data, fullLen) : 0;
        studio.proj.drums[HatOpen].decay = 0.4f;
        studio.proj.drums[HatOpen].tone = -0.8f;
        studio.proj.drums[Kick].tune = 12;
        studio.MarkDirty();
        studio.Publish(lookup);
        snap = studio.Latest();
        bool shorter = snap && snap->drums[HatOpen].frames < fullLen * 0.75;
        bool darker = snap && hfEnergy(snap->drums[HatOpen].data, snap->drums[HatOpen].frames) < hfBefore * 0.2;
        bool tuned = snap && std::fabs(snap->drums[Kick].rate - 2.0f) < 1e-3f;
        r.Check(shorter && darker && tuned, "decay, tone and tune work on samples");

        // Rendering with the kit is clean
        std::string e3;
        auto loop = studio.RenderLoop(e3);
        float pk = 0;
        bool fin = loop != nullptr;
        if (loop) for (float v : loop->data) { pk = std::max(pk, std::fabs(v)); fin = fin && std::isfinite(v); }
        r.Check(fin && pk > 0.05f && pk <= 0.99f, "a beat with a sample kit renders cleanly");

        // Portable beats: save with a bundle, then open on a "different computer" without the kit
        studio.proj.drums[Perc].sample = "file:" + JoinPath(pack, "pad.wav");
        std::string beatFile = JoinPath(root, "share/My Beat.spbeat");
        SDL_CreateDirectory(JoinPath(root, "share").c_str());
        std::string text = Serialize(studio.proj);
        SDL_SaveFile(beatFile.c_str(), text.data(), text.size());
        std::string bdir = KitManager::BundleDirFor(beatFile);
        bool bundled = km.WriteBundle(studio.proj, bdir, err);
        SDL_PathInfo pi;
        bundled = bundled && SDL_GetPathInfo(JoinPath(bdir, "kit.spkit").c_str(), &pi) && SDL_GetPathInfo(JoinPath(bdir, "pad.wav").c_str(), &pi);
        RemoveDirRecursive(pack); // the original pack is gone on the other computer
        KitManager other;
        other.Scan(JoinPath(root, "kits-other"));
        Project opened;
        std::string perr;
        bool parsed = Deserialize(text, opened, perr);
        std::string msg = other.ResolveBundle(opened, bdir, nullptr);
        const KitInfo* ok2 = other.Find("Test Kit");
        bool relinked = opened.drums[Perc].sample == "file:" + JoinPath(bdir, "pad.wav");
        std::printf("  bundle: %s\n", msg.c_str());
        r.Check(bundled && parsed && opened.kit == "Test Kit" && ok2 && ok2->slots[Kick] == "Kick 01.wav" && relinked,
                "shared beats bring their kit and sounds along");

        bool removed = km.Remove("Test Kit", err) && !km.Find("Test Kit");
        r.Check(removed, "kits can be deleted");
        RemoveDirRecursive(root);
    }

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

// Renders two passes of a generated beat in every style into one WAV (for listening checks).
int RenderStyleDemo(const char* wavOut) {
    using namespace beat;
    const uint32_t sr = 48000;
    std::vector<float> all;
    for (int st = 0; st < int(Style::Count); ++st) {
        BeatStudio studio(sr);
        std::mt19937 rng(SDL_getenv("SCRATCHPAD_SEED") ? SDL_atoi(SDL_getenv("SCRATCHPAD_SEED")) + st : 7 + st);
        Generate(studio.proj, 0, Style(st), GenPart::All, rng, true);
        studio.MarkDirty();
        studio.Publish(nullptr);
        std::string err;
        auto loop = studio.RenderLoop(err);
        if (!loop) return 1;
        double e = 0;
        float peak = 0;
        for (float v : loop->data) { e += double(v) * v; peak = std::max(peak, std::fabs(v)); }
        double rmsDb = 10 * std::log10(e / loop->data.size() + 1e-12);
        std::printf("%-9s %5.1f BPM %-3s %-14s loop %.2fs  raw peak %.2f  RMS %.1f dBFS\n", StyleName(Style(st)), studio.proj.bpm,
                    KeyName(studio.proj.key), ScaleName(studio.proj.scale), loop->Seconds(), studio.lastRawPeak, rmsDb);
        if (SDL_getenv("SCRATCHPAD_TRACK_LEVELS")) { // per-track RMS by soloing
            for (int t = 0; t < kTracks; ++t) {
                BeatStudio solo(sr);
                solo.proj = studio.proj;
                solo.proj.solo[t] = true;
                solo.MarkDirty();
                solo.Publish(nullptr);
                auto l2 = solo.RenderLoop(err);
                double e2 = 0;
                float pk = 0;
                for (float v : l2->data) { e2 += double(v) * v; pk = std::max(pk, std::fabs(v)); }
                if (pk > 0.02f)
                    std::printf("    %-10s RMS %6.1f dB  peak %6.1f dB\n", TrackName(t), 10 * std::log10(e2 / l2->data.size() + 1e-12),
                                20 * std::log10(pk + 1e-9));
            }
        }
        for (int rep = 0; rep < 2; ++rep) all.insert(all.end(), loop->data.begin(), loop->data.end());
        all.insert(all.end(), sr / 2 * 2, 0.0f);
    }
    ma_encoder_config cfg = ma_encoder_config_init(ma_encoding_format_wav, ma_format_f32, 2, sr);
    ma_encoder enc;
    if (ma_encoder_init_file(wavOut, &cfg, &enc) != MA_SUCCESS) return 1;
    ma_encoder_write_pcm_frames(&enc, all.data(), all.size() / 2, nullptr);
    ma_encoder_uninit(&enc);
    return 0;
}
