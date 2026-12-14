#include "studio.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>

#include "drums.h"
#include "sample.h"

namespace beat {

BeatStudio::BeatStudio(uint32_t sampleRate) : seq(sampleRate), sr_(sampleRate) {}

void BeatStudio::Checkpoint() {
    undo_.push_back(proj);
    if (undo_.size() > 100) undo_.pop_front();
    redo_.clear();
}

void BeatStudio::CheckpointFrom(const Project& before) {
    undo_.push_back(before);
    if (undo_.size() > 100) undo_.pop_front();
    redo_.clear();
}

bool BeatStudio::Undo() {
    if (undo_.empty()) return false;
    redo_.push_back(proj);
    proj = undo_.back();
    undo_.pop_back();
    MarkDirty();
    return true;
}

bool BeatStudio::Redo() {
    if (redo_.empty()) return false;
    undo_.push_back(proj);
    proj = redo_.back();
    redo_.pop_back();
    MarkDirty();
    return true;
}

std::unique_ptr<Snapshot> BeatStudio::BuildSnapshot(const SampleLookup& lookup) {
    auto snap = std::make_unique<Snapshot>();
    snap->proj = proj;
    for (int d = 0; d < kDrumTracks; ++d) {
        const DrumParams& dp = proj.drums[d];
        if (!dp.sample.empty() && lookup) {
            if (const Sample* s = lookup(dp.sample)) {
                snap->drums[d] = {s->data.data(), s->frames, 2, float(std::pow(2.0, dp.tune / 12.0))};
                continue;
            }
        }
        CachedDrum& c = cache_[d];
        if (!c.buf || c.kit != proj.style || c.tune != dp.tune || c.decay != dp.decay || c.tone != dp.tone) {
            if (c.buf) graveyard_.push_back({publishes_, std::move(c.buf)});
            c.buf = std::make_unique<std::vector<float>>(RenderDrum(proj.style, d, dp, sr_));
            c.kit = proj.style;
            c.tune = dp.tune;
            c.decay = dp.decay;
            c.tone = dp.tone;
        }
        snap->drums[d] = {c.buf->data(), uint32_t(c.buf->size()), 1, 1.0f};
    }
    return snap;
}

void BeatStudio::Publish(const SampleLookup& lookup) {
    if (!dirty_) return;
    dirty_ = false;
    ++publishes_;
    keep_.push_back(BuildSnapshot(lookup));
    seq.Publish(keep_.back().get());
    // The audio thread only ever holds the newest snapshot for one block, so keeping the last
    // few dozen alive (one publish per UI frame at most) is plenty.
    while (keep_.size() > 48) keep_.pop_front();
    while (!graveyard_.empty() && publishes_ - graveyard_.front().stamp > 64) graveyard_.pop_front();
}

int BeatStudio::PlayingLength() const {
    int pat = std::clamp(seq.playPattern.load(), 0, kPatterns - 1);
    return proj.patterns[pat].length;
}

bool BeatStudio::Save(const std::string& path, std::string& err) {
    std::string text = Serialize(proj);
    if (!SDL_SaveFile(path.c_str(), text.data(), text.size())) {
        err = SDL_GetError();
        return false;
    }
    changedSinceSave_ = false;
    return true;
}

bool BeatStudio::Load(const std::string& path, std::string& err) {
    size_t size = 0;
    char* data = static_cast<char*>(SDL_LoadFile(path.c_str(), &size));
    if (!data) {
        err = SDL_GetError();
        return false;
    }
    std::string text(data, size);
    SDL_free(data);
    Project p;
    if (!Deserialize(text, p, err)) return false;
    Checkpoint();
    proj = p;
    MarkDirty();
    changedSinceSave_ = false;
    return true;
}

std::unique_ptr<Sample> BeatStudio::RenderLoop(std::string& err) {
    if (keep_.empty()) {
        err = "Nothing to render yet";
        return nullptr;
    }
    // Offline copy of the newest snapshot (drum buffers stay alive: they belong to this studio)
    Snapshot snap = *keep_.back();
    int steps = 0;
    if (snap.proj.chainOn && snap.proj.chainLen > 0)
        for (int i = 0; i < snap.proj.chainLen; ++i) steps += snap.proj.patterns[snap.proj.chain[i]].length;
    else
        steps = snap.proj.patterns[snap.proj.current].length;
    const double stepFrames = double(sr_) * 60.0 / (double(snap.proj.bpm) * 4.0);
    const uint32_t loopFrames = uint32_t(std::llround(steps * stepFrames));
    if (loopFrames < 16 || loopFrames > sr_ * 600u) {
        err = "Loop length out of range";
        return nullptr;
    }
    Sequencer off(sr_);
    off.Publish(&snap);
    // Render two passes and keep the second: it already contains the tails of the first,
    // so the loop is seamless when it repeats.
    std::vector<float> buf(size_t(loopFrames) * 2 * 2);
    const uint32_t block = 512;
    for (uint32_t done = 0; done < loopFrames * 2;) {
        uint32_t n = std::min(block, loopFrames * 2 - done);
        off.Render(buf.data() + size_t(done) * 2, n, true);
        done += n;
    }
    auto s = std::make_unique<Sample>();
    s->sampleRate = sr_;
    s->frames = loopFrames;
    s->data.assign(buf.begin() + size_t(loopFrames) * 2, buf.end());
    float peak = 0;
    for (float v : s->data) peak = std::max(peak, std::fabs(v));
    lastRawPeak = peak;
    if (peak > 0.98f) for (float& v : s->data) v *= 0.98f / peak;
    char name[96];
    SDL_snprintf(name, sizeof name, "Beat - %s %.0f BPM", StyleName(snap.proj.style), snap.proj.bpm);
    s->name = name;
    ComputePeaks(*s);
    return s;
}

} // namespace beat
