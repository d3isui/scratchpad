package io.github.d3isui.scratchpadtouch;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Insets;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.os.Build;
import android.util.SparseIntArray;
import android.view.DisplayCutout;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;

import java.util.ArrayList;
import java.util.List;

/**
 * The whole screen: a platter (or strip) for one thumb, buttons, a cut pad and a fader for the other.
 * Everything is drawn here so it looks the same on every phone and stays fast.
 */
public final class DeckView extends View {
    public interface Host {
        void onSettingsTapped();
        void onStatusTapped();
    }

    // ScratchPad colors
    static final int BG = Color.rgb(11, 12, 15), PANEL = Color.rgb(19, 21, 26), PANEL2 = Color.rgb(27, 30, 37),
            PANEL3 = Color.rgb(36, 40, 49), TEXT = Color.rgb(232, 234, 240), DIM = Color.rgb(132, 139, 156),
            FAINT = Color.rgb(72, 78, 92), ACCENT = Color.rgb(255, 94, 58), GREEN = Color.rgb(74, 222, 128),
            REC = Color.rgb(239, 68, 68);

    private static final int T_NONE = -1, T_PLATTER = 100, T_FADER = 101, T_CUT = 102, T_SETTINGS = 103, T_STATUS = 104;

    private static final String[] BTN_LABELS = {"Play", "Cue", "Set cue", "Rec", "Prev", "Next", "Beat", "Mode"};
    private static final int[] BTN_INDEX = {Protocol.BTN_PLAY, Protocol.BTN_CUE, Protocol.BTN_SETCUE, Protocol.BTN_REC,
            Protocol.BTN_PREV, Protocol.BTN_NEXT, Protocol.BTN_BEAT, Protocol.BTN_MODE};

    private final float dp;
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), stroke = new Paint(Paint.ANTI_ALIAS_FLAG),
            text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Typeface ui = Typeface.create("sans-serif-medium", Typeface.NORMAL);
    private final Typeface mono = Typeface.MONOSPACE;
    private final byte[] buf = new byte[512];

    private MidiLink link;
    private Prefs prefs;
    private Host host;
    final PlatterMath pm = new PlatterMath();

    // Layout
    private final Rect safe = new Rect();
    private final RectF platter = new RectF(), strip = new RectF(), faderTrack = new RectF(), faderBox = new RectF(),
            cutPad = new RectF(), settingsBtn = new RectF(), statusPill = new RectF();
    private final RectF[] btn = new RectF[BTN_LABELS.length];

    // State
    private final SparseIntArray targets = new SparseIntArray(); // pointer id -> target
    private final boolean[] btnDown = new boolean[BTN_LABELS.length];
    private int platterPointer = -1;
    private int cutCount = 0;
    private float faderPos = 1.0f;     // knob position, 0 = left end .. 1 = right end
    private int lastFaderSent = -1;
    private double recordTurns = 0;    // for drawing
    private double tickAcc = 0;

    public DeckView(Context ctx) {
        super(ctx);
        dp = ctx.getResources().getDisplayMetrics().density;
        for (int i = 0; i < btn.length; ++i) btn[i] = new RectF();
        stroke.setStyle(Paint.Style.STROKE);
        text.setTypeface(ui);
        setHapticFeedbackEnabled(true);
        setKeepScreenOn(true);
    }

    public void attach(MidiLink link, Prefs prefs, Host host) {
        this.link = link;
        this.prefs = prefs;
        this.host = host;
        applyPrefs();
    }

    public void applyPrefs() {
        pm.mode = prefs.mode;
        pm.reverse = prefs.reverse;
        pm.platterGear = prefs.platterGear;
        pm.stripTurns = prefs.stripTurns;
        faderPos = prefs.platterLeft ? 0f : 1f; // start open (knob at the platter's side)
        requestLayout();
        layoutAll(getWidth(), getHeight());
        lastFaderSent = -1;
        sendFader();
        invalidate();
    }

    /** Called when the computer connects: tell it where the fader is. */
    public void onConnected() {
        lastFaderSent = -1;
        sendFader();
        invalidate();
    }

    // ------------------------------------------------------------------
    // Layout
    // ------------------------------------------------------------------
    @Override
    public WindowInsets onApplyWindowInsets(WindowInsets in) {
        int l = 0, t = 0, r = 0, b = 0;
        if (Build.VERSION.SDK_INT >= 30) {
            Insets c = in.getInsets(WindowInsets.Type.displayCutout());
            l = c.left; t = c.top; r = c.right; b = c.bottom;
        } else if (Build.VERSION.SDK_INT >= 28) {
            DisplayCutout c = in.getDisplayCutout();
            if (c != null) { l = c.getSafeInsetLeft(); t = c.getSafeInsetTop(); r = c.getSafeInsetRight(); b = c.getSafeInsetBottom(); }
        }
        safe.set(l, t, r, b);
        layoutAll(getWidth(), getHeight());
        invalidate();
        return in;
    }

    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) {
        layoutAll(w, h);
    }

    private void layoutAll(int w, int h) {
        if (w == 0 || h == 0 || prefs == null) return;
        float pad = 14 * dp;
        float left = safe.left + pad, right = w - safe.right - pad, top = safe.top + pad * 0.6f, bottom = h - safe.bottom - pad;
        float barH = 40 * dp;
        // Top bar
        float sw = text(14).measureText("Settings") + 28 * dp;
        settingsBtn.set(right - sw, top, right, top + 34 * dp);
        statusPill.set(left + 150 * dp, top, settingsBtn.left - 10 * dp, top + 34 * dp);
        float bodyTop = top + barH + 6 * dp;

        float width = right - left;
        float cw = Math.max(250 * dp, Math.min(width * 0.44f, 440 * dp));
        float gap = pad * 1.4f;
        RectF deck = new RectF(), ctl = new RectF();
        if (prefs.platterLeft) {
            deck.set(left, bodyTop, right - cw - gap, bottom);
            ctl.set(right - cw, bodyTop, right, bottom);
        } else {
            ctl.set(left, bodyTop, left + cw, bottom);
            deck.set(left + cw + gap, bodyTop, right, bottom);
        }
        // Platter or strip
        float rad = Math.min(deck.width(), deck.height()) / 2f;
        platter.set(deck.centerX() - rad, deck.centerY() - rad, deck.centerX() + rad, deck.centerY() + rad);
        float sW = Math.min(deck.width() * 0.6f, 220 * dp);
        strip.set(deck.centerX() - sW / 2, deck.top, deck.centerX() + sW / 2, deck.bottom);
        pm.cx = platter.centerX();
        pm.cy = platter.centerY();
        pm.radius = rad;
        pm.stripLength = strip.height();

        // Controls: buttons (2 x 4), cut pad, fader
        float bh = 46 * dp, bg = 8 * dp;
        float bw = (ctl.width() - bg * 3) / 4f;
        for (int i = 0; i < btn.length; ++i) {
            int row = i / 4, col = i % 4;
            float x = ctl.left + col * (bw + bg), y = ctl.top + row * (bh + bg);
            btn[i].set(x, y, x + bw, y + bh);
        }
        float faderH = 70 * dp;
        faderBox.set(ctl.left, ctl.bottom - faderH, ctl.right, ctl.bottom);
        float knobHalf = 22 * dp;
        faderTrack.set(faderBox.left + knobHalf + 10 * dp, faderBox.centerY() - 2 * dp, faderBox.right - knobHalf - 10 * dp,
                faderBox.centerY() + 2 * dp);
        cutPad.set(ctl.left, ctl.top + 2 * (bh + bg) + 4 * dp, ctl.right, faderBox.top - 12 * dp);

        if (Build.VERSION.SDK_INT >= 29) {
            List<Rect> ex = new ArrayList<>();
            RectF d = prefs.mode == PlatterMath.STRIP ? strip : platter;
            ex.add(new Rect((int) d.left, (int) d.top, (int) d.right, (int) d.bottom));
            ex.add(new Rect((int) faderBox.left, (int) faderBox.top, (int) faderBox.right, (int) faderBox.bottom));
            setSystemGestureExclusionRects(ex); // don't let edge swipes (back) steal scratches
        }
    }

    // ------------------------------------------------------------------
    // Touch
    // ------------------------------------------------------------------
    private int hit(float x, float y) {
        if (settingsBtn.contains(x, y)) return T_SETTINGS;
        if (statusPill.contains(x, y)) return T_STATUS;
        for (int i = 0; i < btn.length; ++i)
            if (btn[i].contains(x, y)) return i;
        if (cutPad.contains(x, y)) return T_CUT;
        RectF fb = new RectF(faderBox);
        fb.inset(0, -10 * dp);
        if (fb.contains(x, y)) return T_FADER;
        if (prefs.mode == PlatterMath.STRIP) {
            RectF s = new RectF(strip);
            s.inset(-24 * dp, 0);
            if (s.contains(x, y)) return T_PLATTER;
        } else {
            float dx = x - platter.centerX(), dy = y - platter.centerY(), r = platter.width() / 2 + 20 * dp;
            if (dx * dx + dy * dy <= r * r) return T_PLATTER;
        }
        return T_NONE;
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        int a = e.getActionMasked();
        switch (a) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                if (a == MotionEvent.ACTION_DOWN) requestUnbufferedDispatch(e); // every touch sample, not one per frame
                int i = e.getActionIndex(), id = e.getPointerId(i);
                float x = e.getX(i), y = e.getY(i);
                int t = hit(x, y);
                if (t == T_PLATTER && platterPointer != -1) t = T_NONE; // one hand on the record
                targets.put(id, t);
                down(t, id, x, y);
                break;
            }
            case MotionEvent.ACTION_MOVE: {
                int steps = 0;
                for (int i = 0; i < e.getPointerCount(); ++i) {
                    int id = e.getPointerId(i), t = targets.get(id, T_NONE);
                    if (t == T_PLATTER) {
                        for (int h = 0; h < e.getHistorySize(); ++h) steps += platterMove(e.getHistoricalX(i, h), e.getHistoricalY(i, h));
                        steps += platterMove(e.getX(i), e.getY(i));
                    } else if (t == T_FADER) {
                        faderTo(e.getX(i));
                    }
                }
                if (steps != 0) {
                    int n = Protocol.jog(steps, buf);
                    if (link != null) link.send(buf, n);
                    invalidate();
                }
                break;
            }
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP: {
                int i = e.getActionIndex(), id = e.getPointerId(i);
                int t = targets.get(id, T_NONE);
                targets.delete(id);
                up(t, id, e.getX(i), e.getY(i));
                break;
            }
            case MotionEvent.ACTION_CANCEL:
                releaseAll();
                break;
            default:
                break;
        }
        return true;
    }

    private void down(int t, int id, float x, float y) {
        if (t == T_PLATTER) {
            platterPointer = id;
            pm.resetSteps();
            pm.touchDown(x, y);
            sendNote(Protocol.TOUCH_NOTE, true);
            haptic(HapticFeedbackConstants.VIRTUAL_KEY);
        } else if (t == T_FADER) {
            faderTo(x);
        } else if (t == T_CUT) {
            if (cutCount++ == 0) sendFader();
            haptic(HapticFeedbackConstants.KEYBOARD_TAP);
        } else if (t >= 0 && t < btn.length) {
            btnDown[t] = true;
            send(Protocol.button(BTN_INDEX[t], true, buf));
            haptic(HapticFeedbackConstants.KEYBOARD_TAP);
        }
        invalidate();
    }

    private void up(int t, int id, float x, float y) {
        if (t == T_PLATTER && id == platterPointer) {
            platterPointer = -1;
            pm.touchUp();
            sendNote(Protocol.TOUCH_NOTE, false);
        } else if (t == T_CUT) {
            if (--cutCount <= 0) { cutCount = 0; sendFader(); }
        } else if (t >= 0 && t < btn.length) {
            btnDown[t] = false;
            send(Protocol.button(BTN_INDEX[t], false, buf));
        } else if (t == T_SETTINGS && settingsBtn.contains(x, y)) {
            if (host != null) host.onSettingsTapped();
        } else if (t == T_STATUS && statusPill.contains(x, y)) {
            if (host != null) host.onStatusTapped();
        }
        invalidate();
    }

    /** Lets go of everything (app paused, touch cancelled). */
    public void releaseAll() {
        if (platterPointer != -1) {
            platterPointer = -1;
            pm.touchUp();
            sendNote(Protocol.TOUCH_NOTE, false);
        }
        for (int i = 0; i < btn.length; ++i)
            if (btnDown[i]) { btnDown[i] = false; send(Protocol.button(BTN_INDEX[i], false, buf)); }
        if (cutCount > 0) { cutCount = 0; sendFader(); }
        targets.clear();
        invalidate();
    }

    private int platterMove(float x, float y) {
        double turns = pm.move(x, y);
        if (turns == 0) return 0;
        recordTurns += turns;
        tickAcc += Math.abs(turns);
        if (tickAcc >= 1.0 / 24) { // a tick every 15 degrees, like the ridges of a platter
            tickAcc = 0;
            haptic(HapticFeedbackConstants.CLOCK_TICK);
        }
        return pm.toSteps(turns);
    }

    private void faderTo(float x) {
        float p = (x - faderTrack.left) / faderTrack.width();
        faderPos = Math.max(0f, Math.min(1f, p));
        sendFader();
        invalidate();
    }

    /** What we tell the computer: 0 = open .. 1 = closed (the ScratchPad and hardware convention). */
    private float faderValue() {
        if (cutCount > 0) return prefs.cutOpens ? 0f : 1f;
        // The knob at the platter's side means open
        float v = prefs.platterLeft ? faderPos : 1f - faderPos;
        return prefs.faderReverse ? 1f - v : v;
    }

    private void sendFader() {
        if (prefs == null) return;
        float v = faderValue();
        int q = Math.round(v * 16383f);
        if (q == lastFaderSent) return;
        lastFaderSent = q;
        send(Protocol.fader(v, buf));
    }

    private void sendNote(int note, boolean down) {
        send(Protocol.note(note, down, buf));
    }

    private void send(int n) {
        if (link != null) link.send(buf, n);
    }

    private void haptic(int kind) {
        if (prefs != null && prefs.haptics) performHapticFeedback(kind);
    }

    // ------------------------------------------------------------------
    // Drawing
    // ------------------------------------------------------------------
    private Paint text(float sizeDp) {
        text.setTextSize(sizeDp * dp);
        return text;
    }

    private void label(Canvas c, String s, float cx, float cy, float sizeDp, int color, Typeface tf) {
        text.setTypeface(tf);
        text(sizeDp).setColor(color);
        Paint.FontMetrics fm = text.getFontMetrics();
        c.drawText(s, cx - text.measureText(s) / 2, cy - (fm.ascent + fm.descent) / 2, text);
        text.setTypeface(ui);
    }

    private void spaced(Canvas c, String s, float x, float cy, float sizeDp, int color, float spacingDp) {
        text(sizeDp).setColor(color);
        text.setLetterSpacing(spacingDp * dp / (sizeDp * dp));
        Paint.FontMetrics fm = text.getFontMetrics();
        c.drawText(s, x, cy - (fm.ascent + fm.descent) / 2, text);
        text.setLetterSpacing(0);
    }

    private static int alpha(int color, float a) {
        return (color & 0x00FFFFFF) | (Math.round(Math.max(0, Math.min(1, a)) * 255) << 24);
    }

    @Override
    protected void onDraw(Canvas c) {
        if (prefs == null) return;
        c.drawColor(BG);
        drawTopBar(c);
        if (prefs.mode == PlatterMath.STRIP) drawStrip(c);
        else drawPlatter(c);
        drawButtons(c);
        drawCutPad(c);
        drawFader(c);
    }

    private void drawTopBar(Canvas c) {
        float cy = statusPill.centerY();
        float x = safe.left + 14 * dp;
        // Wordmark: small record + SCRATCHPAD TOUCH
        fill.setColor(TEXT);
        c.drawCircle(x + 9 * dp, cy, 9 * dp, fill);
        fill.setColor(ACCENT);
        c.drawCircle(x + 9 * dp, cy, 4 * dp, fill);
        spaced(c, "SCRATCHPAD", x + 26 * dp, cy - 6 * dp, 11, TEXT, 2.2f);
        spaced(c, "TOUCH", x + 26 * dp, cy + 8 * dp, 9, ACCENT, 2.6f);

        boolean on = link != null && link.connected();
        fill.setColor(PANEL);
        float r = statusPill.height() / 2;
        RectF sp = new RectF(statusPill);
        String msg;
        if (link == null || !link.supported()) msg = "This phone has no MIDI support";
        else if (on) msg = "Connected to computer";
        else msg = "Not connected \u00b7 tap for help";
        float tw = text(13).measureText(msg) + 40 * dp;
        sp.right = Math.min(sp.right, sp.left + tw);
        c.drawRoundRect(sp, r, r, fill);
        fill.setColor(on ? GREEN : FAINT);
        c.drawCircle(sp.left + 16 * dp, cy, 4.5f * dp, fill);
        text(13).setColor(on ? TEXT : DIM);
        c.save();
        c.clipRect(sp);
        Paint.FontMetrics fm = text.getFontMetrics();
        c.drawText(msg, sp.left + 28 * dp, cy - (fm.ascent + fm.descent) / 2, text);
        c.restore();

        fill.setColor(PANEL2);
        c.drawRoundRect(settingsBtn, r, r, fill);
        label(c, "Settings", settingsBtn.centerX(), cy, 14, TEXT, ui);
    }

    private void drawPlatter(Canvas c) {
        float cx = platter.centerX(), cy = platter.centerY(), R = platter.width() / 2;
        boolean touched = platterPointer != -1;
        // Platter rim with strobe dots
        fill.setColor(PANEL2);
        c.drawCircle(cx, cy, R, fill);
        fill.setColor(PANEL3);
        int dots = 72;
        for (int i = 0; i < dots; ++i) {
            double a = i * 2 * Math.PI / dots;
            c.drawCircle(cx + (float) Math.cos(a) * (R - 6 * dp), cy + (float) Math.sin(a) * (R - 6 * dp), 1.6f * dp, fill);
        }
        // Record
        float rr = R - 14 * dp;
        fill.setColor(Color.rgb(14, 15, 18));
        c.drawCircle(cx, cy, rr, fill);
        stroke.setStrokeWidth(1f * dp);
        for (int i = 0; i < 16; ++i) {
            float gr = rr * (0.42f + 0.56f * i / 15f);
            stroke.setColor(alpha(Color.WHITE, (i % 3 == 0) ? 0.07f : 0.035f));
            c.drawCircle(cx, cy, gr, stroke);
        }
        // Rotating parts: sheen, label, marker
        c.save();
        c.rotate((float) (recordTurns * 360.0 % 360.0), cx, cy);
        stroke.setStrokeWidth(rr * 0.5f);
        stroke.setColor(alpha(Color.WHITE, 0.025f));
        RectF sheen = new RectF(cx - rr * 0.7f, cy - rr * 0.7f, cx + rr * 0.7f, cy + rr * 0.7f);
        c.drawArc(sheen, -60, 40, false, stroke);
        c.drawArc(sheen, 120, 40, false, stroke);
        float lr = rr * 0.34f;
        fill.setColor(ACCENT);
        c.drawCircle(cx, cy, lr, fill);
        fill.setColor(alpha(Color.BLACK, 0.18f));
        c.drawCircle(cx, cy, lr * 0.62f, fill);
        // Marker: a white sticker line from the label to the edge, so you can see where the record is
        fill.setColor(TEXT);
        RectF mark = new RectF(cx - 3 * dp, cy - rr + 6 * dp, cx + 3 * dp, cy - lr - 6 * dp);
        c.drawRoundRect(mark, 3 * dp, 3 * dp, fill);
        label(c, "SP", cx, cy + lr * 0.62f, 11, alpha(Color.WHITE, 0.85f), ui);
        c.restore();
        fill.setColor(BG);
        c.drawCircle(cx, cy, 4 * dp, fill);
        if (touched) {
            stroke.setStrokeWidth(3 * dp);
            stroke.setColor(ACCENT);
            c.drawCircle(cx, cy, R - 1.5f * dp, stroke);
        }
    }

    private void drawStrip(Canvas c) {
        boolean touched = platterPointer != -1;
        float r = 16 * dp;
        fill.setColor(PANEL2);
        c.drawRoundRect(strip, r, r, fill);
        c.save();
        c.clipRect(strip.left, strip.top + 8 * dp, strip.right, strip.bottom - 8 * dp);
        // Ridges that move with the record
        float spacing = 22 * dp;
        float off = (float) (-(recordTurns / prefs.stripTurns) * strip.height() % spacing);
        if (off < 0) off += spacing;
        stroke.setStrokeWidth(2 * dp);
        int i = 0;
        for (float y = strip.top + off - spacing; y < strip.bottom + spacing; y += spacing, ++i) {
            stroke.setColor(alpha(Color.WHITE, 0.10f));
            c.drawLine(strip.left + 18 * dp, y, strip.right - 18 * dp, y, stroke);
        }
        c.restore();
        // Center line: the "needle"
        fill.setColor(alpha(ACCENT, touched ? 1f : 0.6f));
        c.drawRect(strip.left, strip.centerY() - 1.5f * dp, strip.right, strip.centerY() + 1.5f * dp, fill);
        label(c, "\u25b2 forward", strip.centerX(), strip.top + 22 * dp, 12, DIM, ui);
        label(c, "back \u25bc", strip.centerX(), strip.bottom - 22 * dp, 12, DIM, ui);
        if (touched) {
            stroke.setStrokeWidth(3 * dp);
            stroke.setColor(ACCENT);
            RectF s = new RectF(strip);
            s.inset(1.5f * dp, 1.5f * dp);
            c.drawRoundRect(s, r, r, stroke);
        }
    }

    private void drawButtons(Canvas c) {
        float r = 10 * dp;
        for (int i = 0; i < btn.length; ++i) {
            boolean dn = btnDown[i];
            int base = i == 3 ? REC : ACCENT;
            fill.setColor(dn ? alpha(base, 0.35f) : PANEL2);
            c.drawRoundRect(btn[i], r, r, fill);
            if (dn) {
                stroke.setStrokeWidth(1.5f * dp);
                stroke.setColor(base);
                c.drawRoundRect(btn[i], r, r, stroke);
            }
            label(c, BTN_LABELS[i], btn[i].centerX(), btn[i].centerY(), 14, dn ? TEXT : (i == 3 ? alpha(REC, 0.9f) : TEXT), ui);
        }
    }

    private void drawCutPad(Canvas c) {
        boolean dn = cutCount > 0;
        float r = 14 * dp;
        fill.setColor(dn ? alpha(ACCENT, 0.85f) : PANEL);
        c.drawRoundRect(cutPad, r, r, fill);
        stroke.setStrokeWidth(1.5f * dp);
        stroke.setColor(dn ? ACCENT : PANEL3);
        c.drawRoundRect(cutPad, r, r, stroke);
        String big = prefs.cutOpens ? "OPEN" : "CUT";
        text.setLetterSpacing(0.2f);
        label(c, big, cutPad.centerX(), cutPad.centerY() - 6 * dp, 26, dn ? Color.WHITE : TEXT, ui);
        text.setLetterSpacing(0);
        label(c, prefs.cutOpens ? "hold to let the sound through" : "hold to cut the sound", cutPad.centerX(),
                cutPad.centerY() + 20 * dp, 12, dn ? alpha(Color.WHITE, 0.8f) : DIM, ui);
    }

    private void drawFader(Canvas c) {
        float r = 14 * dp;
        fill.setColor(PANEL);
        c.drawRoundRect(faderBox, r, r, fill);
        // Track and ticks
        fill.setColor(PANEL3);
        c.drawRoundRect(faderTrack, 2 * dp, 2 * dp, fill);
        stroke.setStrokeWidth(1 * dp);
        stroke.setColor(FAINT);
        for (int i = 0; i <= 10; ++i) {
            float x = faderTrack.left + faderTrack.width() * i / 10f;
            float h = (i % 5 == 0) ? 9 * dp : 5 * dp;
            c.drawLine(x, faderTrack.top - 8 * dp - h, x, faderTrack.top - 8 * dp, stroke);
        }
        // Open-side hint
        boolean openRight = !prefs.platterLeft ^ prefs.faderReverse;
        float hx = openRight ? faderTrack.right : faderTrack.left;
        label(c, "open", hx, faderBox.bottom - 12 * dp, 10, FAINT, ui);
        // Knob
        float open = 1f - faderValueNoCut();
        float kx = faderTrack.left + faderTrack.width() * faderPos;
        RectF knob = new RectF(kx - 18 * dp, faderBox.centerY() - 20 * dp, kx + 18 * dp, faderBox.centerY() + 20 * dp);
        fill.setColor(PANEL3);
        c.drawRoundRect(knob, 7 * dp, 7 * dp, fill);
        fill.setColor(alpha(ACCENT, 0.35f + 0.65f * open));
        c.drawRect(kx - 1.5f * dp, knob.top + 6 * dp, kx + 1.5f * dp, knob.bottom - 6 * dp, fill);
    }

    private float faderValueNoCut() {
        float v = prefs.platterLeft ? faderPos : 1f - faderPos;
        return prefs.faderReverse ? 1f - v : v;
    }
}
