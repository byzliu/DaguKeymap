package dev.dagu.keymap;

import android.content.ContentResolver;
import android.content.Context;
import android.content.SharedPreferences;
import android.net.Uri;

public final class MapOptions {
    public static final int ENABLED = 1;
    public static final int WIN = 2;
    public static final int FUNCTION = 4;
    public static final int ESC = 8;
    public static final int REPEAT = 16;
    public static final int DUAL_ALT = 32;
    public static final int KEYBOARD = ENABLED | WIN | FUNCTION | ESC | REPEAT | DUAL_ALT;
    public static final int REVERSE_WHEEL = 64;
    public static final int SIDE_NAVIGATION = 128;
    public static final int MOUSE = REVERSE_WHEEL | SIDE_NAVIGATION;
    public static final int ALL = KEYBOARD | MOUSE;

    public static final Uri URI = Uri.parse("content://dev.dagu.keymap.settings/options");
    public static final String COLUMN_FLAGS = "flags";
    private static final String PREFERENCES = "map_options";
    private static final String MOUSE_FLAGS = "mouse_flags";

    private MapOptions() {}

    public static int read(Context context) {
        SharedPreferences settings = preferences(context);
        return (settings.getInt(COLUMN_FLAGS, KEYBOARD) & KEYBOARD)
                | (settings.getInt(MOUSE_FLAGS, MOUSE) & MOUSE);
    }

    public static void write(Context context, int flags) {
        int updated = flags & ALL;
        SharedPreferences settings = preferences(context);
        if (read(context) == updated) return;
        settings.edit().putInt(COLUMN_FLAGS, updated & KEYBOARD)
                .putInt(MOUSE_FLAGS, updated & MOUSE).apply();
        context.getContentResolver().notifyChange(URI, null, ContentResolver.NOTIFY_UPDATE);
    }

    private static SharedPreferences preferences(Context context) {
        Context storage = context.isDeviceProtectedStorage() ? context : context.createDeviceProtectedStorageContext();
        return storage.getSharedPreferences(PREFERENCES, Context.MODE_PRIVATE);
    }
}
