package io.github.d3isui.scratchpadtouch;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

/** Off-device tests for the protocol and the touch math. */
public class TouchTest {
    @Test
    public void jogSplitsLargeMoves() {
        byte[] b = new byte[64];
        int n = Protocol.jog(100, b);
        assertEquals(6, n);
        assertEquals(64 + 63, b[2] & 0xFF);
        assertEquals(64 + 37, b[5] & 0xFF);
        n = Protocol.jog(-5, b);
        assertEquals(3, n);
        assertEquals(0xB0, b[0] & 0xFF);
        assertEquals(0x10, b[1]);
        assertEquals(59, b[2]);
    }

    @Test
    public void faderIs14Bit() {
        byte[] b = new byte[6];
        Protocol.fader(1f, b);
        assertArrayEquals(new byte[] {(byte) 0xB0, 0x27, 0x7F, (byte) 0xB0, 0x07, 0x7F}, b);
        Protocol.fader(0.5f, b);
        int v = ((b[5] & 0x7F) << 7) | (b[2] & 0x7F);
        assertEquals(8192, v);
    }

    @Test
    public void helloCarriesResolution() {
        byte[] h = Protocol.hello("ScratchPad Touch");
        assertEquals(0xF0, h[0] & 0xFF);
        assertEquals(0xF7, h[h.length - 1] & 0xFF);
        int cpr = (h[6] << 14) | (h[7] << 7) | h[8];
        assertEquals(Protocol.COUNTS_PER_REV, cpr);
        for (int i = 1; i < h.length - 1; ++i) assertTrue((h[i] & 0x80) == 0);
    }

    private static PlatterMath platter() {
        PlatterMath pm = new PlatterMath();
        pm.cx = 500;
        pm.cy = 500;
        pm.radius = 400;
        return pm;
    }

    @Test
    public void oneFingerTurnIsOneRecordTurn() {
        PlatterMath pm = platter();
        pm.touchDown(800, 500);
        double turns = 0;
        int steps = 0;
        for (int i = 1; i <= 360; ++i) { // clockwise on screen = forward
            double a = Math.toRadians(i);
            double t = pm.move((float) (500 + 300 * Math.cos(a)), (float) (500 + 300 * Math.sin(a)));
            turns += t;
            steps += pm.toSteps(t);
        }
        assertEquals(1.0, turns, 1e-4);
        assertEquals(Protocol.COUNTS_PER_REV, steps, 1);
    }

    @Test
    public void slowMovesAreNotLost() {
        PlatterMath pm = platter();
        pm.touchDown(800, 500);
        int steps = 0;
        // a tenth of a degree at a time
        for (int i = 1; i <= 900; ++i) {
            double a = Math.toRadians(i * 0.1);
            steps += pm.toSteps(pm.move((float) (500 + 300 * Math.cos(a)), (float) (500 + 300 * Math.sin(a))));
        }
        assertEquals(1000, steps, 1); // 90 degrees = a quarter turn
    }

    @Test
    public void centerIsIgnored() {
        PlatterMath pm = platter();
        pm.touchDown(800, 500);
        assertEquals(0, pm.move(505, 505), 0); // through the middle: no jump
        double t = pm.move(500, 800);          // back out at 90 degrees: re-anchored, no jump either
        assertEquals(0, t, 0);
        t = pm.move((float) (500 - 300 * Math.sin(Math.toRadians(10))), (float) (500 + 300 * Math.cos(Math.toRadians(10))));
        assertEquals(10.0 / 360, t, 1e-4);
    }

    @Test
    public void stripAndReverse() {
        PlatterMath pm = new PlatterMath();
        pm.mode = PlatterMath.STRIP;
        pm.stripLength = 600;
        pm.stripTurns = 0.5f;
        pm.touchDown(100, 400);
        assertEquals(0.25, pm.move(100, 100), 1e-6); // half the strip up = a quarter turn forward
        pm.reverse = true;
        assertEquals(0.25, pm.move(100, 400), 1e-6);
    }

    @Test
    public void wrapCrossesTheSeam() {
        PlatterMath pm = platter();
        pm.touchDown(200, 501); // just below the left edge (angle ~ +180)
        double t = pm.move(200, 499); // just above (angle ~ -180): tiny move, not a full turn
        assertTrue(Math.abs(t) < 0.01);
    }
}
