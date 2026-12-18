package io.github.d3isui.scratchpadtouch;

import android.app.Activity;
import android.app.AlertDialog;
import android.media.midi.MidiDeviceInfo;
import android.os.Build;
import android.os.Bundle;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.LinearLayout;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Spinner;
import android.widget.Switch;
import android.widget.TextView;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/** ScratchPad Touch: the phone as a USB MIDI scratch turntable for ScratchPad (or Mixxx). */
public final class MainActivity extends Activity implements MidiLink.Listener, DeckView.Host {
    private DeckView deck;
    private MidiLink link;
    private Prefs prefs;
    private boolean wasConnected;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        prefs = new Prefs(this);
        link = new MidiLink(this, this);
        link.setPreferred(prefs.device);
        deck = new DeckView(this);
        deck.attach(link, prefs, this);
        setContentView(deck);
        Window w = getWindow();
        w.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (Build.VERSION.SDK_INT >= 28)
            w.getAttributes().layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        if (!prefs.seenHelp) {
            prefs.seenHelp = true;
            prefs.save();
            deck.post(this::showHelp);
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        hideSystemBars();
        link.start();
        onLinkChanged();
    }

    @Override
    protected void onPause() {
        deck.releaseAll(); // never leave the record held or a button down on the computer
        link.stop();
        super.onPause();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemBars();
    }

    @SuppressWarnings("deprecation")
    private void hideSystemBars() {
        Window w = getWindow();
        if (Build.VERSION.SDK_INT >= 30) {
            w.setDecorFitsSystemWindows(false);
            WindowInsetsController c = w.getInsetsController();
            if (c != null) {
                c.hide(WindowInsets.Type.systemBars());
                c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            w.getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN);
        }
    }

    @Override
    public void onLinkChanged() {
        boolean on = link.connected();
        if (on && !wasConnected) deck.onConnected();
        wasConnected = on;
        deck.invalidate();
    }

    @Override
    public void onStatusTapped() {
        showHelp();
    }

    // ------------------------------------------------------------------
    // Dialogs
    // ------------------------------------------------------------------
    private int px(float dp) {
        return Math.round(dp * getResources().getDisplayMetrics().density);
    }

    private AlertDialog.Builder builder() {
        return new AlertDialog.Builder(this, android.R.style.Theme_Material_Dialog_Alert);
    }

    private void show(AlertDialog d) {
        d.setOnDismissListener(x -> hideSystemBars());
        d.show();
    }

    private void showHelp() {
        TextView t = new TextView(this);
        t.setTextColor(DeckView.TEXT);
        t.setTextSize(15);
        t.setLineSpacing(0, 1.2f);
        t.setPadding(px(24), px(12), px(24), px(8));
        String status = !link.supported() ? "This phone doesn't support MIDI, so it can't be used as a turntable.\n\n"
                : link.connected() ? "Connected: " + link.deviceName() + "\n\n" : "";
        t.setText(status
                + "1. Plug the phone into the computer with a USB-C data cable.\n\n"
                + "2. Pull down the notification shade, tap the USB notification (\u201cCharging this device via USB\u201d) "
                + "and choose MIDI. On some phones it's under Settings \u203a Connected devices \u203a USB.\n\n"
                + "3. Start ScratchPad on the computer. It finds the phone by itself (Settings \u203a Turntable shows it). "
                + "In Mixxx, use the ScratchPad Turntable mapping.\n\n"
                + "Put a thumb on the platter to grab the record and move it to scratch. Let go and the record plays on. "
                + "Use the other thumb on the fader or the cut pad.");
        ScrollView sv = new ScrollView(this);
        sv.addView(t);
        show(builder().setTitle("Connect to your computer").setView(sv).setPositiveButton("Got it", null).create());
    }

    @Override
    public void onSettingsTapped() {
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setPadding(px(24), px(8), px(24), px(8));

        header(col, "PLATTER");
        RadioGroup mode = radios(col, new String[] {"Round platter", "Strip (drag up and down)"}, prefs.mode);
        Switch left = toggle(col, "Platter on the left", prefs.platterLeft);
        Switch rev = toggle(col, "Reverse direction", prefs.reverse);
        final float[] gear = {prefs.platterGear};
        slider(col, "Platter: record turns per finger turn", 0.25f, 2.0f, prefs.platterGear, v -> gear[0] = v, "%.2f");
        final float[] stripTurns = {prefs.stripTurns};
        slider(col, "Strip: record turns per strip length", 0.1f, 2.0f, prefs.stripTurns, v -> stripTurns[0] = v, "%.2f");

        header(col, "FADER");
        Switch frev = toggle(col, "Reverse fader", prefs.faderReverse);
        RadioGroup cut = radios(col, new String[] {"Pad cuts the sound", "Pad opens the sound (fader parked closed)"},
                prefs.cutOpens ? 1 : 0);

        header(col, "CONNECTION");
        List<String> names = new ArrayList<>();
        names.add("Automatic (USB to computer)");
        List<String> values = new ArrayList<>();
        values.add(MidiLink.AUTO);
        for (MidiDeviceInfo d : link.outputs()) {
            String n = MidiLink.name(d);
            if (!values.contains(n)) { names.add(n); values.add(n); }
        }
        if (!values.contains(prefs.device)) { names.add(prefs.device + " (not found)"); values.add(prefs.device); }
        Spinner sp = new Spinner(this, Spinner.MODE_DROPDOWN);
        ArrayAdapter<String> ad = new ArrayAdapter<>(this, android.R.layout.simple_spinner_dropdown_item, names);
        sp.setAdapter(ad);
        sp.setSelection(Math.max(0, values.indexOf(prefs.device)));
        final String[] device = {prefs.device};
        sp.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> p, View v, int pos, long id) {
                device[0] = values.get(pos);
            }

            @Override
            public void onNothingSelected(AdapterView<?> p) {}
        });
        col.addView(sp);

        header(col, "FEEL");
        Switch hap = toggle(col, "Vibration ticks while scratching", prefs.haptics);

        TextView about = new TextView(this);
        about.setText("ScratchPad Touch " + BuildConfig.VERSION_NAME + " \u00b7 MIT \u00b7 github.com/d3isui/scratchpad");
        about.setTextColor(DeckView.FAINT);
        about.setTextSize(12);
        about.setPadding(0, px(18), 0, px(4));
        col.addView(about);

        ScrollView sv = new ScrollView(this);
        sv.addView(col);
        AlertDialog d = builder().setTitle("Settings").setView(sv).setNegativeButton("Cancel", null)
                .setPositiveButton("Save", (dlg, which) -> {
                    prefs.mode = mode.getCheckedRadioButtonId() == 1 ? PlatterMath.STRIP : PlatterMath.PLATTER;
                    prefs.platterLeft = left.isChecked();
                    prefs.reverse = rev.isChecked();
                    prefs.platterGear = gear[0];
                    prefs.stripTurns = stripTurns[0];
                    prefs.faderReverse = frev.isChecked();
                    prefs.cutOpens = cut.getCheckedRadioButtonId() == 1;
                    prefs.haptics = hap.isChecked();
                    prefs.device = device[0];
                    prefs.save();
                    link.setPreferred(prefs.device);
                    deck.applyPrefs();
                })
                .setNeutralButton("Help", (dlg, which) -> showHelp())
                .create();
        show(d);
    }

    private void header(LinearLayout col, String s) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextColor(DeckView.ACCENT);
        t.setTextSize(12);
        t.setLetterSpacing(0.15f);
        t.setPadding(0, px(16), 0, px(4));
        col.addView(t);
    }

    private Switch toggle(LinearLayout col, String label, boolean on) {
        Switch s = new Switch(this);
        s.setText(label);
        s.setTextColor(DeckView.TEXT);
        s.setTextSize(15);
        s.setChecked(on);
        s.setPadding(0, px(6), 0, px(6));
        col.addView(s, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        return s;
    }

    private RadioGroup radios(LinearLayout col, String[] labels, int checked) {
        RadioGroup g = new RadioGroup(this);
        for (int i = 0; i < labels.length; ++i) {
            RadioButton b = new RadioButton(this);
            b.setId(i);
            b.setText(labels[i]);
            b.setTextColor(DeckView.TEXT);
            b.setTextSize(15);
            g.addView(b);
        }
        g.check(checked);
        col.addView(g);
        return g;
    }

    interface FloatSink {
        void set(float v);
    }

    private void slider(LinearLayout col, String label, float min, float max, float value, FloatSink sink, String fmt) {
        TextView t = new TextView(this);
        t.setTextColor(DeckView.TEXT);
        t.setTextSize(15);
        t.setPadding(0, px(8), 0, 0);
        col.addView(t);
        SeekBar sb = new SeekBar(this);
        final int steps = 1000;
        sb.setMax(steps);
        sb.setProgress(Math.round((value - min) / (max - min) * steps));
        Runnable update = () -> {
            float v = min + (max - min) * sb.getProgress() / (float) steps;
            v = Math.round(v * 100f) / 100f;
            sink.set(v);
            t.setText(label + ":  " + String.format(Locale.US, fmt, v));
        };
        update.run();
        sb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar s, int p, boolean fromUser) {
                update.run();
            }

            @Override
            public void onStartTrackingTouch(SeekBar s) {}

            @Override
            public void onStopTrackingTouch(SeekBar s) {}
        });
        col.addView(sb);
    }
}
