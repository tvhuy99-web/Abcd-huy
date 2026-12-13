package com.cleverraven.cataclysmdda;

import java.io.File;
import java.io.IOException;
import java.util.Arrays;
import java.util.HashSet;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.Build;
import android.os.Environment;
import android.preference.PreferenceManager;
import android.util.Log;

/** One authoritative player root, independent of the APK install root. */
public final class GamePaths {
    private static final String TAG = "CDDA";
    private static final String MIGRATED_TO_PREFERENCE = "userDirMigratedTo";
    private static volatile boolean migrating;

    private GamePaths() { }

    public static File installRoot(Context context) {
        // Keep the fork's explicit storage-unavailable behavior. The native
        // SDL base path is external, so silently choosing internal is unsafe.
        return context.getExternalFilesDir(null);
    }

    public static String migratedPath(Context context) {
        return PreferenceManager.getDefaultSharedPreferences(context)
                .getString(MIGRATED_TO_PREFERENCE, "");
    }

    public static boolean isUserDirMigrated(Context context) {
        return !migratedPath(context).isEmpty();
    }

    public static boolean needsMigration(Context context) {
        return Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q && !isUserDirMigrated(context);
    }

    public static boolean isMigrating() {
        return migrating;
    }

    public static File userRoot(Context context) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) {
            return installRoot(context);
        }
        File old = installRoot(context);
        if (old == null) { return null; }
        File[] mediaDirs = context.getExternalMediaDirs();
        if (mediaDirs == null) { return null; }
        String installVolume = volumeOf(old);
        for (File media : mediaDirs) {
            if (media != null && installVolume.equals(volumeOf(media))
                    && Environment.MEDIA_MOUNTED.equals(Environment.getExternalStorageState(media))) {
                return new File(media, "files");
            }
        }
        // Do not copy a save onto an unrelated/removable volume.
        return null;
    }

    public static File activeUserRoot(Context context) {
        if (!isUserDirMigrated(context)) {
            return installRoot(context);
        }
        File root = userRoot(context);
        if (root == null || !root.getAbsolutePath().equals(migratedPath(context))
                || !root.isDirectory() || !root.canWrite()) {
            // Never recreate a missing migrated root or use the stale original.
            return null;
        }
        return root;
    }

    public static synchronized boolean migrateUserDir(Context context) {
        if (!needsMigration(context)) { return activeUserRoot(context) != null; }
        migrating = true;
        try {
            File old = installRoot(context);
            File target = userRoot(context);
            if (old == null || target == null) {
                throw new IOException("Player storage unavailable");
            }
            String[] bundled = context.getAssets().list("gfx");
            if (bundled == null) {
                throw new IOException("Cannot list bundled tilesets");
            }
            UserDataMigration.copy(old, target, new HashSet<>(Arrays.asList(bundled)));
            SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(context);
            if (!prefs.edit().putString(MIGRATED_TO_PREFERENCE, target.getAbsolutePath()).commit()) {
                // A failed synchronous commit may still change the in-memory
                // preference. Do not start from a non-durable migration state.
                prefs.edit().remove(MIGRATED_TO_PREFERENCE).commit();
                throw new IOException("Cannot persist migration state");
            }
            return true;
        } catch (IOException | RuntimeException e) {
            Log.e(TAG, "User directory migration failed; originals retained", e);
            return false;
        } finally {
            migrating = false;
        }
    }

    private static String volumeOf(File path) {
        String absolute = path.getAbsolutePath();
        int android = absolute.indexOf(File.separator + "Android" + File.separator);
        return android > 0 ? absolute.substring(0, android) : absolute;
    }
}
