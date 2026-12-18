<p align="center">
  <img src="assets/scratchpad.png" width="96" alt="ScratchPad icon">
</p>

<h1 align="center">ScratchPad</h1>

<p align="center"><b>Scratch with a game controller.</b><br>
An open-source digital turntable for Windows and Linux.</p>

![ScratchPad](docs/screenshot.png)

Load a sample, put your thumb on the stick and scratch, with a trigger working as the crossfader. ScratchPad turns any controller SDL3 recognizes (Xbox, PlayStation, Switch Pro, 8BitDo, GP2040-CE boards…) into a turntable with a crossfader.

## Download

Grab the latest build from **[Releases](../../releases)**:

| Platform | File | Notes |
|---|---|---|
| Windows 10/11 (64-bit) | `ScratchPad-<version>-windows-x64.zip` | Unzip and run `scratchpad.exe`. No installer, no DLLs. |
| Linux (x86-64) | `ScratchPad-<version>-linux-x86_64.tar.gz` | Extract and run `./scratchpad`. Needs glibc 2.35+ (Ubuntu 22.04 or newer). |
| Android 8+ (phone turntable) | `ScratchPad-Touch-<version>-android.apk` | Optional. Install on your phone to use its touchscreen as a turntable (see [Phone as a turntable](#phone-as-a-turntable)). |

Windows SmartScreen may warn because the executable isn't code-signed. Click *More info → Run anyway*.

## Quick start

1. **Plug in a controller.** It's picked up automatically, even while the app is running.
2. **Roll the left stick around its rim.** That's *Circle mode*: the stick angle is the record. Clockwise pushes it forward.
3. **Pull RT to cut** (or hold **A** / **Space**). The right trigger is your crossfader. Pull **LT** for a baby scratch.
4. **Press Start** for a backing beat, and **Back** to record your session to WAV.

No controller? Drag the record with the mouse and hold Space to cut.

## Features

**Scratching**
- **Three scratch modes** (switch with the D-pad or keys 1–3):
  - **Circle**: roll the stick around its rim. Unlimited travel, clean release. Feels the most like vinyl.
  - **Position**: stick position = record position, like your hand on the record.
  - **Speed**: stick deflection = record speed. Use it for nudges, spinbacks and rips.
- **LT baby scratch** (pull = forward, release = back), or LT as a second fader.
- **Crossfader** with Cut / Fast / Smooth curves, adjustable cut-in and cut softness, and sound on or off at rest.
- **Turntable physics**: critically-damped hand tracking, motor start and brake times, momentum when you let go, 33/45 RPM, pitch ±8 / 16 / 50 %.

**Sound**
- Drag and drop **WAV, MP3 or FLAC**, plus four built-in synthesized sounds ("Ahhh" vocal, horn stab, kick + snare, tone), so it works with zero files.
- **Beat Lab**: a full beat maker for the backing beat (see below), or use any sample as a loop.
- Cubic interpolation, speed-aware anti-aliasing, DC blocking (a stopped record is silent) and a soft limiter.
- **Record to WAV** with one button.

**Interface**
- Spinning platter, zoomable waveform with cue marker, live stick and trigger visualizers.
- **Scratch trace**: record position over time, with sound-on and cut segments drawn differently (like turntablist TTM notation). It's useful for checking your timing.
- Six accent colours, interface scaling, first-run quick start.

**Beat Lab** (switch views at the top)

![Beat Lab](docs/beatlab.png)

- **Generator:**
  - *New beat* writes a complete beat in one of five styles: Boom bap, Lo-fi, Trap, Funk or Electro. That covers
    drums, bass line, chord progression and keys, plus the sounds, tempo, swing and key.
  - *Re-roll* regenerates just the drums, the bass or the chords.
  - *Variation* and *Fill* write new patterns based on the current one.
- **Sequencer:**
  - Real-time and sample-accurate, at 1–4 bars of 16th notes.
  - Swing, humanize, per-step velocity, chance and rolls (2–4 hits).
  - The closed hat chokes the open hat.
- **Tracks:**
  - Eight drum voices (kick, snare, clap, closed/open hat, rim, tom, perc), synthesized in five styles or played
    from **your own drum kits** (below). Each voice has tune, decay, tone, level, pan and reverb send, and can be
    swapped for another kit sound, a library sample or any audio file.
  - **Bass** with Sub, Saw, Square or 808 sounds, filter, envelope, glide/slides and drive. It has a piano-roll
    editor that highlights the chord roots.
  - **Keys** with Electric piano, Pad or Organ sounds and a chord progression per half bar (triads, 7ths, 9ths in
    any key and in six scales).
- **Your own drum kits:**
  - *Kit → Import kit from folder…* takes any folder of one-shots (WAV, MP3, FLAC, subfolders included) and
    assigns sounds to the eight tracks by name: `kick`/`bd`, `snare`/`sd`, `clap`/`cp`, `hh`/`chh`/`closed`,
    `oh`/`open`, `rim`/`stick`, `tom`, `perc`/`shaker`/… Check and change the picks with a play button per track.
  - Kits are copied into ScratchPad's data folder (`kits/`), so the original pack can move. They stay out of the
    scratch sample list. *Manage kits…* edits, deletes or opens them.
  - Tracks the kit leaves empty keep the style's synth sound. Decay shortens a sample, Tone darkens or brightens it.
  - **Shared beats sound the same:** saving `My beat.spbeat` also writes a `My beat sounds` folder with the kit
    and any other drum sounds it uses. Send both. On open, a missing kit is installed from that folder.
- **Patterns:** eight pattern slots (A–H) that switch on the bar line, plus a **song chain** (e.g. A A B C).
  Copy, paste and clear.
- **Mixer + FX:**
  - Volume, mute and solo per track.
  - Beat bus with DJ filter, drive, glue compression, reverb and vinyl crackle.
- **Files:**
  - Save and open `.spbeat` files; your current beat is autosaved.
  - **Export WAV** renders a seamless loop of the pattern or chain and adds it to your samples, so you can even
    scratch your own beat.
- **Undo / redo** for every edit.
- Patterns can be switched from the controller or turntable: map *Previous/Next beat pattern*. They're on L3 and R3
  on the turntable by default.

**Fine-tuning** (Settings → Audio, Controller, Turntable, Buttons, Feel, Fader, Display)

![Settings](docs/settings.png)

- **Every controller button can be remapped**, with two buttons per function.
- **Controller**: scratch with the left or right stick, circle direction, deadzone, grab radius, release gap, speed-mode curve, rumble.
- **Feel**: circle gearing, position throw, auto-grab, top speed, LT role and throw, hand response, motor start and brake, RPM, pitch range.
- **Fader**: rest state, curve, cut-in, cut softness.
- **Audio**: output device, buffer size (64–1024 frames), stop or loop at sample ends, soft limiter or hard clip.
- **Turntable**: MIDI port, steps per turn, direction, auto-touch and release time, fader direction, button functions.
- **Display**: UI scale, accent colour, trace length, waveform zoom, tooltips.
- Settings, loaded samples, cue points and window size are remembered. *About → Reset all settings* restores the defaults.

## Default controls

| Controller | Action |
|---|---|
| Left stick | Scratch (current mode) |
| LT | Baby scratch (or fader / off) |
| RT | Crossfader |
| A (hold) | Cut |
| LB / RB (hold) | Hand on record |
| B | Motor start / stop |
| X / Y | Set cue / back to cue |
| D-pad left / right | Previous / next sample |
| D-pad up / down | Scratch mode |
| Start | Beat on / off |
| Back | Record to WAV |

| Keyboard | Action |
|---|---|
| Space (hold) | Cut |
| Enter | Motor start / stop |
| C / V | Set cue / back to cue |
| ← / → | Previous / next sample |
| ↑ / ↓, 1–3 | Scratch mode |
| B | Beat on / off |
| R | Record |
| Ctrl+O | Add samples |

In **Beat Lab**: Space play/stop, 1–8 pick a pattern, Ctrl+Z / Ctrl+Shift+Z undo/redo, Ctrl+S save, Ctrl+E export.
In the step grid: click to toggle (drag to paint), right-click for accent or ghost, Shift+click for a roll.

On sliders: drag to change, Shift + drag for fine steps, scroll to nudge, double-click to reset.

## Files and folders

- **Samples:** anything in a `samples` folder next to the program or in the settings folder loads on startup. Samples you add are remembered.
- **Settings:** `%APPDATA%\ScratchPad\ScratchPad\settings.ini` on Windows, `~/.local/share/ScratchPad/ScratchPad/settings.ini` on Linux.
- **Recordings and exported beats:** `Music/ScratchPad/` (falls back to the settings folder).
- **Beats:** `.spbeat` files in the `beats` subfolder of the settings folder (including the autosaved `current.spbeat`).

## Building from source

You need CMake 3.20+ and a C++17 compiler. SDL3, Dear ImGui and miniaudio are fetched automatically.

### Linux

```sh
# Debian / Ubuntu build dependencies (for SDL3)
sudo apt install build-essential cmake ninja-build git pkg-config \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxtst-dev libxfixes-dev \
  libxkbcommon-dev libwayland-dev wayland-protocols libdecor-0-dev libegl1-mesa-dev libgl1-mesa-dev \
  libdbus-1-dev libudev-dev libasound2-dev libpulse-dev

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/scratchpad

# optional: install with a desktop entry and icon
sudo cmake --install build
```

The native file picker uses the XDG desktop portal or `zenity`. Drag and drop always works.

### Windows (Visual Studio 2022)

```bat
cmake -S . -B build
cmake --build build --config Release
build\Release\scratchpad.exe
```

### Cross-compiling for Windows from Linux

```sh
sudo apt install mingw-w64
cmake -S . -B build-win -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake
cmake --build build-win
```

### Tests

`scratchpad --selftest [out.wav]` runs scripted scratches through the real input and audio code without a window. It checks motor speed, hand tracking, fader gating and output sanity (no NaNs, no clicks). CI runs it on every push.

## How it works

| File | Role |
|---|---|
| `src/engine.*` | Audio thread. The platter is a critically-damped spring that follows the "hand" while touched and is driven by a motor with start and brake ramps when released. Catmull-Rom playback, speed-aware low-pass, DC blocker, ~0.6 ms fader gate. |
| `src/input.*` | Turns sticks, triggers, buttons, mouse, keys and the hardware turntable into one "hand rotation" value plus a touch flag and fader gain. It runs on its own ~1 kHz thread, so scratching never waits on rendering. |
| `src/midi_turntable.*` | USB MIDI input for the ScratchPad Turntable and the ScratchPad Touch phone app (via RtMidi), with hot-plug. |
| `src/ui.cpp` | The interface: Dear ImGui with custom-drawn widgets. |
| `src/sample.*` | Decoding plus the built-in synthesized sounds. |
| `src/beat/*` | Beat Lab: data model and `.spbeat` files, drum kits, style generator, real-time sequencer with bass/keys synths and FX, studio (undo, snapshots, export). |
| `src/ui_beat.cpp` | The Beat Lab screen. |
| `src/app.*` | Library, settings, recording, threads. |
| `android/` | ScratchPad Touch, the Android phone-turntable app (Java, no dependencies). |

## Hardware turntable

ScratchPad also has a DIY turntable: an RP2040 fightstick board plus a rotary encoder for the platter, a fader and
arcade buttons. It shows up as a USB MIDI device. The firmware, wiring guide and a Mixxx mapping are in
[`firmware/turntable-rp2040`](firmware/turntable-rp2040).

The ScratchPad app connects to it automatically: plug it in and the top bar shows *ScratchPad Turntable*.
- **Platter:** one turn of the platter is one turn of the virtual record (33 or 45 RPM).
- **Touch:** moving the platter grabs the record, and it plays on 80 ms after you stop. Hold **P1** to keep it held
  while still.
- **Fader:** works like RT, with the same curve, cut-in and rest settings.
- **Buttons:** K1 start/stop, K2 back to cue, K3 set cue, K4 record, P2 cut, P3/P4 and Up/Down change samples,
  Start or A2 toggles the beat. All remappable.

A gamepad and the turntable can be used together. Everything is tunable in **Settings → Turntable**: port, steps per
turn, direction, touch behaviour, fader direction and button functions.

## Phone as a turntable

**ScratchPad Touch** is an Android app that turns a phone into a USB turntable. Its source is in [`android/`](android).
Plug the phone into the computer and set its USB mode to **MIDI**. The phone then speaks the same MIDI as the
hardware turntable, so ScratchPad (and Mixxx, with the mapping above) treat it like one.

- **Platter:** a round record that follows your thumb's angle, one finger turn = one record turn (adjustable), or a
  **strip** you drag up and down for short, fast strokes. Touching it grabs the record; letting go lets it play on.
- **Cut pad and fader** for the other thumb, plus Play, Cue, Set cue, Rec, Prev/Next sample, Beat and Mode buttons.
- Vibration ticks while the record moves, a left-handed layout, and per-mode sensitivity.
- ScratchPad finds the phone by itself on the *auto* port setting. The phone says hello over MIDI, because its port
  is named after the phone rather than "ScratchPad". To find it, ScratchPad listens to each other MIDI input for a
  moment in turn while nothing is connected. On Windows that briefly opens your other MIDI gear too; pick the
  phone's port (or *Off*) in **Settings → Turntable** if that gets in the way.

1. Install `ScratchPad-Touch-<version>-android.apk` from [Releases](../../releases). Allow installing from your
   browser or file manager when Android asks.
2. Connect the phone with a USB-C **data** cable. In the USB notification (*Charging this device via USB*) choose
   **MIDI**.
3. Open ScratchPad Touch, then ScratchPad. The toast says *ScratchPad Touch connected*.

A touchscreen adds roughly 10–30 ms before the app even sees your finger, so it feels a little looser than the
encoder. The app asks Android for every touch sample (not one per frame) to keep it as tight as the phone allows.

## Roadmap

- MIDI / HID output so the same controller can drive Mixxx
- Per-sample cue banks and a "hamster" switch

Contributions are welcome. Open an issue or a pull request.

## License

[MIT](LICENSE). Third-party components: SDL3 (zlib), Dear ImGui (MIT), miniaudio (public domain / MIT-0), RtMidi (MIT-style), Roboto and Cousine fonts (Apache 2.0).
