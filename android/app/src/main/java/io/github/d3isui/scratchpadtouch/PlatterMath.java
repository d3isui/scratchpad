package io.github.d3isui.scratchpadtouch;

/**
 * Turns finger positions into record turns. Pure Java so it can be tested off-device.
 *
 * Platter mode: the record turns with the angle of the finger around the platter's center, like a real
 * record (clockwise on screen = forward). Near the center the angle is meaningless, so motion there is ignored.
 * Strip mode: the record moves with the drag distance along a strip (up = forward).
 */
public final class PlatterMath {
    public static final int PLATTER = 0, STRIP = 1;

    public int mode = PLATTER;
    public float cx, cy, radius;      // platter
    public float stripLength = 1;     // strip, in pixels
    public float platterGear = 1f;    // record turns per finger turn
    public float stripTurns = 0.5f;   // record turns per strip length
    public boolean reverse = false;

    private boolean down;
    private float lastAngle, lastY;
    private boolean angleValid;
    private double countAcc;

    public void touchDown(float x, float y) {
        down = true;
        lastY = y;
        angleValid = inRing(x, y);
        if (angleValid) lastAngle = angle(x, y);
    }

    public void touchUp() {
        down = false;
    }

    public boolean isDown() {
        return down;
    }

    /** Record turns for a move to (x, y); positive = forward. */
    public double move(float x, float y) {
        if (!down) return 0;
        double turns = 0;
        if (mode == PLATTER) {
            if (inRing(x, y)) {
                float a = angle(x, y);
                if (angleValid) turns = wrap(a - lastAngle) / (2 * Math.PI) * platterGear;
                lastAngle = a;
                angleValid = true;
            } else {
                angleValid = false; // re-anchor when the finger comes back out of the center
            }
        } else {
            turns = -(y - lastY) / stripLength * stripTurns;
            lastY = y;
        }
        return reverse ? -turns : turns;
    }

    /** Converts turns to whole protocol steps, carrying the remainder so slow moves aren't lost. */
    public int toSteps(double turns) {
        countAcc += turns * Protocol.COUNTS_PER_REV;
        int n = (int) countAcc; // toward zero
        countAcc -= n;
        return n;
    }

    public void resetSteps() {
        countAcc = 0;
    }

    private boolean inRing(float x, float y) {
        float dx = x - cx, dy = y - cy;
        return dx * dx + dy * dy >= (radius * 0.14f) * (radius * 0.14f);
    }

    private float angle(float x, float y) {
        return (float) Math.atan2(y - cy, x - cx); // screen y points down: clockwise = increasing
    }

    static double wrap(double a) {
        while (a > Math.PI) a -= 2 * Math.PI;
        while (a <= -Math.PI) a += 2 * Math.PI;
        return a;
    }
}
