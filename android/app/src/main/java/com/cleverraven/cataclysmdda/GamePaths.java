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

    // Capture both the intended action and the exact paths at confirmation time.
    // Mount changes must not turn a relink into a copy or vice versa.
    static final class Recovery {
        final String previous;
        final File legacy;
        final File target;
        final boolean copyLegacy;

        private Recovery(String previous, File legacy, File target) {
            this.previous = previous;
            this.legacy = legacy;
            this.target = target;
            copyLegacy = !target.exists();
        }
    }

    static Recovery recoveryOption(Context context) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q || !isUserDirMigrated(context)) {
            return null;
        }
        File legacy = installRoot(context);
        File target = userRoot(context);
        if (legacy == null || target == null || activeUserRoot(context) != null) { return null; }
        if (target.exists() && (!target.isDirectory() || !target.canRead() || !target.canWrite())) {
            return null;
        }
        return new Recovery(migratedPath(context), legacy, target);
    }

    static synchronized boolean recoverUserDir(Context context, Recovery approved) {
        migrating = true;
        try {
            Recovery current = recoveryOption(context);
            if (current == null || !current.previous.equals(approved.previous)
                    || !current.target.equals(approved.target) || !current.legacy.equals(approved.legacy)
                    || current.copyLegacy != approved.copyLegacy) {
                throw new IOException("Storage changed since confirmation");
            }
            if (approved.copyLegacy) {
                String[] bundled = context.getAssets().list("gfx");
                if (bundled == null) { throw new IOException("Cannot list bundled tilesets"); }
                UserDataMigration.recoverMissing(approved.legacy, approved.target,
                        new HashSet<>(Arrays.asList(bundled)));
            } else {
                UserDataMigration.verifyPlayerData(approved.target);
            }
            if (!approved.target.equals(userRoot(context)) || !approved.target.canWrite()) {
                throw new IOException("Recovered storage unavailable");
            }
            String path = approved.target.getAbsolutePath();
            SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(context);
            if (!path.equals(approved.previous)
                    && !prefs.edit().putString(MIGRATED_TO_PREFERENCE, path).commit()) {
                // Never clear this key: doing so implicitly selects the old copy.
                prefs.edit().putString(MIGRATED_TO_PREFERENCE, approved.previous).commit();
                throw new IOException("Cannot persist recovered location");
            }
            return activeUserRoot(context) != null;
        } catch (IOException | RuntimeException e) {
            Log.e(TAG, "Player folder recovery failed; originals retained", e);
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
