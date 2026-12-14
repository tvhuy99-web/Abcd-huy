"""Storage migration must preserve the fork's backup and accessibility startup contracts."""

from pathlib import Path
import unittest
import xml.etree.ElementTree as ET


ROOT = Path(__file__).resolve().parents[2]
JAVA = ROOT / "android/app/src/main/java/com/cleverraven/cataclysmdda"


class AndroidUserDataMigration(unittest.TestCase):
    def test_old_restore_is_recovered_before_migration_and_engine_start(self):
        source = (JAVA / "SplashScreen.java").read_text("utf-8")
        start = source.split("private final class StartGameRunnable", 1)[1]
        self.assertLess(start.index("backupArchive.recoverInterruptedSwap()"),
                        start.index("backupArchive.restoreStagedImport()"))
        self.assertLess(start.index("backupArchive.restoreStagedImport()"),
                        start.index("GamePaths.needsMigration("))
        self.assertLess(start.index("GamePaths.needsMigration("),
                        start.index("ReaderGameSession.reserveGameStart()"))
        self.assertIn("ReaderGameSession.beginRestore()", start)
        self.assertIn("ReaderGameSession.endRestore()", start)

    def test_shared_root_and_no_fallback_after_migration(self):
        paths = (JAVA / "GamePaths.java").read_text("utf-8")
        active = paths.split("public static File activeUserRoot(", 1)[1].split(
            "public static synchronized boolean migrateUserDir(", 1)[0]
        self.assertIn("!isUserDirMigrated(context)", active)
        self.assertIn("return null;", active)
        self.assertIn("UserDataMigration.copy(old, target", paths)
        self.assertLess(paths.index("UserDataMigration.copy(old, target"),
                        paths.index("putString(MIGRATED_TO_PREFERENCE"))
        self.assertIn('new String[] { "--userdir", migratedPath }',
                      (JAVA / "CataclysmDDA.java").read_text("utf-8"))
        self.assertIn("backupRoot = GamePaths.activeUserRoot(this);",
                      (JAVA / "BackupRestoreActivity.java").read_text("utf-8"))
        self.assertIn("GamePaths.activeUserRoot(context)",
                      (JAVA / "CDDADocumentsProvider.java").read_text("utf-8"))

    def test_recovery_requires_confirmation_and_preserves_restore_guards(self):
        splash = (JAVA / "SplashScreen.java").read_text("utf-8")
        self.assertEqual(splash.count("showPlayerStorageUnavailable("), 3)
        recovery = splash.split("private void showPlayerStorageUnavailable(", 1)[1]
        self.assertIn("new Runnable[] { retry, recover, this::finish }", recovery)
        self.assertIn(".setNeutralButton(confirm,", recovery)
        self.assertLess(recovery.index("ReaderGameSession.beginRestore()"),
                        recovery.index("new MigrateUserDirTask(option)"))
        action = recovery.split("protected Boolean doInBackground(", 1)[1]
        self.assertLess(action.index("BACKUP_JOURNAL_FILE"),
                        action.index("GamePaths.recoverUserDir("))
        self.assertLess(action.index("GamePaths.recoverUserDir("),
                        action.index("ReaderGameSession.endRestore()"))
        paths = (JAVA / "GamePaths.java").read_text("utf-8")
        commit = paths.split("static synchronized boolean recoverUserDir(", 1)[1]
        self.assertIn("current.copyLegacy != approved.copyLegacy", commit)
        self.assertIn("putString(MIGRATED_TO_PREFERENCE, approved.previous)", commit)
        self.assertNotIn("remove(MIGRATED_TO_PREFERENCE)", commit)

    def test_recovery_resources_include_the_target_in_both_languages(self):
        for locale in ("values", "values-vi"):
            res = ROOT / "android/app/src/main/res" / locale / "strings.xml"
            strings = {s.get("name"): s.text for s in ET.parse(res).findall("string")}
            for key in ("relinkPlayerPrompt", "recoverLegacyPrompt"):
                self.assertEqual(strings[key].count("%1$s"), 1)
            for key in ("recoverPlayerTitle", "recoverLegacy", "relinkPlayer",
                        "recoverPlayerProgress", "recoverPlayerFailed", "retryPlayerStorage"):
                self.assertTrue(strings[key].strip())

    def test_accessible_migration_and_separate_install_assets(self):
        splash = (JAVA / "SplashScreen.java").read_text("utf-8")
        self.assertIn("showBootstrapMessage(R.string.migratingUserData", splash)
        self.assertIn("showBootstrapMessage(R.string.migrationFailedTitle", splash)
        self.assertIn("GamePaths.installRoot(SplashScreen.this)", splash)
        self.assertIn("File gameRoot = getExternalFilesDir(null);", splash)
        self.assertIn("GamePaths.activeUserRoot(this)", splash)
        self.assertIn("CataclysmDDA.nativeUserModDir()",
                      (JAVA / "ManualModsActivity.java").read_text("utf-8"))


if __name__ == "__main__":
    unittest.main()
