// Pin map for the RP2040 Advanced Breakout Board v5.4E (Passthrough), as used by GP2040-CE.
// Derived from the board's EasyEDA source in the OpenStickCommunity/Hardware repository.
#pragma once

// ---- Rotary encoder (E6B2-CWZ6C, NPN open collector) ----
// A and B must be consecutive GPIOs for the PIO decoder.
// Screw block CN3: pin1 GND, pin2 UP (19), pin3 DOWN (18), pin4 RIGHT (17), pin5 LEFT (16).
#define PIN_ENC_A 16 // "LEFT" terminal  <- encoder black (phase A)
#define PIN_ENC_B 17 // "RIGHT" terminal <- encoder white (phase B)
// Encoder power: brown -> "5v out" (CN5), blue + shield -> GND.
// Pull-ups: 2.2k-4.7k from A and from B to 3.3 V (EXPANSION connector pin 2). Never to 5 V.

// ---- Fader (pot or hall sensor, 0-3.3 V) ----
#define PIN_FADER 26 // "OPTION 3" plug (CN9): pin1 signal, pin2 GND. 3.3 V from EXPANSION pin 2.
#define FADER_ADC_INPUT 0

// ---- Onboard ----
#define PIN_LED 25        // onboard LED (LED1)
#define PIN_BOOT_BUTTON 13 // "S2"/Start, also wired to the onboard button SW3: hold at power-up for the bootloader

// ---- Buttons (active low, internal pull-ups) ----
// name, GPIO, GP2040-CE label, MIDI note
#define BUTTON_LIST(X)                                   \
    X(K1, 8, "B1", 0x30)                                 \
    X(K2, 7, "B2", 0x31)                                 \
    X(K3, 6, "R2", 0x32)                                 \
    X(K4, 5, "L2", 0x33)                                 \
    X(P1, 12, "B3", 0x34)                                \
    X(P2, 11, "B4", 0x35)                                \
    X(P3, 10, "R1", 0x36)                                \
    X(P4, 9, "L1", 0x37)                                 \
    X(S2, 13, "Start", 0x38)                             \
    X(A1, 14, "Home", 0x39)                              \
    X(S1, 15, "Select", 0x3A)                            \
    X(DOWN, 18, "Down", 0x3B)                            \
    X(UP, 19, "Up", 0x3C)                                \
    X(A2, 20, "A2", 0x3D)                                \
    X(L3, 21, "L3", 0x3E)                                \
    X(R3, 22, "R3", 0x3F)

// ---- MIDI implementation (channel set in settings, default 1) ----
#define CC_JOG 0x10       // relative: 64 = no motion, 65+ = forward, 63- = backward
#define CC_FADER_MSB 0x07 // 14-bit fader, LSB sent first, MSB completes the value
#define CC_FADER_LSB 0x27
