package com.cleverraven.cataclysmdda;

import java.io.DataInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.file.Files;
import java.util.Set;

/** Non-destructive user data copy; independent of Android for host fault tests. */
final class UserDataMigration {
    private static final String[] DIRECTORIES = {
        "config", "save", "mods", "sound", "font", "templates",
        "memorial", "achievements", "graveyard"
    };

    private UserDataMigration() { }

    // Recovery is opt-in, never an automatic fallback to a stale APK directory.
    // A mounted volume or an empty directory alone is not proof of player data.
    static void verifyPlayerData(File root) throws IOException {
        rejectLink(root);
        File config = new File(root, "config");
        File save = new File(root, "save");
        rejectLink(config);
        rejectLink(save);
        File options = new File(config, "options.json");
        rejectLink(options);
        if (options.isFile() && options.canRead() && options.length() > 0) { return; }
        if (save.isDirectory()) {
            for (File world : children(save)) {
                rejectLink(world);
                if (!world.isDirectory()) { continue; }
                for (File file : children(world)) {
                    rejectLink(file);
                    if ((file.getName().endsWith(".sav") || file.getName().equals("worldoptions.json"))
                            && file.isFile() && file.canRead() && file.length() > 0) {
                        return;
                    }
                }
            }
        }
        throw new IOException("No recognizable save or settings to recover");
    }

    static void recoverMissing(File legacy, File target, Set<String> bundledTilesets) throws IOException {
        rejectLink(target);
        if (target.exists()) { throw new IOException("Player folder already exists"); }
        verifyPlayerData(legacy);
        // The recorded preference might ALREADY point at target. Copying straight
        // into it would make an interrupted copy look live on the next launch.
        File stage = new File(target.getParentFile(), ".cdda-recovery");
        rejectLink(stage);
        if (stage.exists()) {
            // Resume only our own matching partial data, never mix snapshots.
            verifySubset(legacy, stage);
        }
        copy(legacy, stage, bundledTilesets);
        verifyPlayerData(stage);
        Files.move(stage.toPath(), target.toPath()); // sibling rename, no replacement
    }

    static void copy(File legacy, File destination, Set<String> bundledTilesets) throws IOException {
        rejectLink(legacy);
        rejectLink(destination);
        legacy = legacy.getCanonicalFile();
        destination = destination.getCanonicalFile();
        if (!legacy.isDirectory() || legacy.equals(destination)
                || legacy.getPath().startsWith(destination.getPath() + File.separator)
                || destination.getPath().startsWith(legacy.getPath() + File.separator)) {
            throw new IOException("Invalid migration roots");
        }
        ensureDirectory(destination);
        // A retry may contain copies from an interrupted attempt, but never
        // combine two different versions of a world or configuration tree.
        for (String name : new String[] { "save", "config" }) {
            File source = new File(legacy, name);
            File target = new File(destination, name);
            if (source.exists() && target.exists()) {
                verifySubset(source, target);
            }
        }
        File temporaryRoot = destination.getParentFile();
        for (String name : DIRECTORIES) {
            File source = new File(legacy, name);
            rejectLink(source);
            if (source.exists()) {
                if (!source.isDirectory()) {
                    throw new IOException("Expected directory: " + source);
                }
                copyTree(source, new File(destination, name), temporaryRoot);
            }
        }
        File oldGfx = new File(legacy, "gfx");
        rejectLink(oldGfx);
        if (oldGfx.exists()) {
            for (File child : children(oldGfx)) {
                if (!bundledTilesets.contains(child.getName())) {
                    File newGfx = new File(destination, "gfx");
                    ensureDirectory(newGfx);
                    copyTree(child, new File(newGfx, child.getName()), temporaryRoot);
                }
            }
        }
    }

    private static void rejectLink(File file) throws IOException {
        if (Files.isSymbolicLink(file.toPath())) {
            throw new IOException("Refusing symbolic link: " + file);
        }
    }

    private static File[] children(File directory) throws IOException {
        File[] files = directory.listFiles();
        if (files == null) {
            throw new IOException("Cannot list " + directory);
        }
        return files;
    }

    private static void ensureDirectory(File directory) throws IOException {
        rejectLink(directory);
        if (!directory.isDirectory() && !directory.mkdirs() && !directory.isDirectory()) {
            throw new IOException("Cannot create directory: " + directory);
        }
    }

    private static void verifySubset(File source, File target) throws IOException {
        rejectLink(source);
        rejectLink(target);
        if (source.isDirectory() && target.isDirectory()) {
            for (File child : children(target)) {
                verifySubset(new File(source, child.getName()), child);
            }
        } else if (!source.isFile() || !target.isFile() || !identical(source, target)) {
            throw new IOException("Conflicting user data: " + target);
        }
    }

    private static void copyTree(File source, File target, File temporaryRoot) throws IOException {
        rejectLink(source);
        rejectLink(target);
        if (source.isDirectory()) {
            ensureDirectory(target);
            for (File child : children(source)) {
                copyTree(child, new File(target, child.getName()), temporaryRoot);
            }
        } else if (!source.isFile()) {
            throw new IOException("Cannot read file: " + source);
        } else if (target.exists()) {
            if (!target.isFile() || !identical(source, target)) {
                throw new IOException("Conflicting user data: " + target);
            }
        } else {
            copyFile(source, target, temporaryRoot);
        }
    }

    private static boolean identical(File first, File second) throws IOException {
        long remaining = first.length();
        if (remaining != second.length()) { return false; }
        byte[] a = new byte[64 * 1024];
        byte[] b = new byte[a.length];
        try (DataInputStream inA = new DataInputStream(new FileInputStream(first));
             DataInputStream inB = new DataInputStream(new FileInputStream(second))) {
            while (remaining > 0) {
                int count = (int) Math.min(a.length, remaining);
                inA.readFully(a, 0, count);
                inB.readFully(b, 0, count);
                for (int i = 0; i < count; i++) {
                    if (a[i] != b[i]) { return false; }
                }
                remaining -= count;
            }
            return inA.read() == -1 && inB.read() == -1;
        }
    }

    private static void copyFile(File source, File target, File temporaryRoot) throws IOException {
        ensureDirectory(target.getParentFile());
        // Stage outside files/ so an interrupted copy never becomes a save
        // entry and never conflicts with a later verification of that tree.
        File temporary = File.createTempFile(".cdda-migrate-", ".tmp", temporaryRoot);
        try {
            try (FileInputStream in = new FileInputStream(source);
                 FileOutputStream out = new FileOutputStream(temporary)) {
                byte[] buffer = new byte[64 * 1024];
                int count;
                while ((count = in.read(buffer)) != -1) {
                    out.write(buffer, 0, count);
                }
                out.getFD().sync();
            }
            if (!identical(source, temporary)) {
                throw new IOException("Copy verification failed: " + source);
            }
            temporary.setLastModified(source.lastModified());
            // No REPLACE_EXISTING: a destination created during migration
            // is a conflict, not permission to replace somebody's save.
            Files.move(temporary.toPath(), target.toPath());
        } finally {
            if (temporary.exists()) {
                temporary.delete();
            }
        }
    }
}
