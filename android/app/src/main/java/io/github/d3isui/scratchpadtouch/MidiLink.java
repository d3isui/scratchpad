package io.github.d3isui.scratchpadtouch;

import android.content.Context;
import android.media.midi.MidiDevice;
import android.media.midi.MidiDeviceInfo;
import android.media.midi.MidiInputPort;
import android.media.midi.MidiManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;

import java.io.IOException;
import java.util.ArrayList;
import java.util.Collection;
import java.util.List;

/**
 * Sends MIDI to the computer. When the phone's USB mode is set to MIDI, Android offers a MIDI device
 * for the USB connection ("USB peripheral port"); whatever we write to its input port goes to the computer.
 * Connects automatically when that port appears and reconnects after unplugging.
 */
public final class MidiLink {
    public interface Listener {
        void onLinkChanged();
    }

    public static final String AUTO = "auto";

    private final MidiManager mm;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Listener listener;
    private final byte[] hello;
    private String preferred = AUTO;
    private MidiDeviceInfo info;
    private MidiDevice device;
    private MidiInputPort port;
    private boolean opening, started;

    private final MidiManager.DeviceCallback callback = new MidiManager.DeviceCallback() {
        @Override
        public void onDeviceAdded(MidiDeviceInfo d) {
            scan();
        }

        @Override
        public void onDeviceRemoved(MidiDeviceInfo d) {
            if (info != null && d.getId() == info.getId()) {
                close();
                listener.onLinkChanged();
            }
        }
    };

    private final Runnable helloTask = new Runnable() {
        @Override
        public void run() {
            if (port != null) send(hello, hello.length);
            else if (!opening) scan(); // belt and braces: some phones don't report the port reliably
            handler.postDelayed(this, 500);
        }
    };

    public MidiLink(Context ctx, Listener listener) {
        this.listener = listener;
        mm = (MidiManager) ctx.getSystemService(Context.MIDI_SERVICE);
        hello = Protocol.hello("ScratchPad Touch (" + Build.MODEL + ")");
    }

    public boolean supported() {
        return mm != null;
    }

    public boolean connected() {
        return port != null;
    }

    public String deviceName() {
        return info == null ? "" : name(info);
    }

    public void setPreferred(String name) {
        if (name == null) name = AUTO;
        if (name.equals(preferred)) return;
        preferred = name;
        close();
        scan();
        listener.onLinkChanged();
    }

    public void start() {
        if (mm == null || started) return;
        started = true;
        if (Build.VERSION.SDK_INT >= 33) {
            mm.registerDeviceCallback(MidiManager.TRANSPORT_MIDI_BYTE_STREAM, handler::post, callback);
        } else {
            registerLegacy();
        }
        scan();
        handler.post(helloTask);
    }

    @SuppressWarnings("deprecation")
    private void registerLegacy() {
        mm.registerDeviceCallback(callback, handler);
    }

    public void stop() {
        if (!started) return;
        started = false;
        handler.removeCallbacks(helloTask);
        mm.unregisterDeviceCallback(callback);
        close();
    }

    /** Every MIDI device we could send to (has an input port). */
    public List<MidiDeviceInfo> outputs() {
        List<MidiDeviceInfo> out = new ArrayList<>();
        if (mm == null) return out;
        for (MidiDeviceInfo d : devices())
            if (d.getInputPortCount() > 0) out.add(d);
        return out;
    }

    @SuppressWarnings("deprecation")
    private Collection<MidiDeviceInfo> devices() {
        List<MidiDeviceInfo> list = new ArrayList<>();
        if (Build.VERSION.SDK_INT >= 33) {
            list.addAll(mm.getDevicesForTransport(MidiManager.TRANSPORT_MIDI_BYTE_STREAM));
        } else {
            for (MidiDeviceInfo d : mm.getDevices()) list.add(d);
        }
        return list;
    }

    public static String name(MidiDeviceInfo d) {
        Bundle p = d.getProperties();
        String n = p.getString(MidiDeviceInfo.PROPERTY_NAME);
        if (n == null || n.isEmpty()) n = p.getString(MidiDeviceInfo.PROPERTY_PRODUCT);
        return n == null ? "MIDI device " + d.getId() : n;
    }

    /** The phone's own USB connection to a computer, as opposed to a USB MIDI keyboard plugged into the phone. */
    @SuppressWarnings("deprecation")
    public static boolean isUsbPeripheral(MidiDeviceInfo d) {
        String n = name(d).toLowerCase(java.util.Locale.ROOT);
        if (n.contains("peripheral")) return true;
        return d.getType() == MidiDeviceInfo.TYPE_USB && d.getProperties().getParcelable(MidiDeviceInfo.PROPERTY_USB_DEVICE) == null;
    }

    private void scan() {
        if (mm == null || !started || port != null || opening) return;
        MidiDeviceInfo pick = null;
        for (MidiDeviceInfo d : outputs()) {
            if (AUTO.equals(preferred) ? isUsbPeripheral(d) : name(d).equals(preferred)) {
                pick = d;
                break;
            }
        }
        if (pick == null) return;
        final MidiDeviceInfo target = pick;
        opening = true;
        mm.openDevice(target, dev -> {
            opening = false;
            if (dev == null) return;
            if (!started || port != null) {
                closeQuietly(dev);
                return;
            }
            MidiInputPort p = dev.openInputPort(0);
            if (p == null) { // busy (another app has it)
                closeQuietly(dev);
                return;
            }
            device = dev;
            port = p;
            info = target;
            send(hello, hello.length);
            listener.onLinkChanged();
        }, handler);
    }

    public void send(byte[] b, int len) {
        if (port == null || len <= 0) return;
        try {
            port.send(b, 0, len);
        } catch (IOException e) {
            close();
            listener.onLinkChanged();
        }
    }

    private void close() {
        if (port != null) {
            try {
                port.close();
            } catch (IOException ignored) {
            }
            port = null;
        }
        if (device != null) {
            closeQuietly(device);
            device = null;
        }
        info = null;
    }

    private static void closeQuietly(MidiDevice d) {
        try {
            d.close();
        } catch (IOException ignored) {
        }
    }
}
