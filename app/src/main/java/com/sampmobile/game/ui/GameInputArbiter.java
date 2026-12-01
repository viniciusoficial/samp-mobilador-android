package com.sampmobile.game.ui;

import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;

import com.sampmobile.game.ui.cef.CefManager;

/**
 * Single Android UI-thread arbiter for focus, touch interception, hardware key gating,
 * mouse/gamepad forwarding, native multi-touch release, and Back-key priority across:
 *   1) CEF focused browser (treated as an external black-box via {@link CefManager})
 *   2) Java overlays (Keyboard / Dialog via {@link UI})
 *   3) Native overlays (ImGui / CLEO / Server Menu / EditObject / SelectObject / TextDraw)
 *   4) Underlying GTA:SA engine
 *
 * Keyboard, mouse and gamepad events are only captured and forwarded here: the native
 * InputPc module owns the unified held/pressed/released state and resolves it into the
 * same CPad / LocalPlayerKeys / TouchHud path the touch HUD already uses.
 */
public final class GameInputArbiter {
    public interface Host {
        UI getUi();

        void cancelAllNativeTouches();

        void dispatchHardwareKeyToNative(int keyCode, boolean isDown);

        void dispatchGamepadKeyToNative(int keyCode, boolean isDown);

        void dispatchGamepadAxisToNative(int axis, float value);

        void dispatchGamepadConnectionToNative(int deviceId, boolean connected, String name);

        void dispatchMouseMoveToNative(float dx, float dy, float absX, float absY);

        void dispatchMouseButtonToNative(int button, boolean isDown);

        void dispatchMouseScrollToNative(float vertical, float horizontal);

        void dispatchClearAllInputs();

        void dispatchOverlayFocus(boolean overlayOwnsInput);

        boolean wantsMousePointerCapture();

        boolean isDesktopMenuOpen();
    }

    private final Host host;
    private boolean backConsumedByCef = false;
    private boolean backConsumedByUi = false;

    private boolean overlayFocus;
    private boolean mouseDetected;
    private float lastHoverX = Float.NaN;
    private float lastHoverY = Float.NaN;
    private final float[] lastAxis = new float[64];
    private boolean axisInitialized;

    public GameInputArbiter(Host host) {
        this.host = host;
    }

    // ---------------------------------------------------------------------
    // Device classification
    // ---------------------------------------------------------------------

    private static boolean isMouseSource(MotionEvent event) {
        final int source = event.getSource();
        return (source & InputDevice.SOURCE_MOUSE) == InputDevice.SOURCE_MOUSE
                || (source & InputDevice.SOURCE_TOUCHPAD) == InputDevice.SOURCE_TOUCHPAD;
    }

    private static boolean isGamepadSource(MotionEvent event) {
        final int source = event.getSource();
        return (source & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
                || (source & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                || (source & InputDevice.SOURCE_DPAD) == InputDevice.SOURCE_DPAD;
    }

    private static boolean isGamepadSource(KeyEvent event) {
        if (event == null) return false;
        final int source = event.getSource();
        return (source & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                || (source & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
                || (source & InputDevice.SOURCE_DPAD) == InputDevice.SOURCE_DPAD;
    }

    public boolean hasMouse() {
        return mouseDetected;
    }

    /** Native policy: capture the cursor only while gameplay owns the mouse. */
    public boolean wantsMousePointerCapture() {
        return host.wantsMousePointerCapture();
    }

    public boolean isDesktopMenuOpen() {
        return host.isDesktopMenuOpen();
    }

    /**
     * Keeps the native overlay-focus flag in sync with Java-owned overlays so a held
     * key never keeps the player moving while chat/dialog/CEF owns the keyboard.
     */
    private void syncOverlayFocus() {
        UI ui = host.getUi();
        final boolean focused = (ui != null && ui.isInputFocused()) || CefManager.isAnyBrowserFocused();
        if (focused != overlayFocus) {
            overlayFocus = focused;
            host.dispatchOverlayFocus(focused);
        }
    }

    // ---------------------------------------------------------------------
    // Hardware keyboard
    // ---------------------------------------------------------------------

    /**
     * Runs before {@code Activity.dispatchKeyEvent} enters the view hierarchy.
     * Returns {@code true} if the event was fully consumed here.
     */
    public boolean onDispatchKeyEvent(KeyEvent event) {
        if (event == null) return false;

        // Always upstream PressKey before IME/WebView consumes the key.
        CefManager.handleKeyEvent(event);

        // Intercept BACK while a CEF browser holds focus across both DOWN and UP so
        // ACTION_DOWN never leaks into NvEventQueueActivity (pause menu) or underlying UI,
        // and Chromium cannot silently swallow ACTION_UP.
        if (event.getKeyCode() == KeyEvent.KEYCODE_BACK) {
            final int action = event.getAction();
            if (action == KeyEvent.ACTION_DOWN) {
                if (event.getRepeatCount() == 0) {
                    backConsumedByCef = CefManager.isAnyBrowserFocused();
                }
                if (backConsumedByCef) {
                    return true;
                }
            } else if (action == KeyEvent.ACTION_UP) {
                if (backConsumedByCef || CefManager.isAnyBrowserFocused()) {
                    backConsumedByCef = false;
                    if (!event.isCanceled()) {
                        CefManager.onBackPressed();
                    }
                    return true;
                }
            }
        }
        return false;
    }

    /**
     * Single strict Back-key order for direct {@code Activity.onBackPressed()} invocations:
     *   CEF focus -> Java Keyboard -> Java Dialog -> Native modal -> fall through to Activity/GTA.
     */
    public boolean onBackPressed() {
        if (CefManager.onBackPressed()) {
            return true;
        }
        UI ui = host.getUi();
        return ui != null && ui.onBackPressed();
    }

    /**
     * Handles {@code Activity.onKeyDown}. Returns {@code true} if consumed.
     */
    public boolean onKeyDown(int keyCode, KeyEvent event) {
        syncOverlayFocus();

        if (keyCode == KeyEvent.KEYCODE_BACK) {
            if (backConsumedByCef) {
                return true;
            }
            UI ui = host.getUi();
            if (event.getRepeatCount() == 0 && ui != null && ui.onBackPressed()) {
                backConsumedByUi = true;
                return true;
            }
            if (backConsumedByUi) {
                return true;
            }
        }

        // Gamepad face/shoulder/start buttons arrive as key events: forward them to the
        // gamepad state machine instead of the keyboard one, and consume them so they
        // never reach NvEventQueueActivity's own button handling.
        if (isGamepadSource(event)) {
            if (event.getRepeatCount() == 0) {
                host.dispatchGamepadKeyToNative(keyCode, true);
            }
            return true;
        }

        UI ui = host.getUi();
        if (ui != null && !ui.isInputFocused() && !CefManager.isAnyBrowserFocused()) {
            // Key repeat must not re-trigger one-shot actions (weapon switch, jump, ...).
            if (event.getRepeatCount() == 0) {
                host.dispatchHardwareKeyToNative(keyCode, true);
            }
        }
        return false;
    }

    /**
     * Handles {@code Activity.onKeyUp}. Returns {@code true} if consumed.
     */
    public boolean onKeyUp(int keyCode, KeyEvent event) {
        if (keyCode == KeyEvent.KEYCODE_BACK) {
            if (backConsumedByCef) {
                backConsumedByCef = false;
                return true;
            }
            if (backConsumedByUi) {
                backConsumedByUi = false;
                return true;
            }
        }

        if (isGamepadSource(event)) {
            host.dispatchGamepadKeyToNative(keyCode, false);
            return true;
        }

        // Preserve anti-stuck-key guarantee: allow key-up releases even if Java input opened
        // while a key was held; only block while CEF browser owns input focus.
        UI ui = host.getUi();
        if (ui != null && !CefManager.isAnyBrowserFocused()) {
            host.dispatchHardwareKeyToNative(keyCode, false);
        } else {
            // CEF owns the keyboard: release anything we may have forwarded earlier.
            host.dispatchClearAllInputs();
        }
        syncOverlayFocus();
        return false;
    }

    // ---------------------------------------------------------------------
    // Touch / mouse / gamepad motion
    // ---------------------------------------------------------------------

    /**
     * Handles top-level {@code Activity.onTouchEvent} before forwarding to native multi-touch.
     * Returns {@code true} if Java overlays consumed/blocked the touch.
     */
    public boolean onActivityTouchEvent(MotionEvent event) {
        UI ui = host.getUi();
        if (ui == null) return false;

        syncOverlayFocus();

        if (ui.onTouchEvent(event)) {
            host.cancelAllNativeTouches();
            return true;
        }
        if (ui.isDialogVisible()) {
            if (event.getActionMasked() == MotionEvent.ACTION_DOWN) {
                host.cancelAllNativeTouches();
            }
            return true;
        }
        return false;
    }

    /**
     * Handles {@code Activity.dispatchGenericMotionEvent}: physical mouse movement, mouse
     * buttons/wheel and gamepad sticks/triggers. Returns {@code true} if consumed.
     */
    public boolean onGenericMotionEvent(MotionEvent event) {
        if (event == null) return false;

        if (isMouseSource(event) && !isGamepadSource(event)) {
            mouseDetected = true;
            syncOverlayFocus();
            return onMouseMotion(event);
        }
        if (isGamepadSource(event)) {
            syncOverlayFocus();
            return onGamepadMotion(event);
        }
        return false;
    }

    /** Pointer-captured motion: relative delta only, cursor stays hidden. */
    public boolean onCapturedPointerEvent(MotionEvent event) {
        if (event == null) return false;
        mouseDetected = true;
        final int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_MOVE || action == MotionEvent.ACTION_HOVER_MOVE) {
            // Captured events report relative displacement in getX()/getY().
            host.dispatchMouseMoveToNative(event.getX(), event.getY(), -1.0f, -1.0f);
            return true;
        }
        if (action == MotionEvent.ACTION_SCROLL) {
            host.dispatchMouseScrollToNative(
                    event.getAxisValue(MotionEvent.AXIS_VSCROLL),
                    event.getAxisValue(MotionEvent.AXIS_HSCROLL));
            return true;
        }
        if (action == MotionEvent.ACTION_BUTTON_PRESS || action == MotionEvent.ACTION_BUTTON_RELEASE) {
            // getActionButton() identifies the exact button (primary/secondary/tertiary);
            // getButtonState() is the fallback for composite masks.
            final int button = event.getActionButton() != 0
                    ? event.getActionButton()
                    : event.getButtonState();
            host.dispatchMouseButtonToNative(button, action == MotionEvent.ACTION_BUTTON_PRESS);
            return true;
        }
        return false;
    }

    private boolean onMouseMotion(MotionEvent event) {
        final int action = event.getActionMasked();

        if (action == MotionEvent.ACTION_SCROLL) {
            host.dispatchMouseScrollToNative(
                    event.getAxisValue(MotionEvent.AXIS_VSCROLL),
                    event.getAxisValue(MotionEvent.AXIS_HSCROLL));
            return true;
        }

        if (action == MotionEvent.ACTION_BUTTON_PRESS || action == MotionEvent.ACTION_BUTTON_RELEASE) {
            final int button = event.getActionButton() != 0
                    ? event.getActionButton()
                    : event.getButtonState();
            host.dispatchMouseButtonToNative(button, action == MotionEvent.ACTION_BUTTON_PRESS);
            return true;
        }

        if (action == MotionEvent.ACTION_HOVER_MOVE || action == MotionEvent.ACTION_MOVE) {
            final float x = event.getX();
            final float y = event.getY();
            float dx = 0.0f;
            float dy = 0.0f;
            if (!Float.isNaN(lastHoverX) && !Float.isNaN(lastHoverY)) {
                dx = x - lastHoverX;
                dy = y - lastHoverY;
            }
            lastHoverX = x;
            lastHoverY = y;
            host.dispatchMouseMoveToNative(dx, dy, x, y);
            return true;
        }

        // HOVER_ENTER / HOVER_EXIT only shift the cursor origin.
        if (action == MotionEvent.ACTION_HOVER_ENTER || action == MotionEvent.ACTION_HOVER_EXIT) {
            lastHoverX = event.getX();
            lastHoverY = event.getY();
            return true;
        }
        return false;
    }

    private boolean onGamepadMotion(MotionEvent event) {
        final String name = event.getDevice() != null ? event.getDevice().getName() : null;
        host.dispatchGamepadConnectionToNative(event.getDeviceId(), true, name);

        // Android reports every supported axis on a joystick MotionEvent; forward only the
        // axes that actually changed so the native state stays cheap to update.
        for (int axis = 0; axis < lastAxis.length; axis++) {
            final float value = event.getAxisValue(axis);
            if (!axisInitialized || Math.abs(value - lastAxis[axis]) > 0.01f) {
                lastAxis[axis] = value;
                host.dispatchGamepadAxisToNative(axis, value);
            }
        }
        axisInitialized = true;
        return true;
    }

    // ---------------------------------------------------------------------
    // Lifecycle
    // ---------------------------------------------------------------------

    public void onWindowFocusLost() {
        clearBackLatches();
        lastHoverX = Float.NaN;
        lastHoverY = Float.NaN;
        overlayFocus = false;
        host.dispatchOverlayFocus(false);
        host.dispatchClearAllInputs();
        host.cancelAllNativeTouches();
    }

    public void onActivityPause() {
        clearBackLatches();
        lastHoverX = Float.NaN;
        lastHoverY = Float.NaN;
        overlayFocus = false;
        host.dispatchOverlayFocus(false);
        CefManager.releaseAllFocus();
        host.dispatchClearAllInputs();
        host.cancelAllNativeTouches();
    }

    public void onGamepadDisconnected(int deviceId) {
        host.dispatchGamepadConnectionToNative(deviceId, false, null);
        for (int i = 0; i < lastAxis.length; i++) {
            lastAxis[i] = 0.0f;
        }
        axisInitialized = false;
    }

    public boolean isOverlayFocused() {
        return overlayFocus;
    }

    private void clearBackLatches() {
        backConsumedByCef = false;
        backConsumedByUi = false;
    }
}
