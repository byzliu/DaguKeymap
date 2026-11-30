package dev.dagu.keymap;

import android.util.SparseIntArray;
import android.view.InputDevice;
import android.view.KeyCharacterMap;

import de.robv.android.xposed.XposedBridge;
import de.robv.android.xposed.XposedHelpers;

final class MouseDevices {
    private final Object inputService;
    private SparseIntArray registered = new SparseIntArray();

    MouseDevices(Object inputService) { this.inputService = inputService; }

    void update(InputDevice[] devices) {
        SparseIntArray next = new SparseIntArray();
        for (InputDevice device : devices) {
            if (device == null || !device.isExternal() || device.isVirtual()
                    || device.supportsSource(InputDevice.SOURCE_TOUCHPAD)) continue;
            boolean relative = device.supportsSource(InputDevice.SOURCE_MOUSE_RELATIVE);
            if (!relative && !device.supportsSource(InputDevice.SOURCE_MOUSE)) continue;
            int id = device.getId();
            if (!hasBluetoothAddress(id)) continue;
            int keys = device.getKeyboardType() == InputDevice.KEYBOARD_TYPE_ALPHABETIC
                    ? id : KeyCharacterMap.VIRTUAL_KEYBOARD;
            next.put(id, keys);
            if (registered.indexOfKey(id) >= 0 && registered.get(id) == keys) continue;
            Module.setMouseDevice(id, keys, true);
            XposedBridge.log("DaguKeymap: Bluetooth mouse ready (id " + id + ", "
                    + (relative ? "relative" : "pointer") + ")");
        }
        for (int i = 0; i < registered.size(); i++) {
            int id = registered.keyAt(i);
            if (next.indexOfKey(id) < 0) Module.setMouseDevice(id, 0, false);
        }
        registered = next;
    }

    private boolean hasBluetoothAddress(int id) {
        // IMS resolves the transport from the InputReader identifier. Query off the reader thread.
        try {
            String address = (String) XposedHelpers.callMethod(inputService, "getInputDeviceBluetoothAddress", id);
            return address != null && !address.isEmpty();
        } catch (RuntimeException error) {
            XposedBridge.log(error);
            return false;
        }
    }
}
