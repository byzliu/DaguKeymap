package dev.dagu.keymap;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;

public final class OptionsProvider extends ContentProvider {
    @Override public boolean onCreate() {
        return true;
    }

    @Override public Cursor query(Uri uri, String[] projection, String selection,
                                  String[] selectionArgs, String sortOrder) {
        checkUri(uri);
        if (projection != null && (projection.length != 1 || !MapOptions.COLUMN_FLAGS.equals(projection[0]))) {
            throw new IllegalArgumentException("Expected the flags column");
        }
        if (selection != null || selectionArgs != null || sortOrder != null) {
            throw new IllegalArgumentException("The options endpoint returns one row");
        }
        Context context = requireContext();
        MatrixCursor result = new MatrixCursor(new String[] {MapOptions.COLUMN_FLAGS}, 1);
        result.newRow().add(MapOptions.read(context));
        result.setNotificationUri(context.getContentResolver(), MapOptions.URI);
        return result;
    }

    @Override public String getType(Uri uri) {
        checkUri(uri);
        return "vnd.android.cursor.item/vnd.dev.dagu.keymap.options";
    }

    @Override public Uri insert(Uri uri, ContentValues values) {
        throw new UnsupportedOperationException("Read-only options");
    }

    @Override public int delete(Uri uri, String selection, String[] selectionArgs) {
        throw new UnsupportedOperationException("Read-only options");
    }

    @Override public int update(Uri uri, ContentValues values, String selection, String[] selectionArgs) {
        throw new UnsupportedOperationException("Read-only options");
    }

    private static void checkUri(Uri uri) {
        if (!MapOptions.URI.equals(uri)) throw new IllegalArgumentException("Unknown options URI");
    }
}
