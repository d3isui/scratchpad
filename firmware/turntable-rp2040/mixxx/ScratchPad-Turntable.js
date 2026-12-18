// Mixxx mapping script for the ScratchPad Turntable (RP2040 + rotary encoder).
// MIDI: CC 0x10 = platter (relative, 64 = still), CC 0x07/0x27 = 14-bit fader,
//       notes 0x30-0x3F = buttons (see BUTTONS below), note 0x40 = platter touch. Channel 1.
// Also works with the ScratchPad Touch Android app (phone as a USB MIDI turntable).

var ScratchPadTT = {};

// ---------------------------------------------------------------------------
// Settings - edit these to taste
// ---------------------------------------------------------------------------
ScratchPadTT.countsPerRev = 4000;     // 4 x encoder pulses per revolution (1000 PPR -> 4000)
ScratchPadTT.rpm = 33 + 1 / 3;        // platter speed the record "plays" at
ScratchPadTT.alpha = 1.0 / 8;         // scratch filter: higher = snappier, lower = smoother
ScratchPadTT.beta = ScratchPadTT.alpha / 32;
ScratchPadTT.autoTouch = true;        // any platter movement grabs the record
ScratchPadTT.releaseMs = 80;          // auto-touch: let go after this long without movement
ScratchPadTT.faderTarget = "crossfader"; // "crossfader" or "volume" (scratch deck volume only)
ScratchPadTT.faderInvert = false;     // flip the fader direction
ScratchPadTT.nudgeSensitivity = 0.05; // platter as pitch nudge (while Shift is held)

// Buttons: MIDI note -> function. Change the right-hand side to remap.
ScratchPadTT.BUTTONS = {
    0x30: "play",        // K1 (B1)
    0x31: "cue",         // K2 (B2)
    0x32: "hotcue3",     // K3 (R2)
    0x33: "hotcue4",     // K4 (L2)
    0x34: "hand",        // P1 (B3)  hold = hand on the record (stops it, even when still)
    0x35: "cut",         // P2 (B4)  hold = cut the scratch deck
    0x36: "hotcue1",     // P3 (R1)
    0x37: "hotcue2",     // P4 (L1)
    0x38: "load",        // S2 (Start) load the selected library track onto the scratch deck
    0x39: "shift",       // A1 (Home)  hold: platter nudges pitch instead of scratching
    0x3A: "deck",        // S1 (Select) switch the scratch deck between 1 and 2
    0x3B: "down",        // Down  library cursor
    0x3C: "up",          // Up    library cursor
    0x3D: "beatplay",    // A2    play/pause the other deck (your beat)
    0x3E: "sync",        // L3
    0x3F: "none",        // R3
    0x40: "hand"         // platter touch from the ScratchPad Touch phone app (finger on the platter)
};

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------
ScratchPadTT.deck = 1;
ScratchPadTT.shift = false;
ScratchPadTT.handHeld = false;
ScratchPadTT.cutHeld = false;
ScratchPadTT.lastMotion = 0;
ScratchPadTT.faderLsbValue = 0;
ScratchPadTT.faderValue = -1; // 0..1, -1 until the fader first reports
ScratchPadTT.timer = 0;

ScratchPadTT.group = function () { return "[Channel" + ScratchPadTT.deck + "]"; };
ScratchPadTT.otherGroup = function () { return "[Channel" + (ScratchPadTT.deck === 1 ? 2 : 1) + "]"; };

ScratchPadTT.init = function (id, debugging) {
    ScratchPadTT.timer = engine.beginTimer(20, ScratchPadTT.checkRelease);
};

ScratchPadTT.shutdown = function () {
    if (ScratchPadTT.timer) engine.stopTimer(ScratchPadTT.timer);
    if (engine.isScratching(ScratchPadTT.deck)) engine.scratchDisable(ScratchPadTT.deck, false);
};

// ---------------------------------------------------------------------------
// Platter
// ---------------------------------------------------------------------------
ScratchPadTT.grab = function () {
    if (!engine.isScratching(ScratchPadTT.deck)) {
        engine.scratchEnable(ScratchPadTT.deck, ScratchPadTT.countsPerRev, ScratchPadTT.rpm,
            ScratchPadTT.alpha, ScratchPadTT.beta, true);
    }
};

ScratchPadTT.release = function () {
    if (engine.isScratching(ScratchPadTT.deck)) engine.scratchDisable(ScratchPadTT.deck, true);
};

ScratchPadTT.jog = function (channel, control, value, status, group) {
    var delta = value - 64;
    if (delta === 0) return;
    if (ScratchPadTT.shift) {
        engine.setValue(ScratchPadTT.group(), "jog", delta * ScratchPadTT.nudgeSensitivity);
        return;
    }
    if (ScratchPadTT.handHeld || ScratchPadTT.autoTouch) {
        ScratchPadTT.grab();
        engine.scratchTick(ScratchPadTT.deck, delta);
        ScratchPadTT.lastMotion = Date.now();
    } else {
        engine.setValue(ScratchPadTT.group(), "jog", delta * ScratchPadTT.nudgeSensitivity);
    }
};

// Auto-touch: hand the record back to the "motor" once the platter stops moving.
ScratchPadTT.checkRelease = function () {
    if (ScratchPadTT.handHeld) return;
    if (engine.isScratching(ScratchPadTT.deck) && Date.now() - ScratchPadTT.lastMotion > ScratchPadTT.releaseMs) {
        ScratchPadTT.release();
    }
};

// ---------------------------------------------------------------------------
// Fader (14-bit: LSB arrives first, MSB completes the value)
// ---------------------------------------------------------------------------
ScratchPadTT.faderLSB = function (channel, control, value, status, group) {
    ScratchPadTT.faderLsbValue = value;
};

ScratchPadTT.faderMSB = function (channel, control, value, status, group) {
    var v = ((value << 7) | ScratchPadTT.faderLsbValue) / 16383;
    if (ScratchPadTT.faderInvert) v = 1 - v;
    ScratchPadTT.faderValue = v;
    ScratchPadTT.applyFader();
};

ScratchPadTT.applyFader = function () {
    var v = ScratchPadTT.faderValue < 0 ? (ScratchPadTT.faderTarget === "crossfader" ? 0.5 : 1) : ScratchPadTT.faderValue;
    if (ScratchPadTT.faderTarget === "crossfader") {
        var x = v * 2 - 1;
        // Cut = push the crossfader all the way away from the scratch deck
        if (ScratchPadTT.cutHeld) x = ScratchPadTT.deck === 1 ? 1 : -1;
        engine.setValue("[Master]", "crossfader", x);
    } else {
        engine.setValue(ScratchPadTT.group(), "volume", ScratchPadTT.cutHeld ? 0 : v);
    }
};

// ---------------------------------------------------------------------------
// Buttons
// ---------------------------------------------------------------------------
ScratchPadTT.button = function (channel, control, value, status, group) {
    var pressed = (status & 0xF0) === 0x90 && value > 0;
    var fn = ScratchPadTT.BUTTONS[control] || "none";
    var g = ScratchPadTT.group();
    var hotcue = fn.match(/^hotcue(\d+)$/);
    if (hotcue) {
        engine.setValue(g, "hotcue_" + hotcue[1] + "_activate", pressed ? 1 : 0);
        return;
    }
    switch (fn) {
    case "play":
        if (pressed) script.toggleControl(g, "play");
        break;
    case "cue":
        engine.setValue(g, "cue_default", pressed ? 1 : 0);
        break;
    case "hand":
        ScratchPadTT.handHeld = pressed;
        if (pressed) ScratchPadTT.grab();
        else ScratchPadTT.release();
        break;
    case "cut":
        ScratchPadTT.cutHeld = pressed;
        ScratchPadTT.applyFader();
        break;
    case "shift":
        ScratchPadTT.shift = pressed;
        break;
    case "load":
        if (pressed) engine.setValue(g, "LoadSelectedTrack", 1);
        break;
    case "deck":
        if (pressed) {
            ScratchPadTT.release();
            ScratchPadTT.deck = ScratchPadTT.deck === 1 ? 2 : 1;
            ScratchPadTT.applyFader();
        }
        break;
    case "up":
        if (pressed) engine.setValue("[Library]", "MoveVertical", -1);
        break;
    case "down":
        if (pressed) engine.setValue("[Library]", "MoveVertical", 1);
        break;
    case "beatplay":
        if (pressed) script.toggleControl(ScratchPadTT.otherGroup(), "play");
        break;
    case "sync":
        if (pressed) script.triggerControl(g, "beatsync", 50);
        break;
    default:
        break;
    }
};
