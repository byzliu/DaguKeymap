package dev.dagu.keymap;

import android.app.KeyguardManager;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.database.ContentObserver;
import android.database.Cursor;
import android.os.Build;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.PowerManager;
import android.util.SparseBooleanArray;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.ViewConfiguration;

import de.robv.android.xposed.IXposedHookLoadPackage;
import de.robv.android.xposed.XC_MethodHook;
import de.robv.android.xposed.XposedBridge;
import de.robv.android.xposed.XposedHelpers;
import de.robv.android.xposed.callbacks.XC_LoadPackage;

public final class Module implements IXposedHookLoadPackage {
    private static final int INTERACTIVE = 0x20000000;
    private static volatile int keyboardId = -1;
    private static volatile boolean nativeReady;
    private static volatile int options;
    private static boolean unlocked;
    private static volatile KeyguardManager keyguard;
    private static volatile PowerManager power;
    private static InputDevice[] latestDevices = new InputDevice[0];
    private static Handler mouseHandler;
    private static MouseDevices mice;
    private static final Runnable refreshMice = new Runnable() {
        @Override public void run() {
            InputDevice[] snapshot;
            synchronized (Module.class) { snapshot = latestDevices; }
            mice.update(snapshot);
        }
    };
    private static native int startNative();
    private static native void configureNative(int deviceId, int options, int repeatDelay, int repeatInterval, boolean unlocked);
    private static native void cancelRepeats();
    private static native void runRepeats();
    static native void setMouseDevice(int id, int keyboardId, boolean present);
    private static native boolean mouseCompatible();

    @Override public void handleLoadPackage(XC_LoadPackage.LoadPackageParam app) {
        if (!"android".equals(app.packageName) || !"android".equals(app.processName)
                || !"dagu".equals(Build.DEVICE) || Build.VERSION.SDK_INT != 34) return;
        try {
            ClassLoader loader = app.classLoader;
            Class<?> ims = XposedHelpers.findClass("com.android.server.input.InputManagerService", loader);
            Class<?> miui = XposedHelpers.findClass("com.android.server.policy.MiuiKeyInterceptExtend", loader);
            Class<?> window = XposedHelpers.findClass("com.android.server.policy.WindowManagerPolicy$WindowState", loader);
            Class<?> windowPolicy = XposedHelpers.findClass("com.android.server.policy.BaseMiuiPhoneWindowManager", loader);
            XposedHelpers.findAndHookMethod(windowPolicy, "onDefaultDisplayFocusChangedLw", window, new XC_MethodHook() {
                @Override protected void beforeHookedMethod(MethodHookParam p) {
                    if (nativeReady) cancelRepeats();
                }
            });
            for (String stage : new String[] {"getKeyInterceptTypeBeforeQueueing", "getKeyInterceptTypeBeforeDispatching"}) {
                XposedHelpers.findAndHookMethod(miui, stage, KeyEvent.class, int.class, window, new PassWindowsKeys());
            }
            XposedHelpers.findAndHookMethod(ims, "notifyInputDevicesChanged", InputDevice[].class, new XC_MethodHook() {
                @Override protected void afterHookedMethod(MethodHookParam p) {
                    updateDevices((InputDevice[]) p.args[0]);
                }
            });
            XposedHelpers.findAndHookMethod(ims, "systemRunning", new XC_MethodHook() {
                @Override protected void afterHookedMethod(MethodHookParam p) {
                    Context context = (Context) XposedHelpers.getObjectField(p.thisObject, "mContext");
                    keyguard = context.getSystemService(KeyguardManager.class);
                    power = context.getSystemService(PowerManager.class);
                    try {
                        System.loadLibrary("dagukeymap");
                        int result = startNative();
                        if (result != 0) {
                            log("Inactive. Native compatibility check " + result);
                            return;
                        }
                        synchronized (Module.class) {
                            if (nativeReady) return;
                            nativeReady = true;
                            InputDevice[] devices = (InputDevice[]) XposedHelpers.getObjectField(p.thisObject, "mOriginInputDevices");
                            updateDevices(devices);
                        }
                        Thread worker = new Thread("Dagu keyboard repeat") {
                            @Override public void run() { runRepeats(); }
                        };
                        worker.setDaemon(true);
                        worker.start();
                        startOptionsObserver(context, p.thisObject);
                        log("Input hooks ready");
                    } catch (Throwable error) { XposedBridge.log(error); }
                }
            });
        } catch (Throwable error) { XposedBridge.log(error); }
    }

    private static synchronized void updateDevices(InputDevice[] devices) {
        if (!nativeReady || devices == null) return;
        latestDevices = devices.clone();
        if (mouseHandler != null) {
            mouseHandler.removeCallbacks(refreshMice);
            mouseHandler.post(refreshMice);
        }
        int id = -1;
        for (InputDevice d : devices) {
            if (d != null && d.getVendorId() == 0x15d9 && d.getProductId() == 0x00a3
                    && "Xiaomi Keyboard".equals(d.getName()) && !d.isVirtual()
                    && d.supportsSource(InputDevice.SOURCE_KEYBOARD)) {
                id = d.getId();
                break;
            }
        }
        if (keyboardId != id) {
            keyboardId = id;
            publishConfiguration();
            log(id < 0 ? "Keyboard disconnected" : "Xiaomi Keyboard ready (id " + id + ")");
        }
    }

    private static synchronized void publishConfiguration() {
        if (nativeReady) configureNative(keyboardId, options, ViewConfiguration.getKeyRepeatTimeout(),
                                         ViewConfiguration.getKeyRepeatDelay(), unlocked);
    }

    private static void startOptionsObserver(final Context context, final Object inputService) {
        HandlerThread thread = new HandlerThread("Dagu keyboard settings");
        thread.start();
        final Handler handler = new Handler(thread.getLooper());
        if (mouseCompatible()) {
            synchronized (Module.class) {
                mice = new MouseDevices(inputService);
                mouseHandler = handler;
                handler.post(refreshMice);
            }
        } else {
            log("Mouse input layout is unsupported");
        }
        final Runnable load = new Runnable() {
            private boolean registered;
            @Override public void run() {
                try {
                    if (!registered) {
                        final Runnable reload = this;
                        context.getContentResolver().registerContentObserver(MapOptions.URI, false, new ContentObserver(handler) {
                            @Override public void onChange(boolean selfChange) { handler.post(reload); }
                        });
                        registered = true;
                    }
                    try (Cursor c = context.getContentResolver().query(MapOptions.URI, new String[]{MapOptions.COLUMN_FLAGS},
                                                                       null, null, null)) {
                        if (c == null || !c.moveToFirst()) throw new IllegalStateException("Settings unavailable");
                        synchronized (Module.class) {
                            int flags = c.getInt(0) & MapOptions.ALL;
                            if (options != flags) { options = flags; log("Mapping flags " + flags); }
                            unlocked = power.isInteractive() && !keyguard.isKeyguardLocked();
                            publishConfiguration();
                        }
                    }
                } catch (RuntimeException e) {
                    // PackageManager can publish this direct-boot provider after IMS becomes ready.
                    handler.removeCallbacks(this);
                    handler.postDelayed(this, 2000);
                }
            }
        };
        IntentFilter filter = new IntentFilter();
        filter.addAction(Intent.ACTION_SCREEN_OFF);
        filter.addAction(Intent.ACTION_SCREEN_ON);
        filter.addAction(Intent.ACTION_USER_PRESENT);
        filter.addAction(Intent.ACTION_USER_UNLOCKED);
        context.registerReceiver(new BroadcastReceiver() {
            @Override public void onReceive(Context ctx, Intent intent) {
                synchronized (Module.class) {
                    unlocked = !Intent.ACTION_SCREEN_OFF.equals(intent.getAction())
                            && power.isInteractive() && !keyguard.isKeyguardLocked();
                    if (!unlocked) cancelRepeats();
                    publishConfiguration();
                }
                handler.removeCallbacks(load);
                handler.post(load);
            }
        }, filter, null, handler, Context.RECEIVER_NOT_EXPORTED);
        handler.post(load);
    }

    private static void log(String status) { XposedBridge.log("DaguKeymap: " + status); }

    private static final class PassWindowsKeys extends XC_MethodHook {
        private final SparseBooleanArray pendingUps = new SparseBooleanArray();
        private int lastId = -1;

        @Override protected synchronized void beforeHookedMethod(MethodHookParam p) {
            int target = keyboardId;
            if (lastId != target) {
                pendingUps.clear();
                lastId = target;
            }
            KeyEvent key = (KeyEvent) p.args[0];
            if (target < 0 || key.getDeviceId() != target
                    || !key.isFromSource(InputDevice.SOURCE_KEYBOARD)) return;
            int scan = key.getScanCode();
            int code = key.getKeyCode();
            int enabled = (options & MapOptions.ENABLED) != 0 ? options : 0;
            boolean win = (enabled & MapOptions.WIN) != 0 && code == KeyEvent.KEYCODE_META_LEFT && scan == 125;
            boolean chord = (enabled & MapOptions.WIN) != 0 && (key.getMetaState() & KeyEvent.META_META_LEFT_ON) != 0;
            boolean esc = (enabled & MapOptions.ESC) != 0 && code == KeyEvent.KEYCODE_ESCAPE && scan == 1;
            boolean alt = (enabled & MapOptions.DUAL_ALT) != 0 && (code == KeyEvent.KEYCODE_ALT_LEFT && scan == 56
                    || code == KeyEvent.KEYCODE_ALT_RIGHT && scan == 100);
            boolean function = (enabled & MapOptions.FUNCTION) != 0 && code >= KeyEvent.KEYCODE_F1 && code <= KeyEvent.KEYCODE_F12
                    && scan == (code <= KeyEvent.KEYCODE_F10 ? 59 + code - KeyEvent.KEYCODE_F1
                                                             : 87 + code - KeyEvent.KEYCODE_F11);
            boolean up = key.getAction() == KeyEvent.ACTION_UP;
            boolean finishing = up && pendingUps.get(scan);
            if (up) pendingUps.delete(scan);
            if (!(win || chord || function || esc || alt || finishing)) return;
            // InputDispatcher strips INTERACTIVE from synthesized repeats of a held chord.
            boolean interactive = ((int) p.args[1] & INTERACTIVE) != 0
                    || (key.getRepeatCount() > 0 && power != null && power.isInteractive());
            if (!interactive || keyguard == null || keyguard.isKeyguardLocked()) return;
            if (!up) pendingUps.put(scan, true);
            p.setResult(1); // Xiaomi's documented-by-call-site "pass to app" value, at both stages.
        }
    }
}
