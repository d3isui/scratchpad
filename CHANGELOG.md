# Changelog

## 1.1.0 (2026-12-14)

- **Hardware turntable support:** the app connects to the ScratchPad Turntable (RP2040 + rotary encoder) over USB
  MIDI, with hot-plug. The platter is 1:1 with the virtual record. Auto-touch grabs on movement and a hand button
  holds the record. The turntable fader works like RT and its 16 buttons are remappable.
- New **Settings → Turntable** tab
- Scratches no longer lose the first few milliseconds of motion: the record is anchored to where your hand was
  when the touch began, not to the next audio block
- RP2040 turntable firmware (first pass) and Mixxx mapping in `firmware/turntable-rp2040`, built by CI

## 1.0.0 (2026-12-09)

First public release.

- Three scratch modes: Circle, Position and Speed, plus LT baby scratch
- Crossfader on RT with Cut / Fast / Smooth curves, cut-in, cut softness and rest state
- Turntable physics: hand tracking, motor start and brake, momentum, 33/45 RPM, pitch ±8 / 16 / 50 %
- Sample library with WAV / MP3 / FLAC drag and drop and four built-in synthesized sounds
- Built-in boom-bap beat (60–140 BPM), or any sample as a loop
- Record your session to WAV
- Scratch trace (TTM-style), waveform with cue marker, live controller visualizers
- Full settings window: audio device and buffer, controller tuning, button remapping, feel, fader, display
- Six accent colours, UI scaling, first-run quick start
- Remembers settings, samples, cue points and window size
- Controller input on a dedicated ~1 kHz thread
- Windows (single .exe) and Linux builds, self-test in CI
