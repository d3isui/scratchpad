# ScratchPad Turntable firmware (RP2040)

Turns an **RP2040 Advanced Breakout Board** (the GP2040-CE fightstick board, v5.4E) plus a **rotary encoder** into a
USB MIDI scratch turntable. It's class compliant, so no driver is needed on Windows, Linux or macOS.

- **Platter:** quadrature encoder decoded in hardware (PIO), sent as relative MIDI at 1 kHz, 4 counts per pulse
  (a 1000 PPR encoder gives 4000 steps per revolution)
- **Fader:** pot or hall-effect sensor on an analog pin, sent as 14-bit MIDI with calibration
- **Buttons:** 16 debounced inputs on the existing screw terminals
- **Console:** a second USB serial port for calibration, live monitoring and settings (saved to flash)
- **Mixxx mapping** included: scratching, crossfader cuts, play/cue, hot cues, library browsing

> **Status: first pass.** It compiles and the Mixxx mapping logic is tested, but it hasn't been run on real
> hardware yet. Please report what you find.

## Parts

| Part | Notes |
|---|---|
| RP2040 Advanced Breakout Board v5.4E | Other GP2040-CE RP2040 boards work if you edit `src/board_pins.h` |
| Rotary encoder, NPN open collector, 5–24 V | e.g. Omron / OMCH **E6B2-CWZ6C**, 600 or 1000 P/R |
| 2× resistor, 2.2 kΩ – 4.7 kΩ | Pull-ups for the encoder outputs |
| Fader (optional) | 10 kΩ linear slide pot, or a hall-effect fader running on 3.3 V |
| Platter + bearing | Mount the platter on its own bearing (e.g. a lazy-susan) and drive the encoder through a flexible coupler, so the encoder shaft carries no side load |

## Wiring

```
 E6B2-CWZ6C encoder                    RP2040 Advanced Breakout Board v5.4E
 ──────────────────                    ────────────────────────────────────
 Brown  (+V) ───────────────────────── "5v out" plug (CN5) pin 1
 Blue   (0V) ──────┬────────────────── GND  (screw block CN3 pin 1)
 Shield ───────────┘
 Black  (A)  ──────┬────────────────── LEFT  terminal (GPIO 16)
                   └── 2.2k–4.7k ──┐
 White  (B)  ──────┬────────────────── RIGHT terminal (GPIO 17)
                   └── 2.2k–4.7k ──┤
                                   └── 3.3 V  (EXPANSION plug pin 2)
 Orange (Z)  ── not used (insulate it)

 Fader                                  
 ─────                                  
 Pot end 1 / sensor VCC ────────────── 3.3 V  (EXPANSION plug pin 2)
 Pot end 2 / sensor GND ────────────── GND
 Wiper / sensor OUT ────────────────── OPTION 3 plug (CN9) pin 1  (GPIO 26)
```

- **Never pull the encoder outputs up to 5 V.** The RP2040 pins are 3.3 V only. The encoder runs on 5 V, but its
  open-collector outputs only ever pull down, so 3.3 V pull-ups make them safe.
- The EXPANSION plug is the 4-pin JST PH 2.0 connector: pin 1 GND, pin 2 3.3 V, pin 3 SDA, pin 4 SCL.
- The OPTION and "5v out" plugs are 2-pin JST PH 2.0 connectors.
- Want the platter on other pins? A and B must be **consecutive** GPIOs (A on the lower number).

### Buttons

Wire buttons between a terminal and GND, exactly as on a fightstick.

| Terminal | GPIO | GP2040-CE | MIDI note | Mixxx default |
|---|---|---|---|---|
| K1 | 8 | B1 | 0x30 | Play / pause |
| K2 | 7 | B2 | 0x31 | Cue |
| K3 | 6 | R2 | 0x32 | Hot cue 3 |
| K4 | 5 | L2 | 0x33 | Hot cue 4 |
| P1 | 12 | B3 | 0x34 | **Hand on record** (hold) |
| P2 | 11 | B4 | 0x35 | **Cut** (hold) |
| P3 | 10 | R1 | 0x36 | Hot cue 1 |
| P4 | 9 | L1 | 0x37 | Hot cue 2 |
| S2 / Start | 13 | S2 | 0x38 | Load selected track |
| A1 / Home | 14 | A1 | 0x39 | Shift (platter nudges pitch) |
| S1 / Select | 15 | S1 | 0x3A | Switch scratch deck 1 ↔ 2 |
| DOWN | 18 | Down | 0x3B | Library down |
| UP | 19 | Up | 0x3C | Library up |
| A2 | 20 | A2 | 0x3D | Play / pause the beat deck |
| L3 | 21 | L3 | 0x3E | Sync |
| R3 | 22 | R3 | 0x3F | (unassigned) |

LEFT and RIGHT (GPIO 16/17) are taken by the encoder.

## Flashing

1. Put the board in bootloader mode. Either **hold the board's BOOTSEL button while plugging in USB**, or use the
   GP2040-CE web configurator's reboot-to-BOOTSEL option if it's still running GP2040-CE. Once this firmware is
   installed, holding **Start** (or the onboard button wired to it) while plugging in also works, as does typing `b`
   in the console.
2. A drive called **RPI-RP2** appears. Copy `scratchpad-turntable.uf2` onto it. The board reboots by itself.
3. The onboard LED blinks slowly until a computer sees it, then stays lit and flickers when sending MIDI.

To go back to GP2040-CE, enter the bootloader the same way and copy the GP2040-CE `.uf2` for this board.

## First test (console)

Open the **ScratchPad Console** serial port with any terminal (PuTTY, the Arduino Serial Monitor, `screen
/dev/ttyACM0`, or a web serial terminal in Chrome). Baud rate doesn't matter. Type `h` for help.

| Command | What it does |
|---|---|
| `m` | Live monitor: encoder count, RPM, fader and buttons, 10 times a second |
| `s` | Status summary |
| `r` | Reverse platter direction |
| `c` | Calibrate the fader: slide it end to end for 6 s |
| `i` / `f` | Invert the fader / turn it off |
| `p 1000` | Set encoder P/R (only used for the RPM readout) |
| `n 1` | MIDI channel (the Mixxx mapping expects 1) |
| `d` | Restore defaults |
| `b` | Reboot into the bootloader |

Checklist:
1. `m`, then turn the platter one full turn. The count should change by about **4 × P/R** (4000 for 1000 P/R).
   If it doesn't move, check the pull-ups and the 5 V supply. If it only counts up and down by 1, A or B isn't connected.
2. Spin it clockwise. If the RPM shows negative, type `r`.
3. Type `c` and slide the fader end to end a few times.
4. Press each button and watch its name appear.

## ScratchPad app

ScratchPad 1.1 and later connect automatically. Plug the turntable in and the top bar shows *ScratchPad Turntable*.
Tune it in **Settings → Turntable**. Set *Steps per turn* to 4 × your encoder's P/R; the default 4000 matches a
1000 P/R encoder. The fader, cut and hand buttons work the same way as in the Mixxx mapping below.

## Mixxx

1. Copy both files from [`mixxx/`](mixxx) into your Mixxx controllers folder:
   - Windows: `%LOCALAPPDATA%\Mixxx\controllers`
   - Linux: `~/.mixxx/controllers`
   - macOS: `~/Library/Containers/org.mixxx.mixxx/Data/Library/Application Support/Mixxx/controllers`
2. In Mixxx, open **Preferences → Controllers → ScratchPad Turntable**, tick *Enabled*, load the **ScratchPad
   Turntable** mapping and click *Apply*.
3. For proper scratch cuts: **Preferences → Mixer → Crossfader**, slide the curve all the way to *Scratching*.
4. Load a scratch sample on deck 1 and a beat on deck 2. Press **A2** to start the beat. Scratch with the platter,
   cut with the fader or the **P2** button.

How touch works (there's no touch sensor yet):
- **Auto-touch** (default): any platter movement grabs the record. When the platter has been still for 80 ms, the
  record goes back to normal playback, so a fling with a free-spinning platter coasts naturally.
- Hold **P1 (hand)** to keep the record held even when you stop the platter. This is how you hold a sound still,
  or keep a stopped deck stopped.

Tweak the feel at the top of `ScratchPad-Turntable.js`. You can set the platter resolution (`countsPerRev` must be
4 × P/R), the scratch filter, auto-touch and its timeout, whether the fader drives the crossfader or only the
scratch deck's volume, and the button functions.

## MIDI implementation

Channel 1 (changeable with `n`).

| Message | Meaning |
|---|---|
| CC 0x10 | Platter, relative: 64 = no motion, 65–127 = forward 1–63 steps, 1–63 = backward. Sent every 1 ms while moving |
| CC 0x27 then CC 0x07 | Fader, 14-bit (LSB first, MSB completes it), 0–16383 |
| Note 0x30–0x3F | Buttons: velocity 127 on press, velocity 0 on release |

## Building

```sh
git clone --depth 1 --branch 2.3.1 https://github.com/raspberrypi/pico-sdk
(cd pico-sdk && git submodule update --init --depth 1 lib/tinyusb)
export PICO_SDK_PATH=$PWD/pico-sdk
sudo apt install cmake ninja-build gcc-arm-none-eabi libnewlib-arm-none-eabi

cmake -S . -B build -G Ninja
cmake --build build      # -> build/scratchpad-turntable.uf2
```

## Notes and roadmap

- USB IDs are the pid.codes *test* IDs (`1209:0001`). They're fine for development; a free pid.codes ID should be
  requested before a public hardware release.
- Planned: a capacitive touch platter (a real "hand on record" sensor) and LED feedback.
- The quadrature decoder (`src/quadrature_encoder.pio`) is from the Raspberry Pi pico-examples, BSD-3-Clause.
