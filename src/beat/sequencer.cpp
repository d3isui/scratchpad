#include "sequencer.h"

#include <algorithm>
#include <cmath>

namespace beat {

Sequencer::Sequencer(uint32_t sampleRate) : sr_(sampleRate) {
    events_.reserve(512);
    chordTmp_.reserve(8);
    for (auto& f : flash) f = 0;
    for (auto& g : trackGain_) g = 0;
    static const int combLen[4] = {1116, 1188, 1277, 1356};
    static const int apLen[2] = {556, 441};
    double k = sampleRate / 44100.0;
    for (int i = 0; i < 4; ++i) {
        combL_[i].buf.assign(size_t(combLen[i] * k), 0.0f);
        combR_[i].buf.assign(size_t((combLen[i] + 23) * k), 0.0f);
    }
    for (int i = 0; i < 2; ++i) {
        apL_[i].buf.assign(size_t(apLen[i] * k), 0.0f);
        apR_[i].buf.assign(size_t((apLen[i] + 23) * k), 0.0f);
    }
    hissLp_.LowPass(sampleRate, 5000, 0.7);
}

static inline double StepTime(int k, double swing) { return double(k & ~1) + ((k & 1) ? swing * 2.0 : 0.0); }

void Sequencer::PlayDrum(const Snapshot& s, int d, float vel) {
    const DrumSound& snd = s.drums[d];
    if (!snd.data || !snd.frames) return;
    const Project& p = s.proj;
    if (d == HatClosed) // closed hat chokes the open hat
        for (auto& v : drums_)
            if (v.active && v.track == HatOpen) v.fadeStep = 1.0f / (0.006f * sr_);
    DrumVoice* slot = nullptr;
    for (auto& v : drums_) if (!v.active) { slot = &v; break; }
    if (!slot) { // steal the oldest-ish voice
        slot = &drums_[0];
        for (auto& v : drums_) if (v.pos > slot->pos) slot = &v;
    }
    const DrumParams& dp = p.drums[d];
    float g = std::pow(std::clamp(vel, 0.0f, 1.0f), 1.3f) * dp.level * p.trackVol[d];
    float th = float((std::clamp(dp.pan, -1.0f, 1.0f) + 1.0f) * kPi * 0.25);
    *slot = DrumVoice();
    slot->active = true;
    slot->data = snd.data;
    slot->frames = snd.frames;
    slot->stride = snd.stride;
    slot->rate = snd.rate;
    slot->gl = g * std::cos(th) * 1.4142f;
    slot->gr = g * std::sin(th) * 1.4142f;
    slot->send = dp.send;
    slot->track = d;
    flash[d].store(std::max(0.25f, vel));
}

void Sequencer::BassOn(const Project& p, int degree, float vel, bool slide) {
    double f = MidiHz(BassMidi(p, degree));
    bool glide = slide && bass_.gate;
    bass_.target = f;
    if (!glide) {
        bass_.freq = f;
        bass_.t = 0;
        bass_.fenv = 1;
        bass_.stage = 0;
        if (p.bass.sound == BassSound::Eight08) bass_.o1.phase = 0;
    }
    bass_.gate = true;
    bass_.vel = vel;
    flash[kBassTrack].store(std::max(0.25f, vel));
}

void Sequencer::KeysOff() {
    for (auto& v : keys_) if (v.active) v.released = true;
}

void Sequencer::KeysOn(const Project& p, const ChordSlot& c, float vel) {
    KeysOff();
    ChordNotes(p, c, 60 + 12 * p.keys.octave, chordTmp_);
    int n = 0;
    for (int note : chordTmp_) {
        KeyVoice* slot = nullptr;
        for (auto& v : keys_) if (!v.active) { slot = &v; break; }
        if (!slot) {
            slot = &keys_[0];
            for (auto& v : keys_) if (v.released && v.amp < slot->amp) slot = &v;
        }
        *slot = KeyVoice();
        slot->active = true;
        slot->freq = MidiHz(note);
        slot->vel = vel;
        slot->pan = (n++ % 2 ? 0.25f : -0.25f);
        for (int k = 0; k < 3; ++k) slot->s[k].phase = rng_.Uni();
    }
    if (!chordTmp_.empty()) flash[kKeysTrack].store(std::max(0.25f, vel));
}

void Sequencer::TriggerStep(const Snapshot& s, const Pattern& pt, int k, double stepFrames) {
    const Project& p = s.proj;
    const float hum = std::clamp(p.humanize, 0.0f, 1.0f);
    for (int d = 0; d < kDrumTracks; ++d) {
        const DrumStep& st = pt.drums[d][k];
        if (!st.vel || !p.TrackAudible(d)) continue;
        if (st.prob < 100 && rng_.Uni() * 100.0f >= st.prob) continue;
        int r = std::clamp<int>(st.ratchet, 1, 4);
        for (int i = 0; i < r; ++i) {
            double delay = i * stepFrames / r + rng_.Uni() * hum * 0.018 * sr_;
            float vel = st.vel / 127.0f * (i == 0 ? 1.0f : 0.78f) * (1.0f - hum * 0.25f * rng_.Uni());
            if (events_.size() < 500) events_.push_back({now_ + uint64_t(delay), 0, d, vel});
        }
    }
    // Bass (mono). A step without a new note releases unless the previous step was tied.
    const NoteStep& n = pt.bass[k];
    const NoteStep& prev = pt.bass[(k + pt.length - 1) % pt.length];
    if (n.on) {
        BassOn(p, n.degree, n.vel / 127.0f, n.slide);
        if (!n.tie && events_.size() < 510) events_.push_back({now_ + uint64_t(stepFrames * 0.9), 1, 0, 0});
    } else if (!prev.tie) {
        bass_.gate = false;
    }
    // Keys (chords)
    const ChordStep& c = pt.keys[k];
    const ChordStep& cprev = pt.keys[(k + pt.length - 1) % pt.length];
    if (c.on) {
        KeysOn(p, pt.chords[std::clamp(k / 8, 0, kChordSlots - 1)], c.vel / 127.0f);
        if (!c.tie && events_.size() < 510) events_.push_back({now_ + uint64_t(stepFrames * 0.92), 2, 0, 0});
    } else if (!cprev.tie) {
        KeysOff();
    }
}

void Sequencer::AdvancePattern(const Project& p) {
    loops.fetch_add(1);
    if (p.chainOn && p.chainLen > 0) {
        chainIdx_ = (chainIdx_ + 1) % p.chainLen;
        pattern_ = std::clamp(p.chain[chainIdx_], 0, kPatterns - 1);
    } else {
        pattern_ = std::clamp(p.current, 0, kPatterns - 1); // queued pattern change lands on the boundary
    }
}

float Sequencer::RenderBass(const Project& p) {
    BassVoice& b = bass_;
    if (b.stage == 3 && b.amp < 1e-5f) return 0.0f;
    const BassParams& bp = p.bass;
    const double sr = sr_;
    if (b.freq != b.target) {
        double k = 1.0 - std::exp(-1.0 / (std::max(0.005, double(bp.glide)) * sr));
        b.freq += (b.target - b.freq) * k;
    }
    b.t += 1.0 / sr;
    // Amplitude envelope
    const bool is808 = bp.sound == BassSound::Eight08;
    const float sustain = is808 ? 0.0f : 0.75f;
    const double dec = is808 ? 0.15 + bp.decay * 2.5 : 0.05 + bp.decay * 0.6;
    if (b.gate) {
        if (b.stage == 0 || b.stage == 3) {
            b.amp += (1.05f - b.amp) * float(1.0 - std::exp(-1.0 / (0.002 * sr)));
            b.stage = 0;
            if (b.amp >= 1.0f) { b.amp = 1.0f; b.stage = 1; }
        } else {
            b.amp = sustain + (b.amp - sustain) * float(std::exp(-1.0 / (dec * sr)));
        }
    } else {
        b.stage = 3;
        b.amp *= float(std::exp(-1.0 / ((is808 ? 0.09 : 0.035) * sr)));
    }
    b.fenv *= float(std::exp(-1.0 / ((0.03 + bp.decay * 0.5) * sr)));

    double inc = b.freq / sr;
    float x;
    switch (bp.sound) {
        case BassSound::Sub:
            x = b.o1.Sine(inc) + 0.12f * b.o2.Sine(inc * 2);
            break;
        case BassSound::Eight08: {
            double f = b.freq * (1.0 + 0.9 * std::exp(-b.t / 0.025));
            x = b.o1.Sine(f / sr);
            break;
        }
        case BassSound::Square:
            x = 0.6f * b.o1.Square(inc) + 0.5f * b.o2.Sine(inc * 0.5);
            break;
        default:
            x = 0.6f * b.o1.Saw(inc) + 0.45f * b.o2.Sine(inc * 0.5);
            break;
    }
    if (bp.sound == BassSound::Saw || bp.sound == BassSound::Square) {
        double cutoff = 60.0 * std::pow(2.0, bp.cutoff * 8.0) * (1.0 + bp.envAmt * 10.0 * b.fenv);
        x = b.f.LowPass(x, sr, cutoff, bp.reso * 0.9);
    }
    float drive = 1.0f + bp.drive * (is808 ? 4.0f : 3.0f);
    // Saturation raises loudness; compensate so the drive knob changes tone more than level
    x = std::tanh(x * drive) / std::tanh(drive) / (1.0f + 0.3f * (drive - 1.0f));
    return x * b.amp * b.vel;
}

void Sequencer::RenderKeys(const Project& p, float& l, float& r) {
    const KeysParams& kp = p.keys;
    const double sr = sr_;
    l = r = 0;
    for (auto& v : keys_) {
        if (!v.active) continue;
        v.t += 1.0 / sr;
        float x = 0;
        float target;
        double att, rel;
        switch (kp.sound) {
            case KeysSound::Pad: {
                double inc = v.freq / sr;
                x = (v.s[0].Saw(inc * 0.9931) + v.s[1].Saw(inc) + v.s[2].Saw(inc * 1.0069)) / 3.0f;
                x = v.f.LowPass(x, sr, 300.0 * std::pow(2.0, kp.tone * 5.5), 0.15);
                att = 0.22; rel = 0.3 + kp.release * 2.5; target = 1.0f;
                break;
            }
            case KeysSound::Organ: {
                double inc = v.freq / sr;
                x = (0.7f * v.s[0].Sine(inc) + 0.45f * v.s[1].Sine(inc * 2) + (0.15f + 0.3f * kp.tone) * v.s[2].Sine(inc * 3)) / 1.4f;
                if (v.t < 0.004) x += 0.15f * rng_.Next() * float(1.0 - v.t / 0.004);
                att = 0.004; rel = 0.04 + kp.release * 0.3; target = 1.0f;
                break;
            }
            default: { // electric piano: 2-operator FM with a fading bell
                double index = (0.3 + kp.tone * 2.4) * std::exp(-v.t / 0.35) + 0.15;
                v.pm += v.freq / sr; v.pm -= std::floor(v.pm);
                v.pc += v.freq / sr; v.pc -= std::floor(v.pc);
                x = float(std::sin(2 * kPi * v.pc + index * std::sin(2 * kPi * v.pm)));
                att = 0.002; rel = 0.12 + kp.release * 0.5;
                target = float(std::exp(-v.t / (1.0 + kp.release * 2.5)));
                break;
            }
        }
        if (!v.released) {
            float a = float(1.0 - std::exp(-1.0 / (att * sr)));
            v.amp += (target - v.amp) * a;
        } else {
            v.amp *= float(std::exp(-1.0 / (rel * sr)));
            if (v.amp < 1e-4f) { v.active = false; continue; }
        }
        float s = x * v.amp * v.vel * 0.28f;
        l += s * (1.0f - v.pan);
        r += s * (1.0f + v.pan);
    }
    if (kp.sound == KeysSound::ElectricPiano) { // gentle tremolo
        float trem = 1.0f - 0.12f * float(0.5 + 0.5 * std::sin(2 * kPi * lfo_));
        l *= trem; r *= trem;
    }
}

void Sequencer::Render(float* out, uint32_t frames, bool playing) {
    const Snapshot* s = snap_.load(std::memory_order_acquire);
    if (!s) {
        std::fill(out, out + size_t(frames) * 2, 0.0f);
        return;
    }
    const Project& p = s->proj;
    const double sr = sr_;
    const double stepFrames = sr * 60.0 / (std::clamp(double(p.bpm), 40.0, 250.0) * 4.0);
    const double swing = std::clamp(double(p.swing), 0.5, 0.75);

    uint32_t rq = restartReq_.load();
    if (rq != seenRestart_) {
        seenRestart_ = rq;
        running_ = false;
    }
    if (playing && !running_) { // start from the top
        running_ = true;
        stepPos_ = 0;
        nextStep_ = 0;
        chainIdx_ = 0;
        pattern_ = (p.chainOn && p.chainLen > 0) ? std::clamp(p.chain[0], 0, kPatterns - 1) : std::clamp(p.current, 0, kPatterns - 1);
    }
    if (!playing && running_) {
        running_ = false;
        bass_.gate = false;
        KeysOff();
        playStep.store(-1);
    }
    if (!playing) pattern_ = std::clamp(p.current, 0, kPatterns - 1);

    // Auditions (work while stopped too)
    uint32_t aud = auditionMask_.exchange(0);
    for (int d = 0; d < kDrumTracks; ++d)
        if (aud & (1u << d)) PlayDrum(*s, d, 0.85f);
    if (aud & (1u << kKeysTrack)) {
        const Pattern& pt = p.patterns[std::clamp(p.current, 0, kPatterns - 1)];
        KeysOn(p, pt.chords[0].degree ? pt.chords[0] : ChordSlot{1, 1}, 0.8f);
        events_.push_back({now_ + uint64_t(sr * 0.6), 2, 0, 0});
    }
    uint32_t pv = previewSeq_.load(std::memory_order_acquire);
    if (pv != seenPreview_) {
        seenPreview_ = pv;
        const PreviewReq& q = previewReq_[pv & 3];
        preview_ = DrumVoice();
        preview_.active = q.data && q.frames > 1;
        preview_.data = q.data;
        preview_.frames = q.frames;
        preview_.stride = q.stride;
        preview_.rate = q.rate;
        preview_.gl = preview_.gr = q.gain;
    }
    int ab = auditionBass_.exchange(0);
    if (ab || (aud & (1u << kBassTrack))) {
        BassOn(p, ab ? ab - 1000 : 0, 0.85f, false);
        events_.push_back({now_ + uint64_t(sr * 0.3), 1, 0, 0});
    }

    // Track gains (mute/solo/volume), smoothed per block
    float target[kTracks];
    for (int t = 0; t < kTracks; ++t) target[t] = p.TrackAudible(t) ? p.trackVol[t] : 0.0f;
    const float bassLevel = p.bass.level, keysLevel = p.keys.level;

    // Bus settings
    const float fb = 0.7f + 0.27f * std::clamp(p.reverbSize, 0.0f, 1.0f);
    const float damp = 0.25f + 0.3f * (1.0f - std::clamp(p.reverbSize, 0.0f, 1.0f));
    const float wet = 0.32f;
    if (std::fabs(p.filter - lastFilter_) > 1e-4f) {
        lastFilter_ = p.filter;
        if (p.filter < -0.01f) {
            double fc = 20000.0 * std::pow(2.0, p.filter * 7.0);
            filtL_.LowPass(sr, fc, 0.9); filtR_.LowPass(sr, fc, 0.9);
        } else if (p.filter > 0.01f) {
            double fc = 20.0 * std::pow(2.0, p.filter * 8.0);
            filtL_.HighPass(sr, fc, 0.9); filtR_.HighPass(sr, fc, 0.9);
        }
    }
    const bool filterOn = std::fabs(p.filter) > 0.01f;
    const float drive = 1.0f + p.drive * 4.0f, driveNorm = 1.0f / std::tanh(drive);
    const float thresh = std::pow(10.0f, (-4.0f - p.glue * 18.0f) / 20.0f);
    const float makeup = std::pow(10.0f, (p.glue * 6.0f) / 20.0f);
    const float atk = float(1.0 - std::exp(-1.0 / (0.004 * sr))), relc = float(1.0 - std::exp(-1.0 / (0.12 * sr)));
    const float crackle = std::clamp(p.crackle, 0.0f, 1.0f);

    for (uint32_t i = 0; i < frames; ++i) {
        // Sequencing
        if (running_) {
            const Pattern& pt = p.patterns[pattern_];
            int len = std::clamp(pt.length, 16, kMaxSteps);
            if (nextStep_ > len) { nextStep_ = 0; stepPos_ = 0; }
            while (nextStep_ < len && stepPos_ >= StepTime(nextStep_, swing)) {
                TriggerStep(*s, pt, nextStep_, stepFrames);
                playStep.store(nextStep_);
                playPattern.store(pattern_);
                chainPos.store(chainIdx_);
                ++nextStep_;
            }
            stepPos_ += 1.0 / stepFrames;
            if (stepPos_ >= len) {
                stepPos_ -= len;
                nextStep_ = 0;
                AdvancePattern(p);
            }
        }
        // Scheduled events
        for (size_t e = 0; e < events_.size();) {
            if (events_[e].time <= now_) {
                const Event ev = events_[e];
                events_[e] = events_.back();
                events_.pop_back();
                if (ev.type == 0) PlayDrum(*s, ev.a, ev.vel);
                else if (ev.type == 1) bass_.gate = false;
                else KeysOff();
            } else {
                ++e;
            }
        }
        for (int t = 0; t < kTracks; ++t) trackGain_[t] += (target[t] - trackGain_[t]) * 0.002f;

        // Voices
        float l = 0, r = 0, send = 0;
        for (auto& v : drums_) {
            if (!v.active) continue;
            uint32_t idx = uint32_t(v.pos);
            if (idx + 1 >= v.frames) { v.active = false; continue; }
            float fr = float(v.pos - idx);
            const float* d = v.data;
            float a = d[size_t(idx) * v.stride], b = d[size_t(idx + 1) * v.stride];
            if (v.stride == 2) { a = 0.5f * (a + d[size_t(idx) * 2 + 1]); b = 0.5f * (b + d[size_t(idx + 1) * 2 + 1]); }
            float x = (a + (b - a) * fr) * v.fade * (trackGain_[v.track] > 0.001f ? 1.0f : 0.0f);
            if (v.fadeStep > 0) { v.fade -= v.fadeStep; if (v.fade <= 0) { v.active = false; continue; } }
            l += x * v.gl;
            r += x * v.gr;
            send += x * (v.gl + v.gr) * 0.5f * v.send;
            v.pos += v.rate;
        }
        if (preview_.active) {
            DrumVoice& v = preview_;
            uint32_t idx = uint32_t(v.pos);
            if (idx + 1 >= v.frames) {
                v.active = false;
            } else {
                float fr = float(v.pos - idx);
                const float* d = v.data;
                size_t i0 = size_t(idx) * v.stride, i1 = size_t(idx + 1) * v.stride;
                float al = d[i0], bl = d[i1];
                float ar = v.stride == 2 ? d[i0 + 1] : al, br = v.stride == 2 ? d[i1 + 1] : bl;
                l += (al + (bl - al) * fr) * v.gl;
                r += (ar + (br - ar) * fr) * v.gr;
                v.pos += v.rate;
            }
        }
        float bx = RenderBass(p) * bassLevel * trackGain_[kBassTrack] * 0.9f;
        l += bx; r += bx;
        float kl, kr;
        RenderKeys(p, kl, kr);
        float kg = keysLevel * trackGain_[kKeysTrack];
        l += kl * kg; r += kr * kg;
        send += (kl + kr) * 0.5f * kg * p.keys.send;
        lfo_ += 4.8 / sr;
        if (lfo_ >= 1) lfo_ -= 1;

        // Reverb
        float rl = 0, rr = 0;
        float in = send * 0.25f;
        for (int c = 0; c < 4; ++c) { rl += combL_[c].Run(in, fb, damp); rr += combR_[c].Run(in, fb, damp); }
        for (int a = 0; a < 2; ++a) { rl = apL_[a].Run(rl); rr = apR_[a].Run(rr); }
        l += rl * wet;
        r += rr * wet;

        // Bus: filter, drive, glue, crackle
        if (filterOn) { l = filtL_.Run(l); r = filtR_.Run(r); }
        if (p.drive > 0.01f) { l = std::tanh(l * drive) * driveNorm; r = std::tanh(r * drive) * driveNorm; }
        if (p.glue > 0.01f) {
            float lv = std::max(std::fabs(l), std::fabs(r));
            compEnv_ += (lv - compEnv_) * (lv > compEnv_ ? atk : relc);
            float gain = 1.0f;
            if (compEnv_ > thresh) gain = std::pow(compEnv_ / thresh, 1.0f / 3.0f - 1.0f); // 3:1
            l *= gain * makeup;
            r *= gain * makeup;
        }
        if (crackle > 0 && running_) { // vinyl noise only while the beat plays
            if (rng_.Uni() < crackle * 0.00035f) crackleEnv_ = 0.04f + 0.12f * rng_.Uni();
            float pop = crackleEnv_ * rng_.Next();
            crackleEnv_ *= 0.92f;
            float hiss = hissLp_.Run(rng_.Next()) * crackle * 0.012f;
            l += pop * crackle + hiss;
            r += pop * crackle * 0.8f + hiss;
        }
        out[i * 2] = l * p.master;
        out[i * 2 + 1] = r * p.master;
        ++now_;
    }
    const float fdec = float(std::exp(-double(frames) / (0.12 * sr)));
    for (auto& f : flash) f.store(f.load() * fdec);
}

} // namespace beat
