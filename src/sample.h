#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// A decoded audio clip, always stereo interleaved float at the engine sample rate.
struct Sample {
    std::string name;
    std::string path;        // empty for built-ins
    bool builtin = false;

    std::vector<float> data; // interleaved L/R
    uint32_t frames = 0;
    uint32_t sampleRate = 48000;

    // Cue point (frames). Written by UI thread, read by audio thread.
    std::atomic<double> cue{0.0};

    // Waveform peaks (mono, min/max per bucket) for drawing.
    uint32_t peakBucket = 64; // frames per bucket
    std::vector<float> peakMin, peakMax;

    double Seconds() const { return sampleRate ? double(frames) / sampleRate : 0.0; }
};

void ComputePeaks(Sample& s);

// Decode a WAV/MP3/FLAC file. Returns nullptr and fills err on failure.
std::unique_ptr<Sample> LoadSampleFile(const std::string& path, uint32_t sampleRate, std::string& err);

// Built-in synthesized sounds, so the app is playable with zero files.
std::unique_ptr<Sample> SynthAhh(uint32_t sr);
std::unique_ptr<Sample> SynthHornStab(uint32_t sr);
std::unique_ptr<Sample> SynthKickSnare(uint32_t sr);
std::unique_ptr<Sample> SynthTone(uint32_t sr);
std::unique_ptr<Sample> SynthBeat(uint32_t sr, float bpm);
