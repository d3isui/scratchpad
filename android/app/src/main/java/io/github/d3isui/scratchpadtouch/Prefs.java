package io.github.d3isui.scratchpadtouch;

import android.content.Context;
import android.content.SharedPreferences;

/** User settings, kept in SharedPreferences. */
public final class Prefs {
    public int mode = PlatterMath.PLATTER;   // platter or strip
    public boolean platterLeft = false;      // platter on the left, controls on the right
    public boolean reverse = false;          // record direction
    public float platterGear = 1.0f;         // record turns per finger turn (platter mode)
    public float stripTurns = 0.5f;          // record turns per strip length (strip mode)
    public boolean faderReverse = false;
    public boolean cutOpens = false;         // the pad opens the sound instead of cutting it
    public boolean haptics = true;
    public String device = MidiLink.AUTO;
    public boolean seenHelp = false;

    private final SharedPreferences sp;

    public Prefs(Context ctx) {
        sp = ctx.getSharedPreferences("settings", Context.MODE_PRIVATE);
        mode = sp.getInt("mode", mode);
        platterLeft = sp.getBoolean("platter_left", platterLeft);
        reverse = sp.getBoolean("reverse", reverse);
        platterGear = sp.getFloat("platter_gear", platterGear);
        stripTurns = sp.getFloat("strip_turns", stripTurns);
        faderReverse = sp.getBoolean("fader_reverse", faderReverse);
        cutOpens = sp.getBoolean("cut_opens", cutOpens);
        haptics = sp.getBoolean("haptics", haptics);
        device = sp.getString("device", device);
        seenHelp = sp.getBoolean("seen_help", seenHelp);
    }

    public void save() {
        sp.edit()
                .putInt("mode", mode)
                .putBoolean("platter_left", platterLeft)
                .putBoolean("reverse", reverse)
                .putFloat("platter_gear", platterGear)
                .putFloat("strip_turns", stripTurns)
                .putBoolean("fader_reverse", faderReverse)
                .putBoolean("cut_opens", cutOpens)
                .putBoolean("haptics", haptics)
                .putString("device", device)
                .putBoolean("seen_help", seenHelp)
                .apply();
    }
}
