# ScratchPad Touch (Android)

Turns an Android phone into a USB MIDI scratch turntable for [ScratchPad](../README.md#phone-as-a-turntable) or Mixxx.
It sends exactly what the [hardware turntable](../firmware/turntable-rp2040) sends:

| Message | Meaning |
|---|---|
| CC 0x10 | Platter, relative (64 = still), 4000 steps per record turn |
| CC 0x27 then 0x07 | Fader, 14-bit, 0 = open, 1 = closed |
| Notes 0x30–0x3F | Buttons (Play = 0x30, Cue 0x31, Set cue 0x32, Rec 0x33, Mode 0x3A, Next 0x3B, Prev 0x3C, Beat 0x3D) |
| Note 0x40 | Platter touch: finger on the record |
| SysEx `F0 7D 'S' 'P' 'T' ver cpr×3 name F7` | Hello, twice a second, so ScratchPad can find the phone |

## Using it

1. Plug the phone into the computer with a USB-C data cable.
2. Pull down the notifications, tap the USB notification and pick **MIDI**.
3. Open the app. The top bar says *Connected to computer*. Tap the status for help, *Settings* for options.

Settings: round platter or strip, platter side, direction, sensitivity, fader direction, what the pad does
(cut or open), vibration, and which MIDI device to use (*Automatic* picks the USB connection to the computer).

## Building

Plain Java, no libraries, minSdk 26, targetSdk 35. With the Android SDK installed:

```
cd android
gradle testDebugUnitTest assembleRelease   # Gradle 8.11+, JDK 17
```

The APK is `app/build/outputs/apk/release/app-release.apk`. CI builds it on every push.

Builds are signed with `app/scratchpad-touch.keystore`, a key that is **public on purpose** (password `scratchpad`),
so an APK you build yourself can update one from Releases. That signature says nothing about who built an APK, so
only install builds from a source you trust.
