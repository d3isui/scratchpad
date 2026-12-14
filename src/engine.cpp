#include "engine.h"

#include <algorithm>
#include <cmath>

#include "beat/sequencer.h"
#include "miniaudio.h"

static constexpr double kPi = 3.14159265358979323846;

struct AudioEngine::Impl {
    ma_context ctx{};
    bool ctxOk = false;
    ma_device dev{};
    bool devOk = false;
    std::vector<ma_device_id> ids;
    std::vector<std::string> names;

    void Refresh() {
        ids.clear();
        names.clear();
        if (!ctxOk) return;
        ma_device_info* play = nullptr;
        ma_uint32 nPlay = 0;
        if (ma_context_get_devices(&ctx, &play, &nPlay, nullptr, nullptr) != MA_SUCCESS) return;
        for (ma_uint32 i = 0; i < nPlay; ++i) {
            ids.push_back(play[i].id);
            names.emplace_back(play[i].name);
        }
    }
};

static void DataCallback(ma_device* d, void* out, const void*, ma_uint32 frames) {
    static_cast<AudioEngine*>(d->pUserData)->Render(static_cast<float*>(out), frames);
}

AudioEngine::AudioEngine() : impl_(std::make_unique<Impl>()) { seqBuf_.resize(8192 * 2); }

AudioEngine::~AudioEngine() {
    Stop();
    if (impl_->ctxOk) ma_context_uninit(&impl_->ctx);
}

std::vector<AudioDeviceInfo> AudioEngine::ListDevices() {
    if (!impl_->ctxOk && ma_context_init(nullptr, 0, nullptr, &impl_->ctx) == MA_SUCCESS) impl_->ctxOk = true;
    impl_->Refresh();
    std::vector<AudioDeviceInfo> v;
    for (size_t i = 0; i < impl_->names.size(); ++i) v.push_back({impl_->names[i], int(i)});
    return v;
}

bool AudioEngine::Start(int deviceIndex, uint32_t periodFrames) {
    Stop();
    if (!impl_->ctxOk && ma_context_init(nullptr, 0, nullptr, &impl_->ctx) == MA_SUCCESS) impl_->ctxOk = true;
    impl_->Refresh();

    auto tryInit = [&](bool useId) -> bool {
        ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
        cfg.playback.format = ma_format_f32;
        cfg.playback.channels = 2;
        cfg.sampleRate = sampleRate; // fixed; miniaudio converts if the hardware differs
        cfg.periodSizeInFrames = periodFrames;
        cfg.performanceProfile = ma_performance_profile_low_latency;
        cfg.dataCallback = DataCallback;
        cfg.pUserData = this;
        if (useId && deviceIndex >= 0 && deviceIndex < (int)impl_->ids.size())
            cfg.playback.pDeviceID = &impl_->ids[deviceIndex];
        return ma_device_init(impl_->ctxOk ? &impl_->ctx : nullptr, &cfg, &impl_->dev) == MA_SUCCESS;
    };

    nullBackend_ = false;
    bool ok = tryInit(true) || tryInit(false);
    if (!ok) {
        // No sound hardware available: keep the app usable with a silent "null" device.
        if (impl_->ctxOk) ma_context_uninit(&impl_->ctx);
        ma_backend nb = ma_backend_null;
        impl_->ctxOk = ma_context_init(&nb, 1, nullptr, &impl_->ctx) == MA_SUCCESS;
        ok = tryInit(false);
        nullBackend_ = ok;
    }
    if (!ok) return false;
    impl_->devOk = true;
    if (ma_device_start(&impl_->dev) != MA_SUCCESS) {
        ma_device_uninit(&impl_->dev);
        impl_->devOk = false;
        return false;
    }
    deviceName_ = nullBackend_ ? "No audio device (silent)" : impl_->dev.playback.name;
    period_ = impl_->dev.playback.internalPeriodSizeInFrames;
    running_ = true;
    return true;
}

void AudioEngine::Stop() {
    if (impl_->devOk) {
        ma_device_uninit(&impl_->dev);
        impl_->devOk = false;
    }
    running_ = false;
}

// Catmull-Rom interpolation of one channel at fractional frame position.
static inline float ReadCubic(const Sample* s, double pos, int ch, bool loop) {
    const int64_t n = s->frames;
    int64_t i = (int64_t)std::floor(pos);
    float t = float(pos - double(i));
    auto at = [&](int64_t k) -> float {
        if (loop) k = ((k % n) + n) % n;
        else k = std::clamp<int64_t>(k, 0, n - 1);
        return s->data[size_t(k) * 2 + ch];
    };
    float y0 = at(i - 1), y1 = at(i), y2 = at(i + 1), y3 = at(i + 2);
    float a = -0.5f * y0 + 1.5f * y1 - 1.5f * y2 + 0.5f * y3;
    float b = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    float c = -0.5f * y0 + 0.5f * y2;
    return ((a * t + b) * t + c) * t + y1;
}

static inline float SoftClip(float x) {
    const float knee = 0.85f;
    float ax = std::fabs(x);
    if (ax <= knee) return x;
    float y = knee + (1.0f - knee) * std::tanh((ax - knee) / (1.0f - knee));
    return x < 0 ? -y : y;
}

void AudioEngine::Render(float* out, uint32_t frames) {
    const double sr = sampleRate;

    // ---- Pick up control changes ----
    Sample* deck = deckSample.load(std::memory_order_acquire);
    if (deck != curDeck_) {
        curDeck_ = deck;
        pos_ = deck ? std::clamp(deck->cue.load(), 0.0, double(deck->frames - 1)) : 0.0;
        vel_ = 0.0;
        if (touched_) { posAtTouch_ = pos_; handBase_ = hand.load(); }
        lastTarget_ = pos_;
    }
    Sample* beat = beatSample.load(std::memory_order_acquire);
    if (beat != curBeat_) {
        if (curBeat_ && beat && curBeat_->frames) beatPos_ = beatPos_ / curBeat_->frames * beat->frames; // keep phase
        else beatPos_ = 0;
        curBeat_ = beat;
    }
    uint32_t br = beatRestartSeq.load();
    if (br != seenBeatRestart_) { seenBeatRestart_ = br; beatPos_ = 0; }

    const double h = hand.load(std::memory_order_acquire);
    const double fpr = sr * 60.0 / std::max(1.0f, rpm.load());
    uint32_t sk = seekSeq.load();
    if (sk != seenSeek_) {
        seenSeek_ = sk;
        if (deck) {
            pos_ = std::clamp(seekPos.load(), 0.0, double(deck->frames - 1));
            if (touched_) { posAtTouch_ = pos_ - (h - handBase_) * fpr; vel_ = 0; }
            lastTarget_ = pos_;
        }
    }

    const bool t = touch.load(std::memory_order_acquire);
    if (t && !touched_) {
        touched_ = true;
        posAtTouch_ = pos_;
        // Anchor to where the hand was when the touch began, so motion between that moment and this
        // audio block isn't lost
        handBase_ = touchBase.load(std::memory_order_acquire);
        lastTarget_ = pos_;
    } else if (!t && touched_) {
        touched_ = false; // record keeps the hand's momentum; the motor takes over from here
    }
    const double target = touched_ ? posAtTouch_ + (h - handBase_) * fpr : pos_;
    const double t0 = lastTarget_;
    lastTarget_ = target;

    const double w = 2 * kPi * std::clamp(double(response.load()), 10.0, 400.0) / sr;
    const bool motor = motorOn.load();
    const double motorTarget = motor ? double(pitch.load()) : 0.0;
    const double startStep = 1.0 / (std::max(0.005, double(motorStart.load())) * sr);
    const double stopStep = 1.0 / (std::max(0.005, double(motorStop.load())) * sr);
    const double gainTarget = std::clamp(double(faderGain.load()), 0.0, 1.0);
    const double rampS = std::clamp(double(faderRampMs.load()), 0.05, 20.0) * 0.001;
    const double gainCoef = 1.0 - std::exp(-1.0 / (rampS * sr)); // sharp but click-free
    const bool loop = loopDeck.load();
    const bool lim = limiter.load();
    double wrapShift = 0; // keeps the hand target continuous when the record wraps around
    const double dcR = 1.0 - 2 * kPi * 18.0 / sr;
    const float dv = deckVol.load(), bv = beatVol.load(), mv = masterVol.load();
    // The sequencer always runs (so Beat Lab auditions and sound previews are heard even while a
    // library loop is the beat), but only plays its pattern when it is the beat source.
    const bool seqIsBeat = useSequencer.load();
    beat::Sequencer* seq = sequencer.load();
    if (seq) {
        if (seqBuf_.size() < size_t(frames) * 2) seqBuf_.resize(size_t(frames) * 2); // rare: huge device buffers
        seq->Render(seqBuf_.data(), frames, seqIsBeat && beatPlaying.load());
    }
    const bool beatOn = !seqIsBeat && beatPlaying.load() && beat && beat->frames > 1;

    float peakL = 0, peakR = 0;
    for (uint32_t i = 0; i < frames; ++i) {
        // Platter physics
        if (touched_) {
            double tg = t0 + (target - t0) * double(i + 1) / double(frames) + wrapShift;
            vel_ += w * w * (tg - pos_) - 2.0 * w * vel_; // critically damped follow of the hand
        } else {
            double d = motorTarget - vel_;
            double st = motor ? startStep : stopStep;
            vel_ += std::clamp(d, -st, st);
        }
        pos_ += vel_;

        float dl = 0, dr = 0;
        if (deck) {
            const double maxp = double(deck->frames - 1);
            if (loop) {
                const double n = double(deck->frames);
                while (pos_ < 0) { pos_ += n; wrapShift += n; posAtTouch_ += n; }
                while (pos_ >= n) { pos_ -= n; wrapShift -= n; posAtTouch_ -= n; }
            } else {
                if (pos_ < 0) { pos_ = 0; if (vel_ < 0) vel_ = 0; }
                if (pos_ > maxp) { pos_ = maxp; if (vel_ > 0) vel_ = 0; }
            }
            float x[2] = {ReadCubic(deck, pos_, 0, loop), ReadCubic(deck, pos_, 1, loop)};
            // Speed-dependent low-pass to tame aliasing on fast scribbles
            double speed = std::fabs(vel_);
            double fc = std::min(19000.0, 17000.0 / std::max(1.0, speed));
            double a = 1.0 - std::exp(-2 * kPi * fc / sr);
            float y[2];
            for (int c = 0; c < 2; ++c) {
                lp1_[c] += a * (x[c] - lp1_[c]);
                lp2_[c] += a * (lp1_[c] - lp2_[c]);
                // DC blocker: a stopped record must be silent, not a held voltage
                double o = lp2_[c] - dcX_[c] + dcR * dcY_[c];
                dcX_[c] = lp2_[c];
                dcY_[c] = o;
                y[c] = float(o);
            }
            gain_ += (gainTarget - gain_) * gainCoef;
            dl = y[0] * float(gain_) * dv;
            dr = y[1] * float(gain_) * dv;
        }

        float bl = 0, brr = 0;
        if (seq) {
            bl = seqBuf_[size_t(i) * 2];
            brr = seqBuf_[size_t(i) * 2 + 1];
        }
        if (beatOn) {
            size_t i0 = size_t(beatPos_);
            size_t i1 = (i0 + 1) % beat->frames;
            float f = float(beatPos_ - double(i0));
            bl += beat->data[i0 * 2] + (beat->data[i1 * 2] - beat->data[i0 * 2]) * f;
            brr += beat->data[i0 * 2 + 1] + (beat->data[i1 * 2 + 1] - beat->data[i0 * 2 + 1]) * f;
            beatPos_ += 1.0;
            if (beatPos_ >= beat->frames) beatPos_ -= beat->frames;
        }

        float L = (dl + bl * bv) * mv, R = (dr + brr * bv) * mv;
        if (lim) { L = SoftClip(L); R = SoftClip(R); }
        else { L = std::clamp(L, -1.0f, 1.0f); R = std::clamp(R, -1.0f, 1.0f); }
        out[i * 2] = L;
        out[i * 2 + 1] = R;
        peakL = std::max(peakL, std::fabs(L));
        peakR = std::max(peakR, std::fabs(R));
    }
    if (!deck) gain_ = gainTarget;
    lastTarget_ += wrapShift;

    outPos.store(pos_, std::memory_order_release);
    outVel.store(float(vel_));
    outGain.store(float(gain_));
    outPeakL.store(std::max(peakL, outPeakL.load() * 0.9f));
    outPeakR.store(std::max(peakR, outPeakR.load() * 0.9f));
    outBeatPos.store(beatPos_);
    renderedFrames.fetch_add(frames);
    if (recording.load(std::memory_order_acquire)) {
        size_t n = size_t(frames) * 2;
        if (recordRing.Push(out, n) < n) recordDropped.fetch_add(1);
    }
}
