#pragma once
#include <SDL3/SDL.h>
#include <string>
#include <vector>

class AudioEngine;
class MidiTurntable;

enum class ScratchMode { Circle = 0, Position = 1, Speed = 2, Count = 3 };
enum class LtRole { Scratch = 0, Fader = 1, Off = 2 };
enum class FaderCurve { Cut = 0, Fast = 1, Smooth = 2 };

enum class Action {
    MotorToggle, SetCue, JumpCue, PrevSample, NextSample, PrevMode, NextMode, BeatToggle, RecordToggle
};

// Remappable controller functions. Cut and Hand are "hold" functions, the rest fire on press.
enum class Bind {
    Cut = 0, Hand, Motor, SetCue, JumpCue, PrevSample, NextSample, PrevMode, NextMode, Beat, Record,
    PrevPattern, NextPattern, // Beat Lab
    Count
};
constexpr int kBindCount = int(Bind::Count);
constexpr int kBindSlots = 2;

const char* BindName(Bind b);
const char* ButtonName(int sdlButton); // Xbox-style label, "-" for none

// Settings for the hardware turntable (ScratchPad Turntable over USB MIDI)
struct TurntableConfig {
    std::string port = "auto";  // "auto", "off" or a MIDI port name
    int countsPerRev = 4000;    // 4 x encoder pulses per revolution
    bool reverse = false;
    bool autoTouch = true;      // platter movement grabs the record
    float releaseMs = 80.0f;    // auto-touch: let go after this long without movement
    bool faderReverse = false;
    int buttons[16];            // Bind index per turntable button, -1 = none
    TurntableConfig() { ResetButtons(); }
    void ResetButtons();
};

struct InputConfig {
    ScratchMode mode = ScratchMode::Circle;
    LtRole ltRole = LtRole::Scratch;
    bool useRightStick = false;
    bool positionAxisY = false;    // false: left/right, true: up/down
    bool positionAutoTouch = true; // touching the stick = touching the record
    bool circleReverse = false;    // counter-clockwise = forward
    float deadzone = 0.10f;
    float engage = 0.55f;          // circle mode: how far out the stick must be to grab the record
    float releaseGap = 0.15f;      // circle mode: how far inside the grab radius before letting go
    float gearing = 0.5f;          // circle mode: platter turns per stick turn
    float posRange = 0.25f;        // position mode: platter turns for full stick throw
    float maxSpeed = 2.5f;         // speed mode: top speed (x normal)
    float speedCurve = 1.6f;       // speed mode: response exponent (1 = linear)
    float trigRange = 0.2f;        // LT scratch: platter turns for a full pull
    bool faderIdleOpen = true;     // sound on when the trigger is released
    FaderCurve curve = FaderCurve::Cut;
    float cutIn = 0.12f;           // trigger travel before the fader switches
    bool rumble = true;
    int binds[kBindCount][kBindSlots];
    TurntableConfig tt;

    InputConfig() { ResetBindings(); }
    void ResetBindings();
};

// Reads the controller (and mouse/keyboard fallbacks) and drives the engine.
class InputSystem {
public:
    InputConfig cfg;

    // Live state, for the UI
    bool connected = false;
    std::string padName;
    float sx = 0, sy = 0;   // scratch stick
    float lt = 0, rt = 0;
    bool holdTouch = false; // "hand on record" buttons
    bool cutHeld = false;   // cut buttons
    bool keyCut = false;    // Space
    bool mouseTouch = false;
    bool touched = false;
    bool circleEngaged = false;
    double hand = 0.0;      // accumulated platter revolutions from all hands
    float faderPress = 0;   // 0..1 combined fader actuation
    float gain = 1;         // resulting gate

    bool simulate = false;  // drive with a synthetic performance (screenshots/demo)

    // Hardware turntable (owned by App; the pointer is copied into UI snapshots but only used here)
    MidiTurntable* turntable = nullptr;
    bool ttConnected = false;
    bool ttTouched = false;
    float ttFader = -1;     // 0..1 as received, -1 = none yet
    float ttRpm = 0;
    uint32_t ttHeld = 0;

    // Recent stick positions (one per poll, ~1 kHz) for the UI trail
    static constexpr int kHist = 512;
    float histX[kHist] = {}, histY[kHist] = {};
    int histHead = 0, histCount = 0;

    void OpenFirstAvailable();
    bool OnGamepadAdded(SDL_JoystickID id);   // true if it became the active pad
    bool OnGamepadRemoved(SDL_JoystickID id); // true if the active pad went away
    void OnButton(SDL_JoystickID id, Uint8 button, bool down, std::vector<Action>& actions);
    bool IsActivePad(SDL_JoystickID id) const { return pad_ && id == padId_; }
    void MouseScratch(bool active, double deltaRevs);
    void Update(double now, double dt, AudioEngine& eng);
    void Rumble(float strength, int ms);
    void Shutdown();

private:
    bool BindDown(Bind b) const;
    SDL_Gamepad* pad_ = nullptr;
    SDL_JoystickID padId_ = 0;
    double prevAngle_ = 0;
    bool posActive_ = false;
    float prevV_ = 0;
    bool ltActive_ = false;
    float prevLt_ = 0;
    bool prevTouched_ = false;
    double pendingBase_ = 0;
    bool hasPendingBase_ = false;
    int64_t ttLastCounts_ = 0;
    bool ttSynced_ = false;
    int64_t ttRpmCounts_ = 0;
    double ttRpmTime_ = 0;
};

const char* ModeName(ScratchMode m);
const char* ModeHelp(ScratchMode m);
