// Owns the editable beat project, publishes snapshots to the audio thread, caches rendered
// drum sounds, and handles undo, files and loop export.
#pragma once
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "beat.h"
#include "sequencer.h"

struct Sample;

namespace beat {

class BeatStudio {
public:
    // Resolves a sound key to a decoded sample. Keys: "kit:<track>" (the user kit's sound for a
    // drum track), plus whatever DrumParams::sample holds.
    using SampleLookup = std::function<const Sample*(const std::string& key)>;

    explicit BeatStudio(uint32_t sampleRate);

    Project proj;   // edited by the UI thread
    Sequencer seq;  // rendered by the audio thread

    void MarkDirty() { dirty_ = true; changedSinceSave_ = true; }
    void Checkpoint();             // call before an edit, for undo
    void CheckpointFrom(const Project& before);
    bool Undo();
    bool Redo();
    bool CanUndo() const { return !undo_.empty(); }
    bool CanRedo() const { return !redo_.empty(); }

    // UI thread, once per frame: publishes the project if it changed.
    void Publish(const SampleLookup& lookup);
    const Snapshot* Latest() const { return keep_.empty() ? nullptr : keep_.back().get(); }

    bool Save(const std::string& path, std::string& err);
    bool Load(const std::string& path, std::string& err);
    bool ChangedSinceSave() const { return changedSinceSave_; }
    void ClearChanged() { changedSinceSave_ = false; }

    // Renders a seamless loop (current pattern, or the whole chain) as a stereo Sample.
    std::unique_ptr<Sample> RenderLoop(std::string& err);

    int PlayingLength() const;
    uint64_t Version() const { return publishes_; }
    float lastRawPeak = 0; // peak of the last RenderLoop before safety scaling // steps in the pattern that is playing (or selected)

private:
    struct CachedDrum {
        Style kit = Style::Count;
        const Sample* src = nullptr; // set when the sound is a sample
        float tune = 99, decay = -1, tone = 99;
        std::unique_ptr<std::vector<float>> buf;
    };
    std::unique_ptr<Snapshot> BuildSnapshot(const SampleLookup& lookup);

    uint32_t sr_;
    bool dirty_ = true;
    bool changedSinceSave_ = false;
    std::deque<std::unique_ptr<Snapshot>> keep_;
    CachedDrum cache_[kDrumTracks];
    struct Dead { uint64_t stamp; std::unique_ptr<std::vector<float>> buf; };
    std::deque<Dead> graveyard_;
    uint64_t publishes_ = 0;
    std::deque<Project> undo_, redo_;
};

} // namespace beat
