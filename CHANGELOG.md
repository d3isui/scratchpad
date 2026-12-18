# Changelog

## 1.4.0 (2026-12-18)

- **ScratchPad Touch**, an Android app that makes a phone a USB MIDI scratch turntable:
  - Round platter (follows your thumb's angle) or strip (drag up and down), with adjustable sensitivity
  - Cut pad (cut or open), fader, and Play / Cue / Set cue / Rec / Prev / Next / Beat / Mode buttons
  - Unbuffered touch input (every touch sample), vibration ticks, left-handed layout, auto-reconnect
  - Built by CI and attached to releases as `ScratchPad-Touch-<version>-android.apk`
- ScratchPad finds the phone on the *auto* port setting: other MIDI ports are listened to briefly for its hello.
  The hello also sets the platter resolution, and a new touch note holds the record while your finger is down.
- The Mixxx mapping understands the phone's touch note

## 1.3.0 (2026-12-14)

- **Drum kits for Beat Lab:**
  - Import a kit from any folder of samples, with automatic mapping by file and folder name (kick, snare, hh,
    oh, clap, rim, tom, perc and common abbreviations), a preview button per track and an editable name
  - Saved kits appear in the new Kit picker next to the style's synth kit; kits can be edited, deleted and opened
  - Kit sounds are kept separately from the scratch sample library
  - Per track: the kit sound, the synth, any other sound in the kit, a library sample or any WAV/MP3/FLAC file
  - Decay and Tone now work on samples too (shorten with a smooth fade; darker/brighter)
  - Saved beats bundle their kit and drum files in a `<beat> sounds` folder; opening the beat on another computer
    installs the kit and relinks the files
- Beat Lab sound previews and track auditions are audible even when a sample loop is the beat
- Vinyl crackle only plays while the Beat Lab beat is running

## 1.2.0 (2026-12-14)

- **Beat Lab:** a complete beat maker, replacing the old single built-in loop.
  - Generator for Boom bap, Lo-fi, Trap, Funk and Electro: drums, bass, chords and keys, with re-roll, variation
    and fill
  - Sample-accurate sequencer: swing, humanize, velocity, chance, rolls, hat choke, 1-4 bar patterns
  - Five synthesized drum kits (8 voices each, tune/decay/tone/pan/reverb), or any library sample per drum
  - Bass synth (Sub / Saw / Square / 808, filter, glide) with a piano roll
  - Keys (Electric piano / Pad / Organ) with a chord progression editor in 6 scales and any key
  - 8 pattern slots with bar-synced switching and a song chain
  - Mixer (volume, mute, solo) and beat bus FX: filter, drive, glue, reverb, vinyl crackle
  - Undo/redo, `.spbeat` save/open with autosave, seamless WAV loop export into the sample library
  - Previous/next pattern can be mapped to controller or turntable buttons (L3/R3 on the turntable)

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
