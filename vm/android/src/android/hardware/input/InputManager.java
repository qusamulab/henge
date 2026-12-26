package android.hardware.input;

import android.os.Handler;
import android.os.Looper;
import android.view.InputDevice;
import java.util.ArrayList;

public final class InputManager {
    public interface InputDeviceListener {
        void onInputDeviceAdded(int deviceId);
        void onInputDeviceRemoved(int deviceId);
        void onInputDeviceChanged(int deviceId);
    }

    private static final class Registration {
        final InputDeviceListener listener;
        final Handler handler;
        Registration(InputDeviceListener l, Handler h) { listener = l; handler = h; }
    }

    private static final InputManager INSTANCE = new InputManager();
    private static final ArrayList<Registration> registrations = new ArrayList<Registration>();

    private InputManager() {}
    public static InputManager henge_get() { return INSTANCE; }

    public int[] getInputDeviceIds() { return InputDevice.getDeviceIds(); }
    public InputDevice getInputDevice(int id) { return InputDevice.getDevice(id); }
    public void registerInputDeviceListener(InputDeviceListener l, Handler h) {
        if (l == null) throw new IllegalArgumentException("listener must not be null");
        synchronized (registrations) { registrations.add(new Registration(l, h != null ? h : new Handler(Looper.getMainLooper()))); }
    }
    public void unregisterInputDeviceListener(InputDeviceListener l) {
        synchronized (registrations) {
            for (int i = registrations.size() - 1; i >= 0; i--) if (registrations.get(i).listener == l) registrations.remove(i);
        }
    }

    public static void henge_changed(final int id, final boolean wasThere, final boolean there) {
        Registration[] all;
        synchronized (registrations) { all = registrations.toArray(new Registration[registrations.size()]); }
        for (final Registration r : all) r.handler.post(new Runnable() {
            public void run() {
                if (wasThere && there) r.listener.onInputDeviceChanged(id);
                else if (there) r.listener.onInputDeviceAdded(id);
                else if (wasThere) r.listener.onInputDeviceRemoved(id);
            }
        });
    }
}
