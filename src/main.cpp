#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "app.h"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include "ui.h"

int RunSelfTest(const char* wavOut); // selftest.cpp

// Draws the app icon (a record with an orange label and cue sticker) into an RGBA surface.
static SDL_Surface* MakeIcon(int n) {
    SDL_Surface* surf = SDL_CreateSurface(n, n, SDL_PIXELFORMAT_RGBA32);
    if (!surf) return nullptr;
    const int ss = 4; // supersampling
    for (int y = 0; y < n; ++y) {
        Uint8* row = static_cast<Uint8*>(surf->pixels) + y * surf->pitch;
        for (int x = 0; x < n; ++x) {
            float r = 0, gg = 0, b = 0, a = 0;
            for (int sy = 0; sy < ss; ++sy)
                for (int sx = 0; sx < ss; ++sx) {
                    float u = ((x + (sx + 0.5f) / ss) / n - 0.5f) * 2.0f;
                    float v = ((y + (sy + 0.5f) / ss) / n - 0.5f) * 2.0f;
                    float d = std::sqrt(u * u + v * v);
                    if (d > 0.96f) continue;
                    float cr = 0.07f, cg = 0.07f, cb = 0.085f;
                    if (d > 0.42f && std::fmod(d * 40.0f, 1.0f) < 0.22f) { cr += 0.05f; cg += 0.05f; cb += 0.06f; }
                    // cue sticker: a strip toward the upper right
                    float ang = std::atan2(v, u) + 4.2f; // rotate so the sticker sits near 1 o'clock
                    float px = std::cos(ang) * d, py = std::sin(ang) * d;
                    if (d > 0.42f && d < 0.9f && px < 0 && std::fabs(py) < 0.045f && px < -0.1f) { cr = cg = cb = 0.95f; }
                    if (d < 0.40f) { cr = 1.0f; cg = 0.37f; cb = 0.23f; }     // label
                    if (d < 0.09f) { cr = 0.78f; cg = 0.27f; cb = 0.17f; }    // label centre
                    if (d < 0.035f) { cr = 0.85f; cg = 0.85f; cb = 0.88f; }   // spindle
                    r += cr; gg += cg; b += cb; a += 1;
                }
            float k = 1.0f / (ss * ss);
            Uint8* px = row + x * 4;
            if (a > 0) {
                px[0] = Uint8(std::min(255.0f, r / a * 255)); px[1] = Uint8(std::min(255.0f, gg / a * 255));
                px[2] = Uint8(std::min(255.0f, b / a * 255)); px[3] = Uint8(a * k * 255);
            } else {
                px[0] = px[1] = px[2] = px[3] = 0;
            }
        }
    }
    return surf;
}


int main(int argc, char** argv) {
    const char* screenshot = nullptr;
    bool demo = false;
    double quitAfter = -1; // --quit-after N: run normally, then exit cleanly (smoke tests)
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--selftest")) return RunSelfTest(i + 1 < argc ? argv[i + 1] : nullptr);
        if (!std::strcmp(argv[i], "--render-styles") && i + 1 < argc) { int RenderStyleDemo(const char*); return RenderStyleDemo(argv[i + 1]); }
        if (!std::strcmp(argv[i], "--screenshot") && i + 1 < argc) screenshot = argv[++i];
        if (!std::strcmp(argv[i], "--demo")) demo = true;
        if (!std::strcmp(argv[i], "--quit-after") && i + 1 < argc) quitAfter = std::atof(argv[++i]);
    }

    SDL_SetAppMetadata("ScratchPad", SCRATCHPAD_VERSION, "io.github.scratchpad");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (screenshot) SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }

    SDL_DisplayID display = SDL_GetPrimaryDisplay();
    float scale = SDL_GetDisplayContentScale(display);
    if (scale <= 0.0f) scale = 1.0f;
    int winW = int(1440 * scale), winH = int(900 * scale);
    bool startMaximized = false;
    if (!screenshot) {
        Settings pre;
        if (char* pref = SDL_GetPrefPath("ScratchPad", "ScratchPad")) {
            pre.Load(std::string(pref) + "settings.ini");
            SDL_free(pref);
        }
        winW = pre.GetI("win_w", winW);
        winH = pre.GetI("win_h", winH);
        startMaximized = pre.GetB("win_max", false);
    }
    SDL_Rect usable;
    if (!screenshot && SDL_GetDisplayUsableBounds(display, &usable)) {
        winW = std::min(winW, usable.w - 40);
        winH = std::min(winH, usable.h - 60);
    }
    SDL_Window* window = SDL_CreateWindow("ScratchPad", winW, winH,
                                          SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        return 1;
    }
    SDL_SetWindowMinimumSize(window, int(1080 * scale), int(680 * scale));
    if (SDL_Surface* icon = MakeIcon(128)) {
        SDL_SetWindowIcon(window, icon);
        SDL_DestroySurface(icon);
    }
    SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
    if (!renderer) {
        SDL_Log("SDL_CreateRenderer failed: %s", SDL_GetError());
        return 1;
    }
    SDL_SetRenderVSync(renderer, 0); // we pace frames ourselves so input can be polled at ~1 kHz
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    if (startMaximized) SDL_MaximizeWindow(window);
    SDL_ShowWindow(window);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    UiInit(scale);
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

    App app;
    app.window = window;
    app.Init(!screenshot);
    app.input.simulate = screenshot || demo;
    app.input.OpenFirstAvailable();
    app.ui = app.input;
    if (!app.engine.Start(app.audioDevice, uint32_t(app.bufferFrames))) app.PushToast("Audio failed to start", true);
    if (app.engine.IsNullBackend()) app.PushToast("No audio output found - running silent", true);
    if (screenshot) {
        app.showWelcome = SDL_getenv("SCRATCHPAD_SHOT_WELCOME") != nullptr;
        app.tooltips = false;
        if (const char* v = SDL_getenv("SCRATCHPAD_SHOT_VIEW")) app.view = SDL_atoi(v);
        if (const char* t = SDL_getenv("SCRATCHPAD_SHOT_TRACK")) { void BeatLabSelectTrack(int); BeatLabSelectTrack(SDL_atoi(t)); }
        if (const char* a = SDL_getenv("SCRATCHPAD_SHOT_ACCENT")) { app.accent = SDL_atoi(a); app.themeDirty = true; }
        if (const char* k = SDL_getenv("SCRATCHPAD_SHOT_KITS")) app.kits.Scan(k);
        if (const char* k = SDL_getenv("SCRATCHPAD_SHOT_KIT")) { app.studio->proj.kit = k; app.studio->MarkDirty(); }
        app.ToggleBeat();
        if (Sample* d = app.Deck()) { d->cue = 0.3 * app.engine.sampleRate; app.Seek(d->cue); }
        app.PushToast("Loaded Ahhh (synth vocal)");
        if (const char* m = SDL_getenv("SCRATCHPAD_SHOT_MODE")) app.input.cfg.mode = ScratchMode(SDL_atoi(m) % 3);
        app.ui = app.input;
    }

    float refresh = 60.0f;
    if (const SDL_DisplayMode* dm = SDL_GetCurrentDisplayMode(display)) if (dm->refresh_rate > 1) refresh = dm->refresh_rate;
    const double frameInterval = 1.0 / std::clamp(refresh, 60.0f, 165.0f);
    app.StartInputThread();

    std::vector<Action> actions;
    double lastFrame = -1;
    bool done = false;
    while (!done) {
        SDL_Event e;
        bool gotEvent = SDL_WaitEventTimeout(&e, 2);
        while (gotEvent) {
            ImGui_ImplSDL3_ProcessEvent(&e);
            switch (e.type) {
                case SDL_EVENT_QUIT: done = true; break;
                case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                    if (e.window.windowID == SDL_GetWindowID(window)) done = true;
                    break;
                case SDL_EVENT_DROP_FILE:
                    if (e.drop.data) app.LoadFile(e.drop.data);
                    break;
                case SDL_EVENT_GAMEPAD_ADDED: {
                    std::string name;
                    {
                        std::lock_guard<std::mutex> lock(app.inputMutex);
                        if (app.input.OnGamepadAdded(e.gdevice.which)) name = app.input.padName;
                    }
                    if (!name.empty()) app.PushToast("Controller connected: " + name);
                    break;
                }
                case SDL_EVENT_GAMEPAD_REMOVED: {
                    bool lost, still;
                    std::string name;
                    {
                        std::lock_guard<std::mutex> lock(app.inputMutex);
                        lost = app.input.OnGamepadRemoved(e.gdevice.which);
                        still = app.input.connected;
                        name = app.input.padName;
                    }
                    if (lost) app.PushToast(still ? "Switched to " + name : "Controller disconnected", !still);
                    break;
                }
                case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
                case SDL_EVENT_GAMEPAD_BUTTON_UP: {
                    bool capture = false;
                    {
                        std::lock_guard<std::mutex> lock(app.inputMutex);
                        capture = e.gbutton.down && UiWantsButton() && app.input.IsActivePad(e.gbutton.which);
                        if (!capture) app.input.OnButton(e.gbutton.which, e.gbutton.button, e.gbutton.down, actions);
                    }
                    if (capture) UiCaptureButton(app, e.gbutton.button);
                    break;
                }
                default: break;
            }
            gotEvent = SDL_PollEvent(&e);
        }
        for (Action a : actions) app.DoAction(a);
        actions.clear();

        app.PollMain();
        double now = App::Now();
        if (quitAfter > 0 && now > quitAfter) done = true;

        bool minimized = SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED;
        if (!minimized && now - lastFrame >= frameInterval) {
            lastFrame = now;
            UiPreFrame(app);
            ImGui_ImplSDLRenderer3_NewFrame();
            ImGui_ImplSDL3_NewFrame();
            ImGui::NewFrame();
            app.BeginUiFrame(now);
            static bool shotSettings = screenshot && SDL_getenv("SCRATCHPAD_SHOT_SETTINGS");
            if (shotSettings && now > 3.0) { UiOpenSettings(app, SDL_atoi(SDL_getenv("SCRATCHPAD_SHOT_SETTINGS"))); shotSettings = false; }
            static bool shotKit = screenshot && (SDL_getenv("SCRATCHPAD_SHOT_IMPORT") || SDL_getenv("SCRATCHPAD_SHOT_MANAGE"));
            if (shotKit && now > 3.0) {
                void BeatLabShowKitDialog(App&, const char* importFolder);
                BeatLabShowKitDialog(app, SDL_getenv("SCRATCHPAD_SHOT_IMPORT"));
                shotKit = false;
            }
            UiHandleKeys(app);
            UiDraw(app, now);
            bool mouseActive = false;
            double mouseDelta = 0;
            UiTakeMouse(mouseActive, mouseDelta);
            app.EndUiFrame(mouseActive, mouseDelta);
            ImGui::Render();
            SDL_SetRenderScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
            SDL_SetRenderDrawColor(renderer, 11, 12, 15, 255);
            SDL_RenderClear(renderer);
            ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
            if (screenshot && now > 4.5) {
                if (SDL_Surface* surf = SDL_RenderReadPixels(renderer, nullptr)) {
                    SDL_SaveBMP(surf, screenshot);
                    SDL_DestroySurface(surf);
                }
                done = true;
            }
            SDL_RenderPresent(renderer);
        }
        // Sleep until the next frame is due (events wake us early)
        double wait = lastFrame + frameInterval - App::Now();
        if (wait > 0.0005) SDL_DelayPrecise(Uint64(std::min(wait, 0.004) * 1e9));
    }

    app.StopInputThread();
    if (!screenshot) {
        bool maxed = SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED;
        app.settings.SetB("win_max", maxed);
        if (!maxed) {
            int w = 0, h = 0;
            SDL_GetWindowSize(window, &w, &h);
            app.settings.SetI("win_w", w);
            app.settings.SetI("win_h", h);
        }
        app.SaveSettings();
    }
    app.Shutdown();
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
