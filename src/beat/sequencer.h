// Real-time, sample-accurate beat sequencer with built-in synths and a small effects bus.
// The UI edits a Project and publishes immutable Snapshots; the audio thread only reads them.
#pragma once
#include <atomic>
#include <cstdint>
#include <vector>

#include "beat.h"
#include "dsp.h"

namespace beat {

struct DrumSound {
    const float* data = nullptr;
    uint32_t frames = 0;
    int stride = 1;    // 2 for interleaved stereo library samples (left channel used... mixed to mono)
    float rate = 1.0f; // playback speed (custom samples are tuned by resampling)
};

struct Snapshot {
    Project proj;
    DrumSound drums[kDrumTracks];
};

class Sequencer {
public:
    explicit Sequencer(uint32_t sampleRate);

    // Main thread
    void Publish(const Snapshot* s) { snap_.store(s, std::memory_order_release); }
    void Restart() { restartReq_.fetch_add(1); }
    void Audition(int track) { auditionMask_.fetch_or(1u << track); }
    void AuditionBass(int degree) { auditionBass_.store(degree + 1000); }
    // Plays any sound once (e.g. a file in the kit editor). `data` must outlive playback.
    void Preview(const float* data, uint32_t frames, int stride, float rate, float gain = 0.8f) {
        uint32_t n = previewSeq_.load(std::memory_order_relaxed) + 1;
        previewReq_[n & 3] = {data, frames, stride, rate, gain};
        previewSeq_.store(n, std::memory_order_release);
    }
    void StopPreview() { Preview(nullptr, 0, 1, 1.0f, 0.0f); }

    // Audio thread: overwrites `stereo` with `frames` frames
    void Render(float* stereo, uint32_t frames, bool playing);

    // Live state for the UI
    std::atomic<int> playStep{-1};
    std::atomic<int> playPattern{0};
    std::atomic<int> chainPos{0};
    std::atomic<float> flash[kTracks];
    std::atomic<uint32_t> loops{0};

private:
    struct DrumVoice {
        bool active = false;
        const float* data = nullptr;
        uint32_t frames = 0;
        int stride = 1;
        double pos = 0, rate = 1;
        float gl = 0, gr = 0, send = 0, fade = 1, fadeStep = 0;
        int track = 0;
    };
    struct Event {
        uint64_t time;
        int type; // 0 drum hit, 1 bass off, 2 keys off
        int a;    // drum index
        float vel;
    };
    struct BassVoice {
        bool gate = false;
        int stage = 3; // 0 attack, 1 decay/sustain, 3 idle/release
        double freq = 55, target = 55, t = 0;
        Osc o1, o2;
        Svf f;
        float amp = 0, fenv = 0, vel = 0;
    };
    struct KeyVoice {
        bool active = false, released = false;
        double freq = 220, t = 0;
        double pc = 0, pm = 0;
        Osc s[3];
        Svf f;
        float amp = 0, vel = 0, pan = 0;
    };
    struct Comb {
        std::vector<float> buf;
        size_t i = 0;
        float store = 0;
        float Run(float x, float fb, float damp) {
            float y = buf[i];
            store = y * (1 - damp) + store * damp;
            buf[i] = x + store * fb;
            if (++i >= buf.size()) i = 0;
            return y;
        }
    };
    struct Allpass {
        std::vector<float> buf;
        size_t i = 0;
        float Run(float x) {
            float b = buf[i];
            float y = -x + b;
            buf[i] = x + b * 0.5f;
            if (++i >= buf.size()) i = 0;
            return y;
        }
    };

    void TriggerStep(const Snapshot& s, const Pattern& pt, int step, double stepFrames);
    void PlayDrum(const Snapshot& s, int d, float vel);
    void BassOn(const Project& p, int degree, float vel, bool slide);
    void KeysOn(const Project& p, const ChordSlot& c, float vel);
    void KeysOff();
    float RenderBass(const Project& p);
    void RenderKeys(const Project& p, float& l, float& r);
    void AdvancePattern(const Project& p);

    uint32_t sr_;
    std::atomic<const Snapshot*> snap_{nullptr};
    std::atomic<uint32_t> restartReq_{0};
    uint32_t seenRestart_ = 0;
    std::atomic<uint32_t> auditionMask_{0};
    std::atomic<int> auditionBass_{0};
    struct PreviewReq { const float* data; uint32_t frames; int stride; float rate, gain; };
    PreviewReq previewReq_[4] = {};
    std::atomic<uint32_t> previewSeq_{0};
    uint32_t seenPreview_ = 0;
    DrumVoice preview_;

    // Transport
    bool running_ = false;
    double stepPos_ = 0;   // position in steps within the current pattern
    int nextStep_ = 0;
    int pattern_ = 0;
    int chainIdx_ = 0;
    uint64_t now_ = 0;     // frames rendered
    Noise rng_{0xC0FFEEu};

    std::vector<Event> events_;
    DrumVoice drums_[48];
    BassVoice bass_;
    KeyVoice keys_[16];
    std::vector<int> chordTmp_;
    double lfo_ = 0;

    // FX
    Comb combL_[4], combR_[4];
    Allpass apL_[2], apR_[2];
    Biquad filtL_, filtR_;
    float lastFilter_ = 99;
    float compEnv_ = 0;
    float crackleEnv_ = 0;
    Biquad hissLp_;
    float trackGain_[kTracks];
};

} // namespace beat
