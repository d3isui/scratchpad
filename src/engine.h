#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "sample.h"

namespace beat { class Sequencer; }

// Lock-free single-producer/single-consumer float ring (audio thread -> recorder).
class FloatRing {
public:
    explicit FloatRing(size_t capacityPow2 = 1u << 21) : buf_(capacityPow2), mask_(capacityPow2 - 1) {}
    size_t Push(const float* src, size_t n) {
        size_t w = write_.load(std::memory_order_relaxed), r = read_.load(std::memory_order_acquire);
        size_t space = buf_.size() - (w - r);
        n = n < space ? n : space;
        for (size_t i = 0; i < n; ++i) buf_[(w + i) & mask_] = src[i];
        write_.store(w + n, std::memory_order_release);
        return n;
    }
    size_t Pop(float* dst, size_t n) {
        size_t r = read_.load(std::memory_order_relaxed), w = write_.load(std::memory_order_acquire);
        size_t avail = w - r;
        n = n < avail ? n : avail;
        for (size_t i = 0; i < n; ++i) dst[i] = buf_[(r + i) & mask_];
        read_.store(r + n, std::memory_order_release);
        return n;
    }
    void Clear() { read_.store(write_.load()); }
private:
    std::vector<float> buf_;
    size_t mask_;
    std::atomic<size_t> write_{0}, read_{0};
};

struct AudioDeviceInfo {
    std::string name;
    int index = -1; // -1 = system default
};

// The scratch engine: one turntable deck + one looping beat, rendered on the audio thread.
// The UI/input thread only talks to it through atomics.
class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();

    // Device control (UI thread)
    bool Start(int deviceIndex, uint32_t periodFrames); // deviceIndex -1 = default
    void Stop();
    std::vector<AudioDeviceInfo> ListDevices();
    bool Running() const { return running_; }
    std::string DeviceName() const { return deviceName_; }
    uint32_t PeriodFrames() const { return period_; }
    bool IsNullBackend() const { return nullBackend_; }
    uint32_t SampleRate() const { return sampleRate; }

    // Rendering (audio thread, or the self-test calling it directly)
    void Render(float* out, uint32_t frames);

    // ---- Controls (written by UI/input thread) ----
    std::atomic<Sample*> deckSample{nullptr};
    std::atomic<Sample*> beatSample{nullptr};
    std::atomic<bool> touch{false};      // hand on the record
    std::atomic<double> hand{0.0};       // accumulated hand rotation, in platter revolutions
    std::atomic<double> touchBase{0.0};  // value of `hand` at the moment the touch began
    std::atomic<float> faderGain{1.0f};  // 0..1 scratch channel gate from the crossfader
    std::atomic<bool> motorOn{false};
    std::atomic<float> pitch{1.0f};      // motor speed multiplier
    std::atomic<float> rpm{33.333f};
    std::atomic<float> motorStart{0.12f}; // seconds 0 -> full speed
    std::atomic<float> motorStop{0.35f};  // seconds full speed -> 0
    std::atomic<float> response{70.0f};   // Hz, how tightly the record follows the hand
    std::atomic<float> deckVol{0.9f};
    std::atomic<float> beatVol{0.6f};
    std::atomic<float> masterVol{0.85f};
    std::atomic<bool> beatPlaying{false};
    std::atomic<beat::Sequencer*> sequencer{nullptr}; // Beat Lab
    std::atomic<bool> useSequencer{false};             // beat comes from Beat Lab instead of a sample loop
    std::atomic<uint32_t> seekSeq{0};     // bump to request a deck seek
    std::atomic<double> seekPos{0.0};     // frames
    std::atomic<uint32_t> beatRestartSeq{0};
    std::atomic<bool> loopDeck{false};    // wrap at the sample ends instead of stopping
    std::atomic<float> faderRampMs{0.6f}; // fader gate smoothing
    std::atomic<bool> limiter{true};      // soft-clip the master instead of hard clipping
    std::atomic<bool> recording{false};
    FloatRing recordRing;

    // ---- State published by the audio thread ----
    std::atomic<double> outPos{0.0};     // deck playhead, frames
    std::atomic<float> outVel{0.0f};     // deck speed, 1.0 = normal
    std::atomic<float> outGain{1.0f};    // smoothed fader gain actually applied
    std::atomic<float> outPeakL{0.0f}, outPeakR{0.0f};
    std::atomic<double> outBeatPos{0.0};
    std::atomic<uint64_t> renderedFrames{0};
    std::atomic<uint32_t> recordDropped{0};

    uint32_t sampleRate = 48000;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    bool running_ = false;
    bool nullBackend_ = false;
    std::string deviceName_;
    uint32_t period_ = 0;

    // Audio-thread-only deck state
    Sample* curDeck_ = nullptr;
    Sample* curBeat_ = nullptr;
    double pos_ = 0.0, vel_ = 0.0;
    bool touched_ = false;
    double handBase_ = 0.0, posAtTouch_ = 0.0, lastTarget_ = 0.0;
    uint32_t seenSeek_ = 0, seenBeatRestart_ = 0;
    double gain_ = 1.0;
    double dcX_[2] = {0, 0}, dcY_[2] = {0, 0};
    double lp1_[2] = {0, 0}, lp2_[2] = {0, 0};
    double beatPos_ = 0.0;
    std::vector<float> seqBuf_;
};
