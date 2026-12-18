#include "app.h"

#include <algorithm>
#include <random>
#include <cmath>

#include "clock.h"
#include "miniaudio.h"

static constexpr size_t kTraceSize = 16384;

// ---------------------------------------------------------------------------
// WAV recorder (drains the engine's ring on the UI thread)
// ---------------------------------------------------------------------------
struct RecorderImpl {
    ma_encoder enc{};
    SDL_IOStream* io = nullptr;
    bool active = false;
    uint64_t frames = 0;
    std::string path;
    std::vector<float> fbuf = std::vector<float>(16384);
    std::vector<int16_t> sbuf = std::vector<int16_t>(16384);

    static ma_result Write(ma_encoder* e, const void* p, size_t n, size_t* written) {
        size_t w = SDL_WriteIO(static_cast<SDL_IOStream*>(e->pUserData), p, n);
        if (written) *written = w;
        return w == n ? MA_SUCCESS : MA_ERROR;
    }
    static ma_result Seek(ma_encoder* e, ma_int64 off, ma_seek_origin o) {
        SDL_IOWhence wh = o == ma_seek_origin_start ? SDL_IO_SEEK_SET
                        : o == ma_seek_origin_current ? SDL_IO_SEEK_CUR : SDL_IO_SEEK_END;
        return SDL_SeekIO(static_cast<SDL_IOStream*>(e->pUserData), off, wh) < 0 ? MA_ERROR : MA_SUCCESS;
    }
    bool Start(const std::string& p, uint32_t sr) {
        io = SDL_IOFromFile(p.c_str(), "wb");
        if (!io) return false;
        ma_encoder_config cfg = ma_encoder_config_init(ma_encoding_format_wav, ma_format_s16, 2, sr);
        if (ma_encoder_init(&Write, &Seek, io, &cfg, &enc) != MA_SUCCESS) {
            SDL_CloseIO(io);
            io = nullptr;
            return false;
        }
        path = p;
        frames = 0;
        active = true;
        return true;
    }
    void Drain(FloatRing& ring) {
        if (!active) return;
        for (;;) {
            size_t n = ring.Pop(fbuf.data(), fbuf.size());
            n &= ~size_t(1);
            if (n == 0) break;
            for (size_t i = 0; i < n; ++i)
                sbuf[i] = int16_t(std::lrint(std::clamp(fbuf[i], -1.0f, 1.0f) * 32767.0f));
            ma_uint64 written = 0;
            ma_encoder_write_pcm_frames(&enc, sbuf.data(), n / 2, &written);
            frames += n / 2;
        }
    }
    void WriteAll(const float* data, size_t frames) {
        std::vector<int16_t> pcm(frames * 2);
        for (size_t i = 0; i < frames * 2; ++i) pcm[i] = int16_t(std::lrint(std::clamp(data[i], -1.0f, 1.0f) * 32767.0f));
        ma_uint64 written = 0;
        ma_encoder_write_pcm_frames(&enc, pcm.data(), frames, &written);
        this->frames += frames;
    }
    void Stop(FloatRing& ring) {
        if (!active) return;
        Drain(ring);
        ma_encoder_uninit(&enc);
        SDL_CloseIO(io);
        io = nullptr;
        active = false;
    }
};

App::App() : rec_(std::make_unique<RecorderImpl>()) { trace.resize(kTraceSize); }
App::~App() = default;

Sample* App::Beat() const {
    if (beatSource >= 0 && beatSource < (int)library.size()) return library[beatSource].get();
    return nullptr;
}

void App::PushToast(const std::string& text, bool error) {
    toasts.push_back({text, SDL_GetTicks() / 1000.0, error});
    if (toasts.size() > 4) toasts.erase(toasts.begin());
}

// ---------------------------------------------------------------------------
// Startup / shutdown
// ---------------------------------------------------------------------------
void App::Init(bool loadUserState) {
    const uint32_t sr = engine.sampleRate;

    if (char* pref = SDL_GetPrefPath("ScratchPad", "ScratchPad")) {
        settingsPath = std::string(pref) + "settings.ini";
        SDL_free(pref);
    }
    if (loadUserState && !settingsPath.empty()) settings.Load(settingsPath);
    LoadSettingsIntoState();

    library.push_back(SynthAhh(sr));
    library.push_back(SynthHornStab(sr));
    library.push_back(SynthKickSnare(sr));
    library.push_back(SynthTone(sr));

    if (loadUserState) {
        // Auto-load anything in a "samples" folder next to the app or in the app-data folder.
        std::vector<std::string> dirs;
        if (const char* base = SDL_GetBasePath()) dirs.push_back(std::string(base) + "samples");
        if (char* pref = SDL_GetPrefPath("ScratchPad", "ScratchPad")) {
            dirs.push_back(std::string(pref) + "samples");
            SDL_free(pref);
        }
        for (auto& d : dirs) {
            int count = 0;
            char** names = SDL_GlobDirectory(d.c_str(), "*", SDL_GLOB_CASEINSENSITIVE, &count);
            if (!names) continue;
            std::vector<std::string> files;
            for (int i = 0; i < count; ++i) {
                std::string n = names[i];
                std::string lower = n;
                for (auto& c : lower) c = char(SDL_tolower(c));
                auto ends = [&](const char* ext) {
                    size_t l = SDL_strlen(ext);
                    return lower.size() > l && lower.compare(lower.size() - l, l, ext) == 0;
                };
                if (ends(".wav") || ends(".mp3") || ends(".flac")) files.push_back(d + "/" + n);
            }
            SDL_free(names);
            std::sort(files.begin(), files.end());
            for (auto& f : files) LoadFile(f, true);
        }
        for (auto& p : settings.samplePaths) LoadFile(p, true);
    }

    for (auto& sp : library) {
        auto it = settings.cues.find(SampleKey(*sp));
        if (it != settings.cues.end()) sp->cue = std::clamp(it->second * engine.sampleRate, 0.0, double(sp->frames - 1));
    }
    std::string deckName = settings.GetS("deck", "");
    deckIndex = 0;
    for (size_t i = 0; i < library.size(); ++i)
        if (library[i]->name == deckName) deckIndex = int(i);
    SelectDeck(deckIndex);

    studio = std::make_unique<beat::BeatStudio>(sr);
    if (loadUserState) kits.Scan(KitsDir());
    {
        std::string err;
        std::string autosave = BeatsDir() + "/current.spbeat";
        if (!(loadUserState && SDL_GetPathInfo(autosave.c_str(), nullptr) && studio->Load(autosave, err)))
            studio->proj = beat::DefaultProject();
        studio->ClearChanged();
        beatPath = settings.GetS("beat_path", "");
    }
    engine.sequencer = &studio->seq;
    ApplyBeat();
    input.turntable = &turntable;
}

void App::LoadSettingsIntoState() {
    auto& c = input.cfg;
    c.mode = ScratchMode(std::clamp(settings.GetI("mode", 0), 0, 2));
    c.ltRole = LtRole(std::clamp(settings.GetI("lt_role", 0), 0, 2));
    c.useRightStick = settings.GetB("right_stick", false);
    c.positionAxisY = settings.GetB("position_axis_y", false);
    c.positionAutoTouch = settings.GetB("position_auto_touch", true);
    c.deadzone = settings.GetF("deadzone", c.deadzone);
    c.engage = settings.GetF("engage", c.engage);
    c.gearing = settings.GetF("gearing", c.gearing);
    c.posRange = settings.GetF("position_range", c.posRange);
    c.maxSpeed = settings.GetF("max_speed", c.maxSpeed);
    c.trigRange = settings.GetF("trigger_range", c.trigRange);
    c.faderIdleOpen = settings.GetB("fader_idle_open", true);
    c.curve = FaderCurve(std::clamp(settings.GetI("fader_curve", 0), 0, 2));
    c.cutIn = settings.GetF("fader_cut_in", c.cutIn);
    c.circleReverse = settings.GetB("circle_reverse", false);
    c.releaseGap = settings.GetF("release_gap", c.releaseGap);
    c.speedCurve = settings.GetF("speed_curve", c.speedCurve);
    c.rumble = settings.GetB("rumble", true);
    for (int b = 0; b < kBindCount; ++b)
        for (int k = 0; k < kBindSlots; ++k)
            c.binds[b][k] = settings.GetI("bind_" + std::to_string(b) + "_" + std::to_string(k), c.binds[b][k]);
    c.tt.port = settings.GetS("tt_port", "auto");
    c.tt.countsPerRev = std::clamp(settings.GetI("tt_counts_per_rev", 4000), 40, 40000);
    c.tt.reverse = settings.GetB("tt_reverse", false);
    c.tt.autoTouch = settings.GetB("tt_auto_touch", true);
    c.tt.releaseMs = std::clamp(settings.GetF("tt_release_ms", 80.0f), 10.0f, 500.0f);
    c.tt.faderReverse = settings.GetB("tt_fader_reverse", false);
    for (int i = 0; i < 16; ++i)
        c.tt.buttons[i] = std::clamp(settings.GetI("tt_button_" + std::to_string(i), c.tt.buttons[i]), -1, kBindCount - 1);
    pitchRange = std::clamp(settings.GetI("pitch_range", 1), 0, 2);
    uiScale = std::clamp(settings.GetF("ui_scale", 1.0f), 0.75f, 1.6f);
    accent = std::clamp(settings.GetI("accent", 0), 0, 5);
    traceSeconds = std::clamp(settings.GetF("trace_seconds", 4.0f), 1.0f, 8.0f);
    waveSeconds = std::clamp(settings.GetF("wave_seconds", 3.0f), 0.5f, 20.0f);
    tooltips = settings.GetB("tooltips", true);
    showWelcome = !settings.GetB("welcomed", false);
    engine.loopDeck = settings.GetB("loop_deck", false);
    engine.faderRampMs = settings.GetF("fader_ramp_ms", 0.6f);
    engine.limiter = settings.GetB("limiter", true);
    themeDirty = true;
    rpm = settings.GetF("rpm", 33.333f);
    pitch = settings.GetF("pitch", 1.0f);
    view = std::clamp(settings.GetI("view", 0), 0, 1);
    audioDevice = settings.GetI("audio_device", -1);
    bufferFrames = settings.GetI("buffer_frames", 256);
    engine.deckVol = settings.GetF("deck_vol", 0.9f);
    engine.beatVol = settings.GetF("beat_vol", 0.55f);
    engine.masterVol = settings.GetF("master_vol", 0.85f);
    engine.motorStart = settings.GetF("motor_start", 0.12f);
    engine.motorStop = settings.GetF("motor_stop", 0.35f);
    engine.response = settings.GetF("response", 70.0f);
    engine.rpm = rpm;
    engine.pitch = pitch;
}

void App::SaveSettings() {
    if (settingsPath.empty()) return;
    auto& c = input.cfg;
    settings.SetI("mode", int(c.mode));
    settings.SetI("lt_role", int(c.ltRole));
    settings.SetB("right_stick", c.useRightStick);
    settings.SetB("position_axis_y", c.positionAxisY);
    settings.SetB("position_auto_touch", c.positionAutoTouch);
    settings.SetF("deadzone", c.deadzone);
    settings.SetF("engage", c.engage);
    settings.SetF("gearing", c.gearing);
    settings.SetF("position_range", c.posRange);
    settings.SetF("max_speed", c.maxSpeed);
    settings.SetF("trigger_range", c.trigRange);
    settings.SetB("fader_idle_open", c.faderIdleOpen);
    settings.SetI("fader_curve", int(c.curve));
    settings.SetF("fader_cut_in", c.cutIn);
    settings.SetB("circle_reverse", c.circleReverse);
    settings.SetF("release_gap", c.releaseGap);
    settings.SetF("speed_curve", c.speedCurve);
    settings.SetB("rumble", c.rumble);
    for (int b = 0; b < kBindCount; ++b)
        for (int k = 0; k < kBindSlots; ++k)
            settings.SetI("bind_" + std::to_string(b) + "_" + std::to_string(k), c.binds[b][k]);
    settings.SetS("tt_port", c.tt.port);
    settings.SetI("tt_counts_per_rev", c.tt.countsPerRev);
    settings.SetB("tt_reverse", c.tt.reverse);
    settings.SetB("tt_auto_touch", c.tt.autoTouch);
    settings.SetF("tt_release_ms", c.tt.releaseMs);
    settings.SetB("tt_fader_reverse", c.tt.faderReverse);
    for (int i = 0; i < 16; ++i) settings.SetI("tt_button_" + std::to_string(i), c.tt.buttons[i]);
    settings.SetI("pitch_range", pitchRange);
    settings.SetF("ui_scale", uiScale);
    settings.SetI("accent", accent);
    settings.SetF("trace_seconds", traceSeconds);
    settings.SetF("wave_seconds", waveSeconds);
    settings.SetB("tooltips", tooltips);
    settings.SetB("welcomed", !showWelcome || settings.GetB("welcomed", false));
    settings.SetB("loop_deck", engine.loopDeck);
    settings.SetF("fader_ramp_ms", engine.faderRampMs);
    settings.SetB("limiter", engine.limiter);
    settings.SetF("rpm", rpm);
    settings.SetF("pitch", pitch);
    settings.SetI("view", view);
    settings.SetS("beat_path", beatPath);
    settings.SetI("audio_device", audioDevice);
    settings.SetI("buffer_frames", bufferFrames);
    settings.SetF("deck_vol", engine.deckVol);
    settings.SetF("beat_vol", engine.beatVol);
    settings.SetF("master_vol", engine.masterVol);
    settings.SetF("motor_start", engine.motorStart);
    settings.SetF("motor_stop", engine.motorStop);
    settings.SetF("response", engine.response);
    if (Sample* d = Deck()) settings.SetS("deck", d->name);
    settings.samplePaths.clear();
    for (auto& s : library) {
        if (!s->builtin && !s->path.empty()) settings.samplePaths.push_back(s->path);
        double cue = s->cue.load() / engine.sampleRate;
        if (cue > 0.0005) settings.cues[SampleKey(*s)] = cue;
        else settings.cues.erase(SampleKey(*s));
    }
    settings.Save(settingsPath);
}

void App::ResetSettings() {
    int keepW = settings.GetI("win_w", 0), keepH = settings.GetI("win_h", 0);
    settings.Clear();
    settings.SetB("welcomed", true);
    if (keepW > 0) { settings.SetI("win_w", keepW); settings.SetI("win_h", keepH); }
    {
        std::lock_guard<std::mutex> lock(inputMutex);
        input.cfg = InputConfig();
        LoadSettingsIntoState();
        ui.cfg = input.cfg;
    }
    for (auto& s : library) s->cue = 0.0;
    ApplyBeat();
    RestartAudio();
    PushToast("All settings reset to defaults");
}

void App::Shutdown() {
    StopInputThread();
    turntable.Close();
    if (studio) {
        std::string text = beat::Serialize(studio->proj);
        std::string path = BeatsDir() + "/current.spbeat";
        SDL_SaveFile(path.c_str(), text.data(), text.size());
    }
    if (IsRecording()) ToggleRecord();
    engine.Stop();
    input.Shutdown();
}

// ---------------------------------------------------------------------------
// Library
// ---------------------------------------------------------------------------
void App::LoadFile(const std::string& path, bool quiet) {
    for (size_t i = 0; i < library.size(); ++i) {
        if (library[i]->path == path) {
            if (!quiet) SelectDeck(int(i));
            return;
        }
    }
    std::string err;
    auto s = LoadSampleFile(path, engine.sampleRate, err);
    if (!s) {
        if (!quiet) PushToast(err, true);
        return;
    }
    std::string name = s->name;
    auto cueIt = settings.cues.find(SampleKey(*s));
    if (cueIt != settings.cues.end()) s->cue = std::clamp(cueIt->second * engine.sampleRate, 0.0, double(s->frames - 1));
    library.push_back(std::move(s));
    if (!quiet) {
        SelectDeck(int(library.size()) - 1);
        PushToast("Loaded " + name);
    }
}

void App::QueueFiles(const std::vector<std::string>& paths) {
    std::lock_guard<std::mutex> lock(pendingMutex_);
    pending_.insert(pending_.end(), paths.begin(), paths.end());
}

static void SDLCALL OnFileDialog(void* userdata, const char* const* files, int) {
    if (!files) return;
    std::vector<std::string> v;
    for (int i = 0; files[i]; ++i) v.emplace_back(files[i]);
    static_cast<App*>(userdata)->QueueFiles(v);
}

void App::OpenFileDialog() {
    static const SDL_DialogFileFilter filters[] = {
        {"Audio files", "wav;mp3;flac"},
        {"All files", "*"},
    };
    SDL_ShowOpenFileDialog(OnFileDialog, this, window, filters, 2, nullptr, true);
}

void App::SelectDeck(int idx) {
    if (library.empty()) return;
    idx = std::clamp(idx, 0, int(library.size()) - 1);
    deckIndex = idx;
    engine.deckSample.store(library[idx].get(), std::memory_order_release);
}

void App::RemoveSample(int idx) {
    if (idx < 0 || idx >= (int)library.size() || library.size() <= 1) return;
    Sample* removed = library[idx].get();
    bool wasDeck = idx == deckIndex;
    bool wasBeat = idx == beatSource;
    graveyard.push_back(std::move(library[idx]));
    library.erase(library.begin() + idx);
    if (beatSource > idx) beatSource--;
    if (wasBeat) beatSource = -1;
    if (deckIndex > idx) deckIndex--;
    if (wasDeck) SelectDeck(std::min(idx, int(library.size()) - 1));
    else SelectDeck(deckIndex);
    ApplyBeat();
    (void)removed;
}

void App::UseAsBeat(int idx) {
    beatSource = idx;
    ApplyBeat();
    if (Sample* b = Beat()) PushToast("Beat: " + b->name);
}

void App::SetBeatBpm(float bpm) {
    studio->proj.bpm = std::clamp(std::round(bpm * 2) / 2, 50.0f, 200.0f);
    studio->MarkDirty();
}

void App::ApplyBeat() {
    engine.beatSample.store(Beat(), std::memory_order_release);
    engine.useSequencer = beatSource < 0;
}

void App::SelectPattern(int p) {
    studio->proj.current = ((p % beat::kPatterns) + beat::kPatterns) % beat::kPatterns;
    studio->MarkDirty();
}

std::string App::BeatsDir() const {
    std::string dir;
    if (char* pref = SDL_GetPrefPath("ScratchPad", "ScratchPad")) {
        dir = std::string(pref) + "beats";
        SDL_free(pref);
        SDL_CreateDirectory(dir.c_str());
    }
    return dir;
}

std::string App::KitsDir() const {
    std::string dir;
    if (char* pref = SDL_GetPrefPath("ScratchPad", "ScratchPad")) {
        dir = std::string(pref) + "kits";
        SDL_free(pref);
        SDL_CreateDirectory(dir.c_str());
    }
    return dir;
}

const Sample* App::LookupSound(const std::string& key) {
    const uint32_t sr = engine.sampleRate;
    auto kitDir = [&]() -> const KitInfo* { return studio->proj.kit.empty() ? nullptr : kits.Find(studio->proj.kit); };
    if (key.rfind("kit:", 0) == 0) {
        const KitInfo* k = kitDir();
        int t = SDL_atoi(key.c_str() + 4);
        if (!k || t < 0 || t >= beat::kDrumTracks || k->slots[t].empty()) return nullptr;
        return kits.GetSample(JoinPath(k->dir, k->slots[t]), sr);
    }
    if (key.rfind("kitfile:", 0) == 0) {
        const KitInfo* k = kitDir();
        return k ? kits.GetSample(JoinPath(k->dir, key.substr(8)), sr) : nullptr;
    }
    if (key.rfind("file:", 0) == 0) return kits.GetSample(key.substr(5), sr);
    for (auto& s : library)
        if (SampleKey(*s) == key) return s.get();
    return nullptr;
}

void App::SetKit(const std::string& name) {
    if (studio->proj.kit == name) return;
    studio->Checkpoint();
    studio->proj.kit = name;
    // Per-track picks from the previous kit don't exist in the new one
    for (auto& d : studio->proj.drums)
        if (d.sample.rfind("kitfile:", 0) == 0) d.sample.clear();
    studio->MarkDirty();
    PushToast(name.empty() ? std::string("Drums: ") + beat::StyleName(studio->proj.style) + " synth kit" : "Drums: " + name);
}

void SDLCALL OnKitFolderDialog(void* userdata, const char* const* files, int) {
    if (!files || !files[0]) return;
    App* app = static_cast<App*>(userdata);
    std::lock_guard<std::mutex> lock(app->pendingMutex_);
    app->pendingBeat_.push_back({2, files[0]});
}

void App::ImportKitDialog() {
    SDL_ShowOpenFolderDialog(OnKitFolderDialog, this, window, nullptr, false);
}

bool App::TakeKitImport(std::string& folder) {
    if (kitImports_.empty()) return false;
    folder = kitImports_.front();
    kitImports_.erase(kitImports_.begin());
    return true;
}

struct DrumFileReq { App* app; int track; };

void SDLCALL OnDrumFileDialog(void* userdata, const char* const* files, int) {
    auto* req = static_cast<DrumFileReq*>(userdata);
    if (files && files[0]) {
        std::lock_guard<std::mutex> lock(req->app->pendingMutex_);
        req->app->pendingBeat_.push_back({100 + req->track, files[0]});
    }
    delete req;
}

void App::ChooseDrumFileDialog(int track) {
    static const SDL_DialogFileFilter filters[] = {{"Audio", "wav;mp3;flac"}};
    SDL_ShowOpenFileDialog(OnDrumFileDialog, new DrumFileReq{this, track}, window, filters, 1, nullptr, false);
}

void App::PreviewSound(const Sample* s, float rate) {
    if (!s || s->frames < 2) return;
    studio->seq.Preview(s->data.data(), s->frames, 2, rate * float(s->sampleRate) / float(engine.sampleRate));
}

std::string App::BundleDirFor(const std::string& beatFile) const { return KitManager::BundleDirFor(beatFile); }

// Copies the beat's kit and any per-track sound files next to the beat file, so it sounds the
// same on another computer.
void App::BundleSounds(const std::string& beatFile) {
    std::string err;
    if (!kits.WriteBundle(studio->proj, BundleDirFor(beatFile), err))
        PushToast("Couldn't copy the drum sounds next to the beat: " + err, true);
}

void App::ResolveBundledSounds(const std::string& beatFile) {
    std::string msg = kits.ResolveBundle(studio->proj, BundleDirFor(beatFile), [this](const std::string& key) {
        for (auto& s : library)
            if (SampleKey(*s) == key) return true;
        return false;
    });
    studio->MarkDirty();
    if (!msg.empty()) PushToast(msg, msg.find("not") != std::string::npos);
}

void App::NewBeat(beat::Style style) {
    studio->Checkpoint();
    std::random_device rd;
    std::mt19937 rng(rd());
    beat::Project p;
    beat::Generate(p, 0, style, beat::GenPart::All, rng, true);
    beat::MakeVariation(p, 0, 1, rng);
    beat::MakeFill(p, 0, 2, rng);
    p.chainLen = 4;
    p.chain[0] = 0; p.chain[1] = 1; p.chain[2] = 0; p.chain[3] = 2;
    p.chainOn = studio->proj.chainOn;
    p.kit = studio->proj.kit; // a new beat keeps your drum kit
    studio->proj = p;
    studio->MarkDirty();
    beatPath.clear();
    char buf[128];
    SDL_snprintf(buf, sizeof buf, "New %s beat in %s %s", beat::StyleName(style), beat::KeyName(p.key), beat::ScaleName(p.scale));
    PushToast(buf);
}

void SDLCALL OnBeatDialog(void* userdata, const char* const* files, int) {
    if (!files || !files[0]) return;
    App* app = static_cast<App*>(userdata);
    std::lock_guard<std::mutex> lock(app->pendingMutex_);
    app->pendingBeat_.push_back({0, files[0]});
}

void SDLCALL OnBeatSaveDialog(void* userdata, const char* const* files, int) {
    if (!files || !files[0]) return;
    App* app = static_cast<App*>(userdata);
    std::string path = files[0];
    if (path.size() < 7 || path.compare(path.size() - 7, 7, ".spbeat") != 0) path += ".spbeat";
    std::lock_guard<std::mutex> lock(app->pendingMutex_);
    app->pendingBeat_.push_back({1, path});
}

void App::OpenBeatDialog() {
    static const SDL_DialogFileFilter filters[] = {{"ScratchPad beats", "spbeat"}};
    static std::string dir;
    dir = BeatsDir();
    SDL_ShowOpenFileDialog(OnBeatDialog, this, window, filters, 1, dir.c_str(), false);
}

void App::SaveBeatDialog() {
    static const SDL_DialogFileFilter filters[] = {{"ScratchPad beats", "spbeat"}};
    static std::string def;
    def = beatPath.empty() ? BeatsDir() + "/my-beat.spbeat" : beatPath;
    SDL_ShowSaveFileDialog(OnBeatSaveDialog, this, window, filters, 1, def.c_str());
}

static std::string FileName(const std::string& path) {
    size_t sl = path.find_last_of("/\\");
    return path.substr(sl == std::string::npos ? 0 : sl + 1);
}

void App::LoadBeat(const std::string& path) {
    std::string err;
    if (!studio->Load(path, err)) {
        PushToast("Could not open beat: " + err, true);
        return;
    }
    beatPath = path;
    ResolveBundledSounds(path);
    PushToast("Opened " + FileName(path));
}

void App::SaveBeat(const std::string& path) {
    std::string err;
    if (!studio->Save(path, err)) {
        PushToast("Could not save beat: " + err, true);
        return;
    }
    BundleSounds(path);
    beatPath = path;
    PushToast("Saved " + FileName(path));
}

void App::ExportBeat() {
    std::string err;
    auto s = studio->RenderLoop(err);
    if (!s) {
        PushToast("Export failed: " + err, true);
        return;
    }
    SDL_Time now = 0;
    SDL_GetCurrentTime(&now);
    SDL_DateTime dt{};
    SDL_TimeToDateTime(now, &dt, true);
    char name[96];
    SDL_snprintf(name, sizeof name, "/beat-%04d%02d%02d-%02d%02d%02d.wav", dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second);
    std::string path = RecordingsDir() + name;
    RecorderImpl w;
    bool ok = w.Start(path, engine.sampleRate);
    if (ok) {
        FloatRing empty(1024);
        w.WriteAll(s->data.data(), s->frames);
        w.Stop(empty);
        s->path = path;
    }
    double secs = s->Seconds();
    library.push_back(std::move(s));
    char msg[160];
    SDL_snprintf(msg, sizeof msg, ok ? "Exported a %.1fs loop to WAV - added to your samples" : "Couldn't write the WAV, but the %.1fs loop was added to your samples", secs);
    PushToast(msg, !ok);
}

// ---------------------------------------------------------------------------
// Transport
// ---------------------------------------------------------------------------
void App::ToggleMotor() {
    motorOn = !motorOn;
    engine.motorOn = motorOn;
}

void App::ToggleBeat() {
    beatOn = !beatOn;
    if (beatOn) engine.beatRestartSeq.fetch_add(1);
    engine.beatPlaying = beatOn;
}

void App::Seek(double frames) {
    engine.seekPos.store(frames);
    engine.seekSeq.fetch_add(1);
}

void App::SetCue() {
    if (Sample* d = Deck()) {
        d->cue.store(engine.outPos.load());
        PushToast("Cue set");
        std::lock_guard<std::mutex> lock(inputMutex);
        input.Rumble(0.25f, 40);
    }
}

void App::JumpToCue() {
    if (Sample* d = Deck()) {
        motorOn = false;
        engine.motorOn = false;
        Seek(d->cue.load());
    }
}

std::string App::RecordingsDir() const {
    std::string dir;
    if (const char* music = SDL_GetUserFolder(SDL_FOLDER_MUSIC)) dir = std::string(music) + "ScratchPad";
    if (dir.empty() || !SDL_CreateDirectory(dir.c_str())) {
        if (char* pref = SDL_GetPrefPath("ScratchPad", "ScratchPad")) {
            dir = std::string(pref) + "recordings";
            SDL_free(pref);
            SDL_CreateDirectory(dir.c_str());
        }
    }
    return dir;
}

bool App::IsRecording() const { return rec_->active; }

void App::ToggleRecord() {
    if (rec_->active) {
        engine.recording = false;
        rec_->Stop(engine.recordRing);
        lastRecording = rec_->path;
        double secs = double(rec_->frames) / engine.sampleRate;
        char buf[96];
        SDL_snprintf(buf, sizeof(buf), "Saved %.1fs recording", secs);
        PushToast(buf);
        return;
    }
    std::string dir = RecordingsDir();
    SDL_Time now = 0;
    SDL_GetCurrentTime(&now);
    SDL_DateTime dt{};
    SDL_TimeToDateTime(now, &dt, true);
    char name[96];
    SDL_snprintf(name, sizeof(name), "/scratch-%04d%02d%02d-%02d%02d%02d.wav", dt.year, dt.month, dt.day, dt.hour,
                 dt.minute, dt.second);
    engine.recordRing.Clear();
    if (!rec_->Start(dir + name, engine.sampleRate)) {
        PushToast("Could not create recording file", true);
        return;
    }
    recordStart = SDL_GetTicks() / 1000.0;
    engine.recording = true;
}

void App::OpenRecordingsFolder() {
    std::string dir = RecordingsDir();
    std::string url = "file:///" + (dir.size() && dir[0] == '/' ? dir.substr(1) : dir);
    SDL_OpenURL(url.c_str());
}

void App::RestartAudio() {
    if (!engine.Start(audioDevice, uint32_t(bufferFrames))) PushToast("Audio device failed to start", true);
}

void App::DoBind(int bind) {
    switch (Bind(bind)) {
        case Bind::Motor: DoAction(Action::MotorToggle); break;
        case Bind::SetCue: DoAction(Action::SetCue); break;
        case Bind::JumpCue: DoAction(Action::JumpCue); break;
        case Bind::PrevSample: DoAction(Action::PrevSample); break;
        case Bind::NextSample: DoAction(Action::NextSample); break;
        case Bind::PrevMode: DoAction(Action::PrevMode); break;
        case Bind::NextMode: DoAction(Action::NextMode); break;
        case Bind::Beat: DoAction(Action::BeatToggle); break;
        case Bind::Record: DoAction(Action::RecordToggle); break;
        case Bind::PrevPattern: SelectPattern(studio->proj.current - 1); break;
        case Bind::NextPattern: SelectPattern(studio->proj.current + 1); break;
        default: break; // Cut and Hand are hold functions, handled by the input thread
    }
}

void App::DoAction(Action a) {
    switch (a) {
        case Action::MotorToggle: ToggleMotor(); break;
        case Action::SetCue: SetCue(); break;
        case Action::JumpCue: JumpToCue(); break;
        case Action::PrevSample: SelectDeck((deckIndex - 1 + int(library.size())) % int(library.size())); break;
        case Action::NextSample: SelectDeck((deckIndex + 1) % int(library.size())); break;
        case Action::PrevMode:
        case Action::NextMode: {
            std::lock_guard<std::mutex> lock(inputMutex);
            int step = a == Action::NextMode ? 1 : 2;
            input.cfg.mode = ScratchMode((int(input.cfg.mode) + step) % 3);
            ui.cfg.mode = input.cfg.mode;
            break;
        }
        case Action::BeatToggle: ToggleBeat(); break;
        case Action::RecordToggle: ToggleRecord(); break;
    }
}

// ---------------------------------------------------------------------------
// Threads & polling
// ---------------------------------------------------------------------------
double App::Now() { return AppNow(); }

void App::StartInputThread() {
    if (inputRun_) return;
    inputRun_ = true;
    inputThread_ = std::thread([this] { InputLoop(); });
}

void App::StopInputThread() {
    if (!inputRun_) return;
    inputRun_ = false;
    if (inputThread_.joinable()) inputThread_.join();
}

void App::InputLoop() {
    double last = Now();
    while (inputRun_) {
        double now = Now();
        {
            std::lock_guard<std::mutex> lock(inputMutex);
            if (!input.simulate) SDL_UpdateGamepads();
            input.Update(now, std::clamp(now - last, 0.0, 0.05), engine);
            PushTrace(now);
        }
        last = now;
        double wait = 0.001 - (Now() - now);
        if (wait > 0.00005) SDL_DelayPrecise(Uint64(wait * 1e9));
    }
}

void App::PushTrace(double now) {
    // The engine publishes its position once per audio block; extrapolate between blocks
    // so the trace is smooth instead of a staircase.
    static double lastPos = -1, lastChange = 0;
    double pos = engine.outPos.load();
    if (pos != lastPos) { lastPos = pos; lastChange = now; }
    double blockSecs = double(std::max<uint32_t>(engine.PeriodFrames(), 64)) / engine.sampleRate;
    double ahead = std::min(now - lastChange, blockSecs);
    TracePoint& p = trace[traceHead];
    p.t = now;
    p.pos = float(pos / engine.sampleRate + engine.outVel.load() * ahead);
    p.gain = engine.outGain.load();
    p.touched = input.touched;
    traceHead = (traceHead + 1) % trace.size();
    traceCount = std::min(traceCount + 1, trace.size());
}

void App::BeginUiFrame(double now) {
    std::lock_guard<std::mutex> lock(inputMutex);
    ui = input;
    uiTrace.clear();
    size_t n = trace.size();
    size_t count = 0;
    while (count < traceCount && now - trace[(traceHead + n - 1 - count) % n].t < 4.5) ++count;
    for (size_t i = count; i-- > 0;) uiTrace.push_back(trace[(traceHead + n - 1 - i) % n]);
}

void App::EndUiFrame(bool mouseActive, double mouseDelta) {
    engine.rpm = rpm;
    engine.pitch = pitch;
    std::lock_guard<std::mutex> lock(inputMutex);
    input.cfg = ui.cfg;
    input.keyCut = ui.keyCut;
    input.MouseScratch(mouseActive, mouseDelta);
}

void App::PollMain() {
    std::vector<std::string> files;
    {
        std::lock_guard<std::mutex> lock(pendingMutex_);
        files.swap(pending_);
    }
    std::vector<std::pair<int, std::string>> beats;
    {
        std::lock_guard<std::mutex> lock(pendingMutex_);
        beats.swap(pendingBeat_);
    }
    for (auto& f : files) {
        if (f.size() > 7 && f.compare(f.size() - 7, 7, ".spbeat") == 0) LoadBeat(f);
        else LoadFile(f, false);
    }
    for (auto& b : beats) {
        if (b.first == 0) LoadBeat(b.second);
        else if (b.first == 1) SaveBeat(b.second);
        else if (b.first == 2) kitImports_.push_back(b.second);
        else if (b.first >= 100 && b.first < 100 + beat::kDrumTracks) {
            int t = b.first - 100;
            if (!LookupSound("file:" + b.second)) {
                PushToast("Couldn't read " + BaseName(b.second), true);
                continue;
            }
            studio->Checkpoint();
            studio->proj.drums[t].sample = "file:" + b.second;
            studio->MarkDirty();
            studio->seq.Audition(t);
        }
    }
    rec_->Drain(engine.recordRing);

    // Beat Lab: publish edits to the audio thread, autosave now and then
    studio->Publish([this](const std::string& key) { return LookupSound(key); });
    double t = Now();
    if (t > nextAutosave_) {
        nextAutosave_ = t + 20.0;
        if (studio->Version() != autosavedVersion_) {
            autosavedVersion_ = studio->Version();
            std::string text = beat::Serialize(studio->proj);
            std::string path = BeatsDir() + "/current.spbeat";
            SDL_SaveFile(path.c_str(), text.data(), text.size());
        }
    }

    // Hardware turntable: hot-plug and button presses
    switch (turntable.Poll(Now(), ui.cfg.tt.port)) {
        case MidiTurntable::Event::Connected: {
            std::string dev = turntable.DeviceName();
            PushToast((dev.empty() ? "Turntable" : dev) + " connected: " + turntable.PortName());
            break;
        }
        case MidiTurntable::Event::Disconnected: PushToast("Turntable disconnected", true); break;
        default: break;
    }
    for (int idx : turntable.TakePresses())
        if (idx >= 0 && idx < 16) DoBind(ui.cfg.tt.buttons[idx]);
}
