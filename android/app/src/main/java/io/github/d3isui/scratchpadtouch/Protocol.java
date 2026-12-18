package io.github.d3isui.scratchpadtouch;

/**
 * The ScratchPad Turntable MIDI protocol (same as the RP2040 firmware), channel 1:
 * <ul>
 *   <li>CC 0x10: platter, relative (64 = still, 65 = +1 step, 63 = -1 step)</li>
 *   <li>CC 0x27 then CC 0x07: fader, 14-bit (LSB first, the MSB completes the value)</li>
 *   <li>notes 0x30-0x3F: buttons (velocity 0 = release)</li>
 *   <li>note 0x40: platter touch (finger on the record)</li>
 *   <li>SysEx F0 7D 'S' 'P' 'T' version cpr(3 x 7 bits) name F7: hello, so ScratchPad can find the phone
 *       and knows the platter resolution</li>
 * </ul>
 * Pure Java so it can be tested off-device.
 */
public final class Protocol {
    private Protocol() {}

    public static final int COUNTS_PER_REV = 4000; // same as the hardware: 1000 P/R encoder x 4
    public static final int TOUCH_NOTE = 0x40;
    public static final int FIRST_BUTTON_NOTE = 0x30;
    public static final int VERSION = 1;

    // Button indices, chosen so the default ScratchPad and Mixxx mappings already do the right thing
    public static final int BTN_PLAY = 0;   // K1: motor start/stop (Mixxx: play)
    public static final int BTN_CUE = 1;    // K2: jump to cue (Mixxx: cue)
    public static final int BTN_SETCUE = 2; // K3: set cue (Mixxx: hotcue 3)
    public static final int BTN_REC = 3;    // K4: record (Mixxx: hotcue 4)
    public static final int BTN_MODE = 10;  // Select: next mode (Mixxx: switch deck)
    public static final int BTN_NEXT = 11;  // Down: next sample (Mixxx: library down)
    public static final int BTN_PREV = 12;  // Up: previous sample (Mixxx: library up)
    public static final int BTN_BEAT = 13;  // A2: beat on/off (Mixxx: play the other deck)

    /** Writes jog messages for `steps` platter steps into out (3 bytes per message). Returns bytes written. */
    public static int jog(int steps, byte[] out) {
        int n = 0;
        while (steps != 0 && n + 3 <= out.length) {
            int d = Math.max(-63, Math.min(63, steps));
            out[n++] = (byte) 0xB0;
            out[n++] = 0x10;
            out[n++] = (byte) (64 + d);
            steps -= d;
        }
        return n;
    }

    /** Fader 0..1 as two CCs (6 bytes). */
    public static int fader(float v, byte[] out) {
        int x = Math.round(Math.max(0f, Math.min(1f, v)) * 16383f);
        out[0] = (byte) 0xB0;
        out[1] = 0x27;
        out[2] = (byte) (x & 0x7F);
        out[3] = (byte) 0xB0;
        out[4] = 0x07;
        out[5] = (byte) (x >> 7);
        return 6;
    }

    public static int note(int note, boolean down, byte[] out) {
        out[0] = (byte) (down ? 0x90 : 0x80);
        out[1] = (byte) note;
        out[2] = (byte) (down ? 127 : 0);
        return 3;
    }

    public static int button(int index, boolean down, byte[] out) {
        return note(FIRST_BUTTON_NOTE + index, down, out);
    }

    public static byte[] hello(String name) {
        byte[] nm = name.getBytes(java.nio.charset.StandardCharsets.US_ASCII);
        int len = Math.min(nm.length, 40);
        byte[] b = new byte[10 + len];
        int i = 0;
        b[i++] = (byte) 0xF0;
        b[i++] = 0x7D; // non-commercial / educational manufacturer ID
        b[i++] = 'S';
        b[i++] = 'P';
        b[i++] = 'T';
        b[i++] = VERSION;
        b[i++] = (byte) ((COUNTS_PER_REV >> 14) & 0x7F);
        b[i++] = (byte) ((COUNTS_PER_REV >> 7) & 0x7F);
        b[i++] = (byte) (COUNTS_PER_REV & 0x7F);
        for (int k = 0; k < len; ++k) b[i++] = (byte) (nm[k] & 0x7F);
        b[i] = (byte) 0xF7;
        return b;
    }
}
