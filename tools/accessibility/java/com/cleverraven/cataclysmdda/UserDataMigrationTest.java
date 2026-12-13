package com.cleverraven.cataclysmdda;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Comparator;
import java.util.Collections;
import java.util.stream.Stream;

/** Execute the production migration copier on real temporary directories. */
public final class UserDataMigrationTest {
    private static int checks;

    private static void check(boolean value, String message) {
        checks++;
        if (!value) { throw new AssertionError(message); }
    }

    private static void put(Path path, String value) throws IOException {
        Files.createDirectories(path.getParent());
        Files.writeString(path, value);
    }

    private static void copy(Path old, Path target) throws IOException {
        UserDataMigration.copy(old.toFile(), target.toFile(), Collections.singleton("bundled"));
    }

    private static void expectConflict(Path old, Path target) throws IOException {
        try {
            copy(old, target);
            throw new AssertionError("Expected migration failure");
        } catch (IOException expected) {
            checks++;
        }
    }

    public static void main(String[] args) throws Exception {
        Path base = Files.createTempDirectory("cdda-migration-");
        try {
            Path old = base.resolve("legacy");
            Path target = base.resolve("media/files");
            put(old.resolve("save/world/hero.sav"), "original save");
            put(old.resolve("save/world/map"), "original map");
            put(old.resolve("config/options.json"), "voice config");
            put(old.resolve("config/user-default-mods.json"), "defaults");
            put(old.resolve("mods/manual/custom/modinfo.json"), "custom mod");
            put(old.resolve("sound/custom/soundpack.txt"), "custom sound");
            put(old.resolve("font/custom.ttf"), "font");
            put(old.resolve("templates/character.template"), "template");
            put(old.resolve("memorial/log"), "memorial");
            put(old.resolve("achievements/progress"), "achievements");
            put(old.resolve("graveyard/tomb"), "graveyard");
            put(old.resolve("gfx/bundled/tileset.txt"), "bundled");
            put(old.resolve("gfx/custom/tileset.txt"), "custom");
            put(old.resolve("data/sound/optional/pack"), "install-only");
            // Interrupted attempt already finished one of the files.
            put(target.resolve("save/world/hero.sav"), "original save");
            copy(old, target);
            for (String name : new String[] { "save/world/hero.sav", "save/world/map",
                    "config/options.json", "config/user-default-mods.json",
                    "mods/manual/custom/modinfo.json", "sound/custom/soundpack.txt",
                    "font/custom.ttf", "templates/character.template", "memorial/log",
                    "achievements/progress", "graveyard/tomb", "gfx/custom/tileset.txt" }) {
                check(Files.readString(target.resolve(name)).equals(Files.readString(old.resolve(name))),
                        "copied without removing original " + name);
            }
            check(!Files.exists(target.resolve("gfx/bundled")), "bundled gfx remains installed");
            check(!Files.exists(target.resolve("data")), "APK and optional install data remain installed");
            copy(old, target);
            check(Files.readString(target.resolve("save/world/map")).equals("original map"),
                    "retry is idempotent");
            put(target.resolve("save/world/hero.sav"), "newer save");
            expectConflict(old, target);
            check(Files.readString(old.resolve("save/world/hero.sav")).equals("original save"),
                    "original save unchanged on conflict");
            check(Files.readString(target.resolve("save/world/hero.sav")).equals("newer save"),
                    "destination not overwritten");
            put(target.resolve("save/world/hero.sav"), "original save");
            put(target.resolve("save/world/extra"), "another snapshot");
            expectConflict(old, target);
            check(Files.exists(target.resolve("save/world/extra")), "no mixed world snapshot");
            Files.delete(target.resolve("save/world/extra"));
            put(target.resolve("mods/manual/custom/modinfo.json"), "different mod");
            expectConflict(old, target);
            check(Files.readString(target.resolve("mods/manual/custom/modinfo.json")).equals("different mod"),
                    "existing mod unchanged");
            expectConflict(old, old.resolve("nested"));
            Path other = base.resolve("outside");
            put(other.resolve("keep"), "outside");
            Files.createSymbolicLink(old.resolve("mods/link"), other);
            put(target.resolve("mods/manual/custom/modinfo.json"), "custom mod");
            expectConflict(old, target);
            check(Files.readString(other.resolve("keep")).equals("outside"), "no symlink traversal");
            Files.delete(old.resolve("mods/link"));
            Path redirected = base.resolve("redirected/files");
            Files.createDirectories(redirected);
            Files.createSymbolicLink(redirected.resolve("gfx"), other);
            expectConflict(old, redirected);
            check(!Files.exists(other.resolve("custom")), "no traversal of destination gfx link");
            System.out.println("User data migration: " + checks + " checks passed");
        } finally {
            try (Stream<Path> paths = Files.walk(base)) {
                for (Path path : (Iterable<Path>) paths.sorted(Comparator.reverseOrder())::iterator) {
                    Files.deleteIfExists(path);
                }
            }
        }
    }
}
