#pragma once
#include <SDL3/SDL.h>
#include <memory>
#include <atomic>
#include <mutex>
#include <thread>
#include <string>
#include <vector>

#include "engine.h"
#include "input.h"
#include "kits.h"
#include "midi_turntable.h"
#include "beat/studio.h"
#include "sample.h"
#include "settings.h"

struct TracePoint {
    double t;      // seconds since start
    float pos;     // record position, seconds
    float gain;    // fader gate 0..1
    bool touched;
};

struct Toast {
    std::string text;
    double time;
    bool error;
};

struct RecorderImpl;

class App {
public:
    App();
    ~App();

    SDL_Window* window = nullptr;
    AudioEngine engine;
    InputSystem input;   // owned by the input thread (guard with inputMutex)
    InputSystem ui;      // UI-thread snapshot of `input`, refreshed every frame
    MidiTurntable turntable; // hardware turntable over USB MIDI
    std::vector<TracePoint> uiTrace; // UI-thread copy of recent trace points, oldest first
    std::mutex inputMutex;
    Settings settings;
    std::string settingsPath;

    // Sample library. Removed samples go to the graveyard (never freed while the audio thread may read them).
    std::vector<std::unique_ptr<Sample>> library;
    std::vector<std::unique_ptr<Sample>> graveyard;
    int deckIndex = -1;
    int beatSource = -1; // -1 = Beat Lab, otherwise a library sample used as a loop
    std::unique_ptr<beat::BeatStudio> studio;
    KitManager kits;     // user drum kits (their sounds never appear in the scratch library)
    int view = 0;        // 0 = turntable, 1 = Beat Lab

    bool motorOn = false;
    bool beatOn = false;
    float pitch = 1.0f;
    float rpm = 33.333f;
    int audioDevice = -1;
    int bufferFrames = 256;
    int pitchRange = 1;        // 0 = +/-8%, 1 = +/-16%, 2 = +/-50%
    float PitchSpan() const { return pitchRange == 0 ? 0.08f : pitchRange == 1 ? 0.16f : 0.5f; }

    // Display preferences
    float uiScale = 1.0f;      // user zoom on top of the monitor's DPI scale
    int accent = 0;            // accent colour preset
    float traceSeconds = 4.0f;
    float waveSeconds = 3.0f;
    bool tooltips = true;
    bool showWelcome = false;  // first-run quick start
    bool themeDirty = true;    // re-apply theme before the next frame

    // Scratch trace (record position over time, TTM-style)
    std::vector<TracePoint> trace;
    size_t traceHead = 0;
    size_t traceCount = 0;

    std::vector<Toast> toasts;
    std::string lastRecording;
    double recordStart = 0;

    void Init(bool loadUserState);
    void Shutdown();
    static double Now(); // seconds since app start

    // Input runs on its own ~1 kHz thread so scratching never waits on rendering.
    void StartInputThread();
    void StopInputThread();
    void PollMain();                 // UI thread: dropped/opened files, recorder, turntable hot-plug
    void BeginUiFrame(double now);   // snapshot input + trace for drawing
    void EndUiFrame(bool mouseActive, double mouseDelta); // write UI edits back to the input thread

    void LoadFile(const std::string& path, bool quiet = false);
    void QueueFiles(const std::vector<std::string>& paths); // thread-safe (file dialog callback)
    void OpenFileDialog();
    void SelectDeck(int idx);
    void RemoveSample(int idx);
    void UseAsBeat(int idx); // -1 = Beat Lab
    void SetBeatBpm(float bpm);
    void SelectPattern(int p); // queued at the end of the playing pattern
    // Beat Lab files (dialogs are asynchronous; results are picked up in PollMain)
    void OpenBeatDialog();
    void SaveBeatDialog();
    void LoadBeat(const std::string& path);
    void SaveBeat(const std::string& path);
    void ExportBeat();      // seamless loop -> WAV in the recordings folder + library sample
    void NewBeat(beat::Style style);
    std::string beatPath;   // file the current beat was loaded from / saved to
    std::string BeatsDir() const;
    std::string KitsDir() const;
    // Drum kits
    const Sample* LookupSound(const std::string& key); // resolves Beat Lab sound keys (see DrumParams::sample)
    void SetKit(const std::string& name);              // "" = the style's synth kit
    void ImportKitDialog();                            // pick a folder; the UI then shows the kit editor
    void ChooseDrumFileDialog(int track);              // any audio file as one track's sound
    bool TakeKitImport(std::string& folder);           // UI: a folder picked for import, if any
    void PreviewSound(const Sample* s, float rate = 1.0f);
    std::string BundleDirFor(const std::string& beatFile) const; // "<beat> sounds" next to a beat file
    void DoAction(Action a);
    void DoBind(int bind);   // a "press" function from a remappable button (hold functions are ignored)
    void ToggleMotor();
    void ToggleBeat();
    void ToggleRecord();
    bool IsRecording() const;
    void SetCue();
    void JumpToCue();
    void Seek(double frames);
    void RestartAudio();
    void PushToast(const std::string& text, bool error = false);
    void SaveSettings();
    void ResetSettings();      // everything back to defaults (library is kept)
    static std::string SampleKey(const Sample& s) { return s.builtin ? "builtin:" + s.name : s.path; }
    void OpenRecordingsFolder();

    Sample* Deck() const { return deckIndex >= 0 && deckIndex < (int)library.size() ? library[deckIndex].get() : nullptr; }
    Sample* Beat() const;
    std::string RecordingsDir() const;

private:
    void ApplyBeat();
    void LoadSettingsIntoState();
    void InputLoop();
    void PushTrace(double now);
    std::thread inputThread_;
    std::atomic<bool> inputRun_{false};
    std::unique_ptr<RecorderImpl> rec_;
    std::mutex pendingMutex_;
    std::vector<std::string> pending_;
    std::vector<std::pair<int, std::string>> pendingBeat_; // 0 = load, 1 = save, 2 = kit folder, 100+t = drum file
    std::vector<std::string> kitImports_;
    void BundleSounds(const std::string& beatFile);
    void ResolveBundledSounds(const std::string& beatFile);
    double nextAutosave_ = 0;
    uint64_t autosavedVersion_ = 0;
    friend void SDLCALL OnBeatDialog(void*, const char* const*, int);
    friend void SDLCALL OnBeatSaveDialog(void*, const char* const*, int);
    friend void SDLCALL OnKitFolderDialog(void*, const char* const*, int);
    friend void SDLCALL OnDrumFileDialog(void*, const char* const*, int);
};
