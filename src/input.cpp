#include "input.h"

#include <algorithm>
#include <cmath>

#include "engine.h"
#include "midi_turntable.h"

static constexpr double kPi = 3.14159265358979323846;

const char* ModeName(ScratchMode m) {
    switch (m) {
        case ScratchMode::Circle: return "Circle";
        case ScratchMode::Position: return "Position";
        case ScratchMode::Speed: return "Speed";
        default: return "?";
    }
}

const char* ModeHelp(ScratchMode m) {
    switch (m) {
        case ScratchMode::Circle:
            return "Push the stick to the rim and roll it around: the angle is the record. Clockwise = forward. "
                   "Let go and the record is released.";
        case ScratchMode::Position:
            return "Stick position = record position, like moving your hand on the vinyl. "
                   "Letting the stick snap back plays a spring-back scratch; hold the hand button (LB/RB) to grab first.";
        case ScratchMode::Speed:
            return "Stick deflection = record speed. Gentle pushes nudge, full throw rips. "
                   "Centered stick hands the record back to the motor.";
        default: return "";
    }
}

const char* BindName(Bind b) {
    switch (b) {
        case Bind::Cut: return "Cut (hold)";
        case Bind::Hand: return "Hand on record (hold)";
        case Bind::Motor: return "Motor start / stop";
        case Bind::SetCue: return "Set cue";
        case Bind::JumpCue: return "Back to cue";
        case Bind::PrevSample: return "Previous sample";
        case Bind::NextSample: return "Next sample";
        case Bind::PrevMode: return "Previous scratch mode";
        case Bind::NextMode: return "Next scratch mode";
        case Bind::Beat: return "Beat on / off";
        case Bind::Record: return "Record";
        case Bind::PrevPattern: return "Previous beat pattern";
        case Bind::NextPattern: return "Next beat pattern";
        default: return "?";
    }
}

const char* ButtonName(int b) {
    switch (b) {
        case SDL_GAMEPAD_BUTTON_SOUTH: return "A";
        case SDL_GAMEPAD_BUTTON_EAST: return "B";
        case SDL_GAMEPAD_BUTTON_WEST: return "X";
        case SDL_GAMEPAD_BUTTON_NORTH: return "Y";
        case SDL_GAMEPAD_BUTTON_BACK: return "Back";
        case SDL_GAMEPAD_BUTTON_GUIDE: return "Guide";
        case SDL_GAMEPAD_BUTTON_START: return "Start";
        case SDL_GAMEPAD_BUTTON_LEFT_STICK: return "L stick click";
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return "R stick click";
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return "LB";
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return "RB";
        case SDL_GAMEPAD_BUTTON_DPAD_UP: return "D-pad up";
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return "D-pad down";
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return "D-pad left";
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return "D-pad right";
        case SDL_GAMEPAD_BUTTON_MISC1: return "Share";
        case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1: return "Paddle R1";
        case SDL_GAMEPAD_BUTTON_LEFT_PADDLE1: return "Paddle L1";
        case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2: return "Paddle R2";
        case SDL_GAMEPAD_BUTTON_LEFT_PADDLE2: return "Paddle L2";
        case SDL_GAMEPAD_BUTTON_TOUCHPAD: return "Touchpad";
        default: return b < 0 ? "-" : "Button";
    }
}

void InputConfig::ResetBindings() {
    for (auto& b : binds) b[0] = b[1] = -1;
    auto set = [&](Bind b, int a, int c = -1) { binds[int(b)][0] = a; binds[int(b)][1] = c; };
    set(Bind::Cut, SDL_GAMEPAD_BUTTON_SOUTH);
    set(Bind::Hand, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    set(Bind::Motor, SDL_GAMEPAD_BUTTON_EAST);
    set(Bind::SetCue, SDL_GAMEPAD_BUTTON_WEST);
    set(Bind::JumpCue, SDL_GAMEPAD_BUTTON_NORTH);
    set(Bind::PrevSample, SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    set(Bind::NextSample, SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    set(Bind::PrevMode, SDL_GAMEPAD_BUTTON_DPAD_UP);
    set(Bind::NextMode, SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    set(Bind::Beat, SDL_GAMEPAD_BUTTON_START);
    set(Bind::Record, SDL_GAMEPAD_BUTTON_BACK);
}

void TurntableConfig::ResetButtons() {
    static const Bind defaults[16] = {
        Bind::Motor,      Bind::JumpCue,    Bind::SetCue, Bind::Record,  // K1 K2 K3 K4
        Bind::Hand,       Bind::Cut,        Bind::NextSample, Bind::PrevSample, // P1 P2 P3 P4
        Bind::Beat,       Bind::Count,      Bind::NextMode, Bind::NextSample, // Start Home Select Down
        Bind::PrevSample, Bind::Beat,       Bind::PrevPattern, Bind::NextPattern, // Up A2 L3 R3
    };
    for (int i = 0; i < 16; ++i) buttons[i] = defaults[i] == Bind::Count ? -1 : int(defaults[i]);
}

static float Axis(SDL_Gamepad* p, SDL_GamepadAxis a) {
    return std::clamp(SDL_GetGamepadAxis(p, a) / 32767.0f, -1.0f, 1.0f);
}

void InputSystem::OpenFirstAvailable() {
    if (pad_) return;
    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    if (ids) {
        for (int i = 0; i < count && !pad_; ++i) OnGamepadAdded(ids[i]);
        SDL_free(ids);
    }
}

bool InputSystem::OnGamepadAdded(SDL_JoystickID id) {
    if (pad_) return false;
    pad_ = SDL_OpenGamepad(id);
    if (!pad_) return false;
    padId_ = id;
    connected = true;
    const char* n = SDL_GetGamepadName(pad_);
    padName = n ? n : "Gamepad";
    return true;
}

bool InputSystem::OnGamepadRemoved(SDL_JoystickID id) {
    if (!pad_ || id != padId_) return false;
    SDL_CloseGamepad(pad_);
    pad_ = nullptr;
    connected = false;
    padName.clear();
    holdTouch = cutHeld = false;
    OpenFirstAvailable();
    return true;
}

void InputSystem::Shutdown() {
    if (pad_) SDL_CloseGamepad(pad_);
    pad_ = nullptr;
}

void InputSystem::Rumble(float strength, int ms) {
    if (pad_ && cfg.rumble) {
        Uint16 v = Uint16(std::clamp(strength, 0.0f, 1.0f) * 65535);
        SDL_RumbleGamepad(pad_, v, v, Uint32(ms));
    }
}

bool InputSystem::BindDown(Bind b) const {
    if (!pad_) return false;
    for (int k = 0; k < kBindSlots; ++k) {
        int btn = cfg.binds[int(b)][k];
        if (btn >= 0 && SDL_GetGamepadButton(pad_, SDL_GamepadButton(btn))) return true;
    }
    return false;
}

void InputSystem::OnButton(SDL_JoystickID id, Uint8 button, bool down, std::vector<Action>& actions) {
    if (!pad_ || id != padId_) return;
    // Hold functions: SDL has already updated the button state when the event arrives
    cutHeld = BindDown(Bind::Cut);
    holdTouch = BindDown(Bind::Hand);
    if (!down) return;
    static const struct { Bind b; Action a; } presses[] = {
        {Bind::Motor, Action::MotorToggle}, {Bind::SetCue, Action::SetCue},       {Bind::JumpCue, Action::JumpCue},
        {Bind::PrevSample, Action::PrevSample}, {Bind::NextSample, Action::NextSample},
        {Bind::PrevMode, Action::PrevMode},   {Bind::NextMode, Action::NextMode}, {Bind::Beat, Action::BeatToggle},
        {Bind::Record, Action::RecordToggle},
    };
    for (auto& p : presses)
        for (int k = 0; k < kBindSlots; ++k)
            if (cfg.binds[int(p.b)][k] == button) actions.push_back(p.a);
}

void InputSystem::MouseScratch(bool active, double deltaRevs) {
    // Called before Update on the same thread: mouse motion in this call counts from the touch start
    if (active && !mouseTouch && !prevTouched_) pendingBase_ = hand, hasPendingBase_ = true;
    mouseTouch = active;
    if (active) hand += deltaRevs;
}

void InputSystem::Update(double now, double dt, AudioEngine& eng) {
    const double handAtStart = hasPendingBase_ ? pendingBase_ : hand;
    hasPendingBase_ = false;
    float lx = 0, ly = 0, rx = 0, ry = 0;
    lt = rt = 0;
    if (simulate) {
        // A synthetic "chirp"-style performance: forward/back strokes on the rim with fader cuts.
        double ph = std::sin(2 * kPi * 1.7 * now);
        double ang = -kPi / 2 + 1.1 * ph;
        lx = float(std::cos(ang) * 0.97);
        ly = float(std::sin(ang) * 0.97);
        rt = (std::fmod(now * 3.4, 1.0) < 0.45) ? 0.9f : 0.0f;
    } else if (pad_) {
        lx = Axis(pad_, SDL_GAMEPAD_AXIS_LEFTX);
        ly = Axis(pad_, SDL_GAMEPAD_AXIS_LEFTY);
        rx = Axis(pad_, SDL_GAMEPAD_AXIS_RIGHTX);
        ry = Axis(pad_, SDL_GAMEPAD_AXIS_RIGHTY);
        lt = std::clamp(SDL_GetGamepadAxis(pad_, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) / 32767.0f, 0.0f, 1.0f);
        rt = std::clamp(SDL_GetGamepadAxis(pad_, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) / 32767.0f, 0.0f, 1.0f);
    }
    sx = cfg.useRightStick ? rx : lx;
    sy = cfg.useRightStick ? ry : ly;
    histX[histHead] = sx;
    histY[histHead] = sy;
    histHead = (histHead + 1) % kHist;
    histCount = std::min(histCount + 1, kHist);

    bool stickTouch = false;
    switch (cfg.mode) {
        case ScratchMode::Circle: {
            float mag = std::hypot(sx, sy);
            if (!circleEngaged && mag > cfg.engage) {
                circleEngaged = true;
                prevAngle_ = std::atan2(sy, sx);
            } else if (circleEngaged && mag < std::max(0.05f, cfg.engage - cfg.releaseGap)) {
                circleEngaged = false;
            }
            if (circleEngaged) {
                double a = std::atan2(sy, sx); // screen Y points down, so this grows clockwise
                double d = a - prevAngle_;
                while (d > kPi) d -= 2 * kPi;
                while (d < -kPi) d += 2 * kPi;
                prevAngle_ = a;
                hand += d / (2 * kPi) * cfg.gearing * (cfg.circleReverse ? -1.0 : 1.0);
                stickTouch = true;
            }
            posActive_ = false;
            break;
        }
        case ScratchMode::Position: {
            float v = cfg.positionAxisY ? -sy : sx;
            bool active = holdTouch || (cfg.positionAutoTouch && std::fabs(v) > cfg.deadzone);
            if (active && !posActive_) prevV_ = v;
            if (active) hand += double(v - prevV_) * cfg.posRange;
            prevV_ = v;
            posActive_ = active;
            stickTouch = active;
            circleEngaged = false;
            break;
        }
        case ScratchMode::Speed: {
            float v = cfg.positionAxisY ? -sy : sx;
            float m = std::fabs(v);
            if (m > cfg.deadzone) {
                float k = std::pow((m - cfg.deadzone) / (1.0f - cfg.deadzone), cfg.speedCurve) * cfg.maxSpeed;
                hand += double(v < 0 ? -k : k) * (eng.rpm.load() / 60.0) * dt;
                stickTouch = true;
            }
            circleEngaged = false;
            posActive_ = false;
            break;
        }
        default: break;
    }

    // LT baby-scratch: pull = forward, release = back
    if (cfg.ltRole == LtRole::Scratch) {
        if (!ltActive_ && lt > 0.03f) { ltActive_ = true; prevLt_ = lt; }
        else if (ltActive_ && lt < 0.015f) ltActive_ = false;
        if (ltActive_) { hand += double(lt - prevLt_) * cfg.trigRange; prevLt_ = lt; }
    } else {
        ltActive_ = false;
    }

    // Hardware turntable: the platter is 1:1 with the virtual record
    bool ttHand = false, ttCut = false;
    float ttPress = 0;
    ttTouched = false;
    ttConnected = turntable && turntable->Connected();
    if (turntable) {
        const TurntableConfig& tc = cfg.tt;
        int64_t c = turntable->counts.load(std::memory_order_acquire);
        if (!ttSynced_) { ttLastCounts_ = ttRpmCounts_ = c; ttRpmTime_ = now; ttSynced_ = true; }
        int64_t d = c - ttLastCounts_;
        ttLastCounts_ = c;
        // A phone announces its own resolution; the hardware uses the setting
        const int announced = turntable->announcedCpr.load(std::memory_order_acquire);
        const int cpr = announced > 0 ? announced : tc.countsPerRev;
        if (d != 0 && cpr > 0) hand += double(d) / cpr * (tc.reverse ? -1.0 : 1.0);
        if (now - ttRpmTime_ >= 0.1) {
            ttRpm = float(double(c - ttRpmCounts_) / std::max(1, cpr) / (now - ttRpmTime_) * 60.0) *
                    (tc.reverse ? -1.0f : 1.0f);
            ttRpmCounts_ = c;
            ttRpmTime_ = now;
        }
        ttHeld = turntable->held.load();
        for (int i = 0; i < 16; ++i) {
            if (!(ttHeld & (1u << i))) continue;
            if (tc.buttons[i] == int(Bind::Hand)) ttHand = true;
            if (tc.buttons[i] == int(Bind::Cut)) ttCut = true;
        }
        bool moving = (now - turntable->lastMotion.load()) * 1000.0 < tc.releaseMs;
        ttTouched = ttHand || turntable->touch.load(std::memory_order_acquire) || (tc.autoTouch && moving);
        ttFader = turntable->fader.load();
        if (ttFader >= 0) ttPress = tc.faderReverse ? 1.0f - ttFader : ttFader;
    }

    touched = stickTouch || ltActive_ || holdTouch || mouseTouch || ttTouched;

    // Crossfader gate
    float press = rt;
    if (cfg.ltRole == LtRole::Fader) press = std::max(press, lt);
    press = std::max(press, ttPress);
    if (cutHeld || keyCut || ttCut) press = 1.0f;
    faderPress = press;
    static const float widths[3] = {0.015f, 0.12f, 0.45f};
    float width = widths[int(cfg.curve)];
    float x = std::clamp((press - cfg.cutIn) / width, 0.0f, 1.0f);
    float c = x * x * (3 - 2 * x);
    gain = cfg.faderIdleOpen ? 1.0f - c : c;

    if (touched && !prevTouched_) eng.touchBase.store(handAtStart, std::memory_order_release);
    prevTouched_ = touched;
    eng.hand.store(hand, std::memory_order_release);
    eng.touch.store(touched, std::memory_order_release);
    eng.faderGain.store(gain, std::memory_order_release);
}
