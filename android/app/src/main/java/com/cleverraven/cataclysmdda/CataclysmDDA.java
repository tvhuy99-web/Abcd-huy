package com.cleverraven.cataclysmdda;

import org.libsdl.app.SDLActivity;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.ActivityInfo;
import android.content.res.Configuration;
import android.graphics.Insets;
import android.graphics.Rect;
import android.os.Build;
import android.os.Bundle;
import android.os.Vibrator;
import android.preference.PreferenceManager;
import android.util.Log;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.ViewTreeObserver;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.Toast;

public class CataclysmDDA extends SDLActivity {
    private static final String TAG = "CDDA";
    public static final String PREF_SYSTEM_UI_MODE = "Android system UI mode";
    public static final String PREF_FORCE_FULLSCREEN = "Force fullscreen";
    public static final String SYSTEM_UI_MODE_SYSTEM_BARS = "system_bars";
    public static final String SYSTEM_UI_MODE_FULLSCREEN = "fullscreen";
    public static final String SYSTEM_UI_MODE_EDGE_TO_EDGE = "edge_to_edge";
    public static final String PREF_SCREEN_ORIENTATION = "Android screen orientation";
    public static final String SCREEN_ORIENTATION_LANDSCAPE = "landscape";
    public static final String SCREEN_ORIENTATION_PORTRAIT = "portrait";
    public static final String SCREEN_ORIENTATION_AUTO = "auto";

    // startActivityForResult code for the TTS settings screen.
    // The result is read back so a save can be announced on return.
    private static final int REQUEST_TTS_SETTINGS = 9101;
    private boolean pendingTtsSavedAnnouncement;

    private NativeUI nativeUI = new NativeUI(CataclysmDDA.this);
    private volatile GameReaderController readerController;
    // Remains active at Activity level when the internal reader surface is hidden.
    private ReaderThreeFingerDoubleTap readerToggleGesture;
    private int lastImeLeft = -1;
    private int lastImeTop = -1;
    private int lastImeRight = -1;
    private int lastImeBottom = -1;
    private boolean lastImeVisible = false;

    // libmain.so must load first so cata_allocator binds before SDL's malloc.
    // SDL3 dlsym's SDL_main from getMainSharedObject(), which we point at libmain.so.
    @Override
    protected String[] getLibraries() {
        return new String[] {
            "main",
            "SDL3",
            "SDL3_image",
            "SDL3_mixer",
            "SDL3_ttf",
        };
    }

    @Override
    protected String getMainSharedObject() {
        return getApplicationInfo().nativeLibraryDir + "/libmain.so";
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        SessionDebugLog.start(this);
        SessionDebugLog.event("LIFECYCLE", "game_activity_onCreate");
        super.onCreate(savedInstanceState);
        readerToggleGesture = new ReaderThreeFingerDoubleTap(this);
        if (mLayout != null) {
            mLayout.setVisibility(View.INVISIBLE);
        }
        applyStoredScreenOrientation(this);
        setImeInsetListener();
        applySystemUiMode();
        if (mLayout != null) {
            readerController = new GameReaderController(this, mLayout);
        }
    }

    @Override
    protected void onResume() {
        SessionDebugLog.event("LIFECYCLE", "game_activity_onResume");
        super.onResume();
        applyStoredScreenOrientation(this);
        applySystemUiMode();
        GameReaderController reader = readerController;
        if (reader != null) { reader.onResume(); }
    }

    @Override
    protected void onPause() {
        SessionDebugLog.event("LIFECYCLE", "game_activity_onPause");
        GameReaderController reader = readerController;
        if (readerToggleGesture != null) { readerToggleGesture.reset(); }
        if (reader != null) { reader.onPause(); }
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        SessionDebugLog.event("LIFECYCLE", "game_activity_onDestroy finishing="
                + isFinishing() + " changingConfig=" + isChangingConfigurations());
        if (isFinishing() && !isChangingConfigurations()) {
            SessionDebugLog.finishNormally();
        }
        GameReaderController reader = readerController;
        readerController = null;
        if (reader != null) { reader.close(); }
        super.onDestroy();
    }

    @Override
    public boolean dispatchTouchEvent(MotionEvent event) {
        // GnollHack uses the Activity root to prevent parent interception
        // when another finger joins a gesture. Our transparent reader surface
        // receives the pointer sequence after this Activity-level guard.
        GameReaderController reader = readerController;
        if (event != null && reader != null && readerToggleGesture != null
                && reader.canToggleReaderOutsideWorld()) {
            int result = readerToggleGesture.observe(event);
            if (result == ReaderThreeFingerDoubleTap.CAPTURE) {
                // SDL/the reader may have seen the first pointer. Cancel that
                // sequence before owning the three-finger gesture ourselves.
                MotionEvent cancel = MotionEvent.obtain(event);
                cancel.setAction(MotionEvent.ACTION_CANCEL);
                super.dispatchTouchEvent(cancel);
                cancel.recycle();
                return true;
            }
            if (result == ReaderThreeFingerDoubleTap.TOGGLE) {
                reader.toggleReaderOutsideWorld();
                return true;
            }
            if (result == ReaderThreeFingerDoubleTap.CONSUME) { return true; }
        } else if (readerToggleGesture != null) {
            readerToggleGesture.reset();
        }
        if (event != null && reader != null && reader.isEnabled()
                && !reader.usesTouchExploration() && getWindow() != null) {
            int action = event.getActionMasked();
            View decor = getWindow().getDecorView();
            if (decor instanceof ViewGroup) {
                if (action == MotionEvent.ACTION_POINTER_DOWN
                        && event.getPointerCount() >= 2) {
                    ((ViewGroup) decor).requestDisallowInterceptTouchEvent(true);
                } else if (action == MotionEvent.ACTION_UP
                        || action == MotionEvent.ACTION_CANCEL) {
                    ((ViewGroup) decor).requestDisallowInterceptTouchEvent(false);
                }
            }
        }
        return super.dispatchTouchEvent(event);
    }

    @Override
    public void onBackPressed() {
        GameReaderController reader = readerController;
        if (reader != null && reader.isEnabled()) { reader.onBackPressed(); }
        else { super.onBackPressed(); }
    }

    // Called on the SDL game thread. Presentation is posted to the main looper.
    public void onAccessibilitySnapshot(String json) {
        SessionDebugLog.event("SNAPSHOT", "bytes=" + json.length());
        GameReaderController reader = readerController;
        if (reader != null) { reader.receive(json); }
    }

    // Called from the SDL game thread. The controller moves presentation to
    // the main looper and drops messages without a live reader context.
    public void onAccessibilityAnnouncement(String text, int priority) {
        SessionDebugLog.event("GAME_SPEECH", "priority=" + priority + " text=" + text);
        GameReaderController reader = readerController;
        if (reader != null) { reader.announceGameMessage(text, priority); }
    }

    // Called from the SDL game thread with one internal cue literal
    // (R21.2). The controller checks the lifecycle and the user's cue
    // opt-in before anything plays.
    public void onAccessibilityCue(String name) {
        GameReaderController reader = readerController;
        if (reader != null) { reader.onGameCue(name); }
    }

    /** Visible nearest targets on eight rays, split into creatures and items. */
    public void onAccessibilityDirectionalSonar(int[] creatures, int[] items) {
        GameReaderController reader = readerController;
        if (reader != null) { reader.onDirectionalSonarTargets(creatures, items); }
    }

    /**
     * SDL debug messages have no semantic game nodes. They need an emergency
     * reader panel even if the game menu never finished initializing.
     */
    public void onAccessibilityDebugPrompt(String report) {
        SessionDebugLog.event("NATIVE_ERROR", report);
        runOnUiThread(() -> {
            GameReaderController reader = readerController;
            if (reader != null && !isFinishing() && !isDestroyed()) {
                reader.showDebugPrompt(report);
            }
        });
    }

    public void onAccessibilityDebugPromptDismissed() {
        runOnUiThread(() -> {
            GameReaderController reader = readerController;
            if (reader != null) { reader.dismissDebugPrompt(); }
        });
    }

    static native void nativeDebugPromptResponse(int action);

    /** Native engine diagnostic events do not depend on TTS being enabled. */
    public void onAccessibilityNativeDiagnostic(String category, String detail) {
        // The manual log switch is the sole authority. Native never changes
        // it in response to latency thresholds or gameplay conditions.
        SessionDebugLog.event(category, detail);
    }

    /** SDL's confirmed normal quit clears the active journal synchronously. */
    public void onAccessibilityNormalExit() {
        SessionDebugLog.finishNormally();
    }

    /** The tenth entry in the native main menu. */
    public void onAccessibilityOpenDebugLog() {
        SessionDebugLog.event("MENU", "debug_log_open_requested");
        runOnUiThread(() -> {
            if (!isFinishing() && !isDestroyed()) {
                startActivity(new Intent(this, DebugLogActivity.class));
            }
        });
    }

    /** Open the Android voice configuration requested from the game menu. */
    public void onAccessibilityOpenTtsSettings() {
        runOnUiThread(() -> {
            if (!isFinishing() && !isDestroyed()) {
                startActivityForResult(new Intent(this, TtsSettingsActivity.class),
                        REQUEST_TTS_SETTINGS);
            }
        });
    }

    // A successful save must reload the live speech engine, but only after
    // the game regains window focus. Otherwise an immediate announcement
    // could be dropped while the settings Activity is still in front.
    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == REQUEST_TTS_SETTINGS && resultCode == RESULT_OK) {
            pendingTtsSavedAnnouncement = true;
        }
    }

    /** Open the two added entries in the original native game Settings list. */
    public void onAccessibilityOpenAccessibilitySettings() {
        runOnUiThread(() -> {
            if (!isFinishing() && !isDestroyed()) {
                startActivity(new Intent(this, AccessibilitySettingsActivity.class));
            }
        });
    }

    /** Android SAF handles mod ZIP files without touching live game objects. */
    public void onAccessibilityManualModAction(String action, String modId) {
        if (!"import".equals(action) && !"export".equals(action)
                && !"delete".equals(action)) { return; }
        runOnUiThread(() -> {
            if (isFinishing() || isDestroyed()) { return; }
            Intent intent = new Intent(this, ManualModsActivity.class);
            intent.putExtra(ManualModsActivity.EXTRA_ACTION, action);
            intent.putExtra(ManualModsActivity.EXTRA_MOD_ID, modId);
            startActivity(intent);
        });
    }

    public void onAccessibilityOpenBackupRestore() {
        runOnUiThread(() -> {
            if (!isFinishing() && !isDestroyed()) {
                startActivity(new Intent(this, BackupRestoreActivity.class));
            }
        });
    }

    /** Launch the separate native game-audio controls from Settings. */
    public void onAccessibilityOpenSoundSettings(int music, int effects,
                                                  boolean enabled, String selected) {
        runOnUiThread(() -> {
            if (isFinishing() || isDestroyed()) { return; }
            Intent intent = new Intent(this, SoundSettingsActivity.class);
            intent.putExtra("native_music_volume", music);
            intent.putExtra("native_effects_volume", effects);
            intent.putExtra("native_sound_enabled", enabled);
            intent.putExtra("native_selected_soundpack", selected);
            startActivity(intent);
        });
    }

    // Java never edits native options on this thread. C++ drains a queue.
    static native void nativeQueueSoundSettings(int music, int effects, boolean enabled);
    static native void nativeQueueSoundpackSelection(String id);
    static native String nativeTakeSoundpackSelectionResult();
    static native String nativeUserSoundDir();
    static native String nativeDataSoundDir();
    static native String nativeUserModDir();
    static native void nativeQueueManualModsChanged();

    static native void nativeConfigureReader(boolean enabled, boolean suspended);
    static native void nativeConfigureReaderPerformance(boolean spokenOnlyWorld,
                                                        boolean performanceProfile);
    static native void nativeConfigureDirectionalSonar(boolean enabled);
    static native void nativeConfigureAutomaticRadar(int categoryMask);
    static native boolean nativeWorldStepReady();
    static native int nativeCancelPendingWorldSteps();
    static native int nativeTravelState();
    static native boolean nativeTravelControl(int action);
    static native boolean nativeReaderIntent(long session, long frame, long generation,
            long revision, long request, String node, String action, String value);

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (!hasFocus && readerToggleGesture != null) { readerToggleGesture.reset(); }
        GameReaderController reader = readerController;
        if (reader != null) { reader.onWindowFocusChanged(hasFocus); }
        if (hasFocus) {
            applySystemUiMode();
            if (pendingTtsSavedAnnouncement) {
                pendingTtsSavedAnnouncement = false;
                if (reader != null) {
                    reader.applySavedTtsSettings();
                    if (reader.usesTouchExploration()) {
                        if (reader.isEnabled()) {
                            // TalkBack can announce immediately; the internal
                            // TTS reader waits for its new engine's READY state.
                            reader.announceGameMessage(
                                    getString(R.string.a11yReaderEnabledNotice),
                                    ReaderSpeechQueue.INFORMATION);
                        } else if (getWindow() != null
                                && getWindow().getDecorView() != null) {
                            getWindow().getDecorView().announceForAccessibility(
                                    getString(R.string.a11yReaderDisabledNotice));
                        }
                    }
                }
            }
        }
    }

    private String normalizeSystemUiMode(String mode) {
        if (SYSTEM_UI_MODE_FULLSCREEN.equals(mode) || SYSTEM_UI_MODE_EDGE_TO_EDGE.equals(mode)) {
            return mode;
        }
        return SYSTEM_UI_MODE_SYSTEM_BARS;
    }

    private String getStoredSystemUiMode() {
        SharedPreferences preferences = PreferenceManager.getDefaultSharedPreferences(getApplicationContext());
        String mode;
        if (preferences.contains(PREF_SYSTEM_UI_MODE)) {
            mode = normalizeSystemUiMode(preferences.getString(PREF_SYSTEM_UI_MODE, SYSTEM_UI_MODE_SYSTEM_BARS));
        } else {
            mode = preferences.getBoolean(PREF_FORCE_FULLSCREEN, false)
                ? SYSTEM_UI_MODE_EDGE_TO_EDGE
                : SYSTEM_UI_MODE_SYSTEM_BARS;
        }
        preferences.edit().putString(PREF_SYSTEM_UI_MODE, mode).apply();
        return mode;
    }

    private void applySystemUiMode() {
        applySystemUiMode(getStoredSystemUiMode());
    }

    private void applySystemUiMode(String rawMode) {
        String mode = normalizeSystemUiMode(rawMode);
        boolean hideSystemBars = !SYSTEM_UI_MODE_SYSTEM_BARS.equals(mode);
        boolean edgeToEdge = SYSTEM_UI_MODE_EDGE_TO_EDGE.equals(mode);

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            getWindow().setDecorFitsSystemWindows(!edgeToEdge);
            WindowInsetsController controller = getWindow().getInsetsController();
            if (controller != null) {
                if (hideSystemBars) {
                    controller.hide(WindowInsets.Type.systemBars());
                    controller.setSystemBarsBehavior(
                        WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                } else {
                    controller.show(WindowInsets.Type.systemBars());
                }
            }
        } else {
            View decor = getWindow().getDecorView();
            if (hideSystemBars) {
                decor.setSystemUiVisibility(
                    View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                    | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_FULLSCREEN);
            } else {
                decor.setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
            }
        }

        if (hideSystemBars) {
            getWindow().clearFlags(WindowManager.LayoutParams.FLAG_FORCE_NOT_FULLSCREEN);
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
        } else {
            getWindow().clearFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_FORCE_NOT_FULLSCREEN);
        }
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    }

    private void setImeInsetListener() {
        final View decor = getWindow().getDecorView();
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            decor.setOnApplyWindowInsetsListener(new View.OnApplyWindowInsetsListener() {
                @Override
                public WindowInsets onApplyWindowInsets(View view, WindowInsets insets) {
                    reportOuterSize();
                    reportSafeArea(insets);
                    boolean imeVisible = insets.isVisible(WindowInsets.Type.ime());
                    Insets imeInsets = insets.getInsets(WindowInsets.Type.ime());
                    int[] surfaceOrigin = new int[2];
                    if (mSurface != null) {
                        mSurface.getLocationInWindow(surfaceOrigin);
                    }
                    notifyImeInsetsChanged(
                        imeInsets.left,
                        imeInsets.top,
                        Math.max(0, view.getWidth() - imeInsets.right),
                        Math.max(0, view.getHeight() - imeInsets.bottom),
                        surfaceOrigin,
                        imeVisible);
                    return insets;
                }
            });
            decor.requestApplyInsets();
            if (mSurface != null) {
                mSurface.addOnLayoutChangeListener(new View.OnLayoutChangeListener() {
                    @Override
                    public void onLayoutChange(View v, int left, int top, int right, int bottom,
                                               int oldLeft, int oldTop, int oldRight, int oldBottom) {
                        reportOuterSize();
                        WindowInsets insets = decor.getRootWindowInsets();
                        if (insets != null) {
                            reportSafeArea(insets);
                        }
                    }
                });
            }
        } else {
            decor.getViewTreeObserver().addOnGlobalLayoutListener(new ViewTreeObserver.OnGlobalLayoutListener() {
                @Override
                public void onGlobalLayout() {
                    reportOuterSize();
                    Rect visibleFrame = new Rect();
                    decor.getWindowVisibleDisplayFrame(visibleFrame);
                    int rootHeight = decor.getRootView().getHeight();
                    boolean imeVisible = rootHeight - visibleFrame.bottom > rootHeight / 5;
                    // visible frame is in screen coordinates
                    int[] surfaceOrigin = new int[2];
                    if (mSurface != null) {
                        mSurface.getLocationOnScreen(surfaceOrigin);
                    }
                    notifyImeInsetsChanged(
                        visibleFrame.left,
                        visibleFrame.top,
                        visibleFrame.right,
                        visibleFrame.bottom,
                        surfaceOrigin,
                        imeVisible);
                }
            });
        }
    }

    private void notifyImeInsetsChanged(int frameLeft, int frameTop, int frameRight, int frameBottom,
                                        int[] surfaceOrigin, boolean visible) {
        int[] scaled = scaleToSurface(frameLeft, frameTop, frameRight, frameBottom, surfaceOrigin);
        if (scaled == null) {
            return;
        }
        int left = scaled[0];
        int top = scaled[1];
        int right = scaled[2];
        int bottom = scaled[3];
        if (lastImeLeft == left && lastImeTop == top && lastImeRight == right &&
                lastImeBottom == bottom && lastImeVisible == visible) {
            return;
        }
        lastImeLeft = left;
        lastImeTop = top;
        lastImeRight = right;
        lastImeBottom = bottom;
        lastImeVisible = visible;
        try {
            onNativeImeInsetsChanged(left, top, right, bottom, visible);
        } catch(UnsatisfiedLinkError e) {
            // The Activity can receive early inset callbacks before native startup.
        }
    }

    private static native void onNativeImeInsetsChanged(
        int left, int top, int right, int bottom, boolean visible);

    private static native void onNativeSafeAreaChanged(int left, int top, int right, int bottom);

    private static native void onNativeOuterSizeChanged(int width, int height);

    private int lastOuterWidth = -1;
    private int lastOuterHeight = -1;

    // whole-window size in pixels, system bars included. text size is picked from
    // it, so bars that inset the surface in one orientation only don't change it on
    // rotation
    private void reportOuterSize() {
        int width;
        int height;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            Rect bounds = getWindowManager().getCurrentWindowMetrics().getBounds();
            width = bounds.width();
            height = bounds.height();
        } else {
            View decor = getWindow().getDecorView();
            width = decor.getWidth();
            height = decor.getHeight();
        }
        // zero while the window is still being laid out
        if (width <= 0 || height <= 0 || (width == lastOuterWidth && height == lastOuterHeight)) {
            return;
        }
        try {
            onNativeOuterSizeChanged(width, height);
        } catch(UnsatisfiedLinkError e) {
            // early layout callbacks can arrive before native startup; resend later
            return;
        }
        lastOuterWidth = width;
        lastOuterHeight = height;
    }

    // ten-thousandths of the surface size; native reader uses the same scale
    private static final int SAFE_AREA_SCALE = 10000;
    private int lastSafeLeft = -1;
    private int lastSafeTop = -1;
    private int lastSafeRight = -1;
    private int lastSafeBottom = -1;
    // null until the first report; Insets needs API 29, so no Insets.NONE here
    private Insets lastNavigationInsets = null;

    // in surface units, so native code needs no Java pixel sizes or origins
    private int[] scaleToSurface(int left, int top, int right, int bottom, int[] surfaceOrigin) {
        if (mSurface == null) {
            return null;
        }
        int surfaceWidth = mSurface.getWidth();
        int surfaceHeight = mSurface.getHeight();
        if (surfaceWidth <= 0 || surfaceHeight <= 0) {
            return null;
        }
        left = Math.max(0, left - surfaceOrigin[0]);
        top = Math.max(0, top - surfaceOrigin[1]);
        right = Math.min(surfaceWidth, right - surfaceOrigin[0]);
        bottom = Math.min(surfaceHeight, bottom - surfaceOrigin[1]);
        if (right < left || bottom < top) {
            return null;
        }
        return new int[] {
            (int)((long)left * SAFE_AREA_SCALE / surfaceWidth),
            (int)((long)top * SAFE_AREA_SCALE / surfaceHeight),
            (int)((long)right * SAFE_AREA_SCALE / surfaceWidth),
            (int)((long)bottom * SAFE_AREA_SCALE / surfaceHeight)
        };
    }

    // report the part of the SDL surface clear of the camera cutout and visible
    // system bars. gesture strips catch edge swipes, not taps, so the game may draw
    // under them
    private void reportSafeArea(WindowInsets insets) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R || mSurface == null) {
            return;
        }
        View decor = getWindow().getDecorView();
        // navigation bar can appear only while the keyboard is up; keep its
        // no-keyboard layout so opening the keyboard doesn't move the view
        Insets navigation;
        if (insets.isVisible(WindowInsets.Type.ime())) {
            navigation = lastNavigationInsets != null ? lastNavigationInsets : Insets.NONE;
        } else {
            navigation = insets.getInsets(WindowInsets.Type.navigationBars());
            lastNavigationInsets = navigation;
        }
        Insets safe = Insets.max(navigation, insets.getInsets(
            WindowInsets.Type.statusBars() | WindowInsets.Type.captionBar() |
            WindowInsets.Type.displayCutout()));
        int[] origin = new int[2];
        mSurface.getLocationInWindow(origin);
        int[] scaled = scaleToSurface(safe.left, safe.top, decor.getWidth() - safe.right,
                                      decor.getHeight() - safe.bottom, origin);
        if (scaled == null) {
            return;
        }
        int scaledLeft = scaled[0];
        int scaledTop = scaled[1];
        int scaledRight = scaled[2];
        int scaledBottom = scaled[3];
        if (scaledLeft == lastSafeLeft && scaledTop == lastSafeTop &&
                scaledRight == lastSafeRight && scaledBottom == lastSafeBottom) {
            return;
        }
        try {
            onNativeSafeAreaChanged(scaledLeft, scaledTop, scaledRight, scaledBottom);
        } catch(UnsatisfiedLinkError e) {
            // early inset callbacks can arrive before native startup; resend later
            return;
        }
        lastSafeLeft = scaledLeft;
        lastSafeTop = scaledTop;
        lastSafeRight = scaledRight;
        lastSafeBottom = scaledBottom;
    }

    static int requestedOrientationFor(String mode) {
        if (SCREEN_ORIENTATION_PORTRAIT.equals(mode)) {
            return ActivityInfo.SCREEN_ORIENTATION_USER_PORTRAIT;
        }
        if (SCREEN_ORIENTATION_AUTO.equals(mode)) {
            return ActivityInfo.SCREEN_ORIENTATION_FULL_USER;
        }
        return ActivityInfo.SCREEN_ORIENTATION_USER_LANDSCAPE;
    }

    static void applyStoredScreenOrientation(Activity activity) {
        String mode = PreferenceManager.getDefaultSharedPreferences(activity.getApplicationContext())
            .getString(PREF_SCREEN_ORIENTATION, SCREEN_ORIENTATION_LANDSCAPE);
        activity.setRequestedOrientation(requestedOrientationFor(mode));
    }

    // SDL asks for orientation from its hint and window shape; the game option
    // decides instead
    @Override
    public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        applyStoredScreenOrientation(this);
    }

    public void setScreenOrientation(final String mode) {
        PreferenceManager.getDefaultSharedPreferences(getApplicationContext())
            .edit()
            .putString(PREF_SCREEN_ORIENTATION, mode)
            .apply();
        try {
            runOnUiThread(new Runnable() {
                public void run() {
                    setRequestedOrientation(requestedOrientationFor(mode));
                }
            });
        } catch(Exception e) {
            System.err.println(e.getMessage());
        }
    }

    public void setSystemUiMode(final String mode) {
        final String normalizedMode = normalizeSystemUiMode(mode);
        PreferenceManager.getDefaultSharedPreferences(getApplicationContext())
            .edit()
            .putString(PREF_SYSTEM_UI_MODE, normalizedMode)
            .apply();
        try {
            runOnUiThread(new Runnable() {
                public void run() {
                    applySystemUiMode(normalizedMode);
                }
            });
        } catch(Exception e) {
            System.err.println(e.getMessage());
        }
    }

    public void vibrate(int duration) {
        try {
            Vibrator v = (Vibrator)getSystemService(Context.VIBRATOR_SERVICE);
            v.vibrate(duration);
        } catch(Exception e) {
            System.err.println(e.getMessage());
        }
    }

    public void toast(final String message) {
        try {
            runOnUiThread(new Runnable() {
                public void run() {
                    Toast.makeText(getApplicationContext(), message, Toast.LENGTH_SHORT).show();
                }
            });
        } catch(Exception e) {
            System.err.println(e.getMessage());
        }
    }

    private boolean isHardwareKeyboardAvailable() {
        return getResources().getConfiguration().keyboard == Configuration.KEYBOARD_QWERTY;
    }

    private float getDisplayDensity() {
        return getResources().getDisplayMetrics().density;
    }

    public void show_sdl_surface() {
        try {
            runOnUiThread(new Runnable() {
                public void run() {
                    if (mLayout != null) {
                        mLayout.setVisibility(View.VISIBLE);
                    }
                }
            });
        } catch(Exception e) {
            System.err.println(e.getMessage());
        }
    }

    public boolean getDefaultSetting(final String settingsName, boolean defaultValue) {
        return PreferenceManager.getDefaultSharedPreferences(getApplicationContext()).getBoolean(settingsName, defaultValue);
    }

    public String getDefaultStringSetting(final String settingsName, String defaultValue) {
        if (PREF_SYSTEM_UI_MODE.equals(settingsName)) {
            return getStoredSystemUiMode();
        }
        String setting = PreferenceManager.getDefaultSharedPreferences(getApplicationContext())
            .getString(settingsName, defaultValue);
        return setting != null ? setting : defaultValue;
    }

    public String getSystemLang() {
        return getResources().getConfiguration().locale.toLanguageTag().replace('-', '_');
    }

    public NativeUI getNativeUI() {
        return nativeUI;
    }

    @Override
    protected String[] getArguments() {
        // A completed migration pins the user directory. Do not silently
        // fall back to the old copy if the media volume disappears.
        String migratedPath = GamePaths.migratedPath(this);
        return migratedPath.isEmpty() ? new String[0]
                : new String[] { "--userdir", migratedPath };
    }
}
