package com.cleverraven.cataclysmdda;

import android.content.Context;
import android.content.Intent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;

import androidx.test.core.app.ActivityScenario;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.Test;
import org.junit.runner.RunWith;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

/** The game reader must never paint the removed Android control dashboard. */
@RunWith(AndroidJUnit4.class)
public final class ReaderOverlayRemovalTest {
    private static final class AttachedGameActivity extends CataclysmDDA {
        AttachedGameActivity(Context context) { attachBaseContext(context); }
    }

    private static boolean hasButton(View view) {
        if (view instanceof Button) { return true; }
        if (view instanceof ViewGroup) {
            ViewGroup group = (ViewGroup) view;
            for (int i = 0; i < group.getChildCount(); i++) {
                if (hasButton(group.getChildAt(i))) { return true; }
            }
        }
        return false;
    }

    @Test
    public void startupAndBackHaveNoReaderControlButtons() {
        Context context = InstrumentationRegistry.getInstrumentation().getTargetContext();
        Intent intent = new Intent(context, AccessibilitySettingsActivity.class)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        final GameReaderController[] controller = new GameReaderController[1];
        try (ActivityScenario<AccessibilitySettingsActivity> scenario = ActivityScenario.launch(intent)) {
            scenario.onActivity(activity -> {
                new ReaderPreferences(activity).saveTtsSettings(true, null, null,
                        ReaderPreferences.DEFAULT_SPEECH_LANGUAGE, false, 1.0f, 1.0f, 1.0f);
                LinearLayout parent = new LinearLayout(activity);
                activity.setContentView(parent);
                controller[0] = new GameReaderController(new AttachedGameActivity(activity), parent);
                controller[0].onResume();
                assertTrue("Transparent gesture layer is retained", parent.getChildCount() > 0);
                assertFalse("There is no reader dashboard or child menu", hasButton(parent));
                controller[0].onBackPressed();
                assertFalse("Back cannot reopen a deleted reader menu", hasButton(parent));
            });
        } finally {
            InstrumentationRegistry.getInstrumentation().runOnMainSync(() -> {
                if (controller[0] != null) { controller[0].close(); }
                new ReaderPreferences(context).disable();
            });
        }
    }

    private static String loadingStatus(GameReaderController reader) {
        try {
            java.lang.reflect.Field field = GameReaderController.class.getDeclaredField("lastLoadingStatus");
            field.setAccessible(true);
            return (String) field.get(reader);
        } catch (ReflectiveOperationException error) {
            throw new AssertionError(error);
        }
    }

    @Test
    public void onlyCurrentWindowCanDeliverOvermapSnapshotsAndAnnouncements() {
        Context context = InstrumentationRegistry.getInstrumentation().getTargetContext();
        Intent intent = new Intent(context, AccessibilitySettingsActivity.class)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        final String screen = "{\"session\":1,\"frame\":2,\"generation\":3,\"revision\":1,"
                + "\"category\":\"overmap\",\"focus\":\"overmap:cursor\","
                + "\"nodes\":[{\"id\":\"overmap:cursor\",\"label\":\"Cursor\"}]}";
        final GameReaderController[] reader = new GameReaderController[1];
        ReaderPreferences prefs = new ReaderPreferences(context);
        boolean original = prefs.isEnabled();
        // Exercise the actual main-looper bridge without needing a voice engine.
        prefs.setEnabled(false);
        try (ActivityScenario<AccessibilitySettingsActivity> scenario = ActivityScenario.launch(intent)) {
            scenario.onActivity(activity -> {
                LinearLayout parent = new LinearLayout(activity);
                activity.setContentView(parent);
                reader[0] = new GameReaderController(new AttachedGameActivity(activity), parent);
                reader[0].onResume();
                prefs.setEnabled(true);
                reader[0].onWindowFocusChanged(true);

                // All of these callbacks will run *after* focus has returned.
                reader[0].receive(screen);
                reader[0].announceGameMessage("A11Y_LOADING:before", 1);
                reader[0].onWindowFocusChanged(false);
                reader[0].receive(screen);
                reader[0].announceGameMessage("A11Y_LOADING:during", 1);
                reader[0].onWindowFocusChanged(true);
            });
            InstrumentationRegistry.getInstrumentation().waitForIdleSync();
            scenario.onActivity(activity -> {
                assertTrue(reader[0].gestureContext().endsWith(":waiting"));
                assertEquals("", loadingStatus(reader[0]));
                reader[0].onWindowFocusChanged(false);
                reader[0].receive(screen);
            });
            InstrumentationRegistry.getInstrumentation().waitForIdleSync();
            scenario.onActivity(activity -> {
                assertTrue(reader[0].gestureContext().endsWith(":waiting"));
                reader[0].onWindowFocusChanged(true);
                reader[0].receive(screen);
                reader[0].announceGameMessage("A11Y_LOADING:fresh", 1);
                reader[0].onWindowFocusChanged(true); // duplicate, not a new owner
            });
            InstrumentationRegistry.getInstrumentation().waitForIdleSync();
            scenario.onActivity(activity -> {
                assertTrue(reader[0].gestureContext().endsWith(":screen:1:2:3:overmap"));
                assertEquals("fresh", loadingStatus(reader[0]));
            });
        } finally {
            InstrumentationRegistry.getInstrumentation().runOnMainSync(() -> {
                if (reader[0] != null) { reader[0].close(); }
                prefs.setEnabled(original);
            });
        }
    }
}
