//
//  Created by ktiays on 2026/11/18.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

package me.ktiays.uiui;

import android.content.Context;
import android.content.res.Configuration;
import android.graphics.Insets;
import android.os.Build;
import android.view.Choreographer;
import android.view.HapticFeedbackConstants;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.PointerIcon;
import android.view.RoundedCorner;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowInsets;

public class UiUiHostView extends SurfaceView implements SurfaceHolder.Callback, Choreographer.FrameCallback {
    public interface HostDelegate {
        void onAttachSurface(long nativeHandle, Surface surface, int width, int height);
        void onResizeSurface(long nativeHandle, int width, int height);
        void onDetachSurface(long nativeHandle);
        boolean onTick(long nativeHandle, double frameTimeSeconds);
        void onUpdateEnvironment(
            long nativeHandle,
            double displayScale,
            boolean systemDarkMode,
            boolean rightToLeft,
            double safeTop,
            double safeLeft,
            double safeBottom,
            double safeRight,
            double displayCornerRadius
        );
        void onPointerEvent(
            long nativeHandle,
            int phase,
            int pointerId,
            int kind,
            double xPoints,
            double yPoints,
            double pressure,
            int buttonBits,
            int modifierBits,
            double eventTimeSeconds
        );
        void onHoverEvent(
            long nativeHandle,
            double xPoints,
            double yPoints,
            boolean exited,
            int modifierBits,
            double eventTimeSeconds
        );
        void onScrollWheelEvent(
            long nativeHandle,
            double xPoints,
            double yPoints,
            double deltaXPoints,
            double deltaYPoints,
            int modifierBits,
            double eventTimeSeconds
        );
        void onStatusBarStyleChanged(int statusBarStyle);
        void onHomeIndicatorAutoHiddenChanged(boolean autoHidden);
    }

    private final HostDelegate delegate;
    private long nativeHandle;
    private boolean frameCallbackPosted;

    private double safeTopPt;
    private double safeLeftPt;
    private double safeBottomPt;
    private double safeRightPt;
    private double displayCornerRadiusPt;

    public UiUiHostView(Context context, HostDelegate delegate) {
        super(context);
        this.delegate = delegate;
        setFocusable(true);
        setFocusableInTouchMode(true);
        getHolder().addCallback(this);
        setOnApplyWindowInsetsListener((v, insets) -> {
            applyInsets(insets);
            return insets;
        });
    }

    public void setNativeHandle(long handle) {
        this.nativeHandle = handle;
        if (handle != 0) {
            pushEnvironment();
            requestApplyInsets();
            scheduleFrame();
        }
    }

    public long getNativeHandle() {
        return nativeHandle;
    }

    public void scheduleFrame() {
        if (!frameCallbackPosted && nativeHandle != 0) {
            frameCallbackPosted = true;
            Choreographer.getInstance().postFrameCallback(this);
        }
    }

    public void performUiUiHaptic(int kind, double intensity) {
        if (intensity <= 0.05) {
            return;
        }
        int feedbackConstant = HapticFeedbackConstants.CLOCK_TICK;
        switch (kind) {
            case 0: // Light
            case 3: // Soft
            case 5: // Selection
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
                    feedbackConstant = HapticFeedbackConstants.SEGMENT_TICK;
                } else {
                    feedbackConstant = HapticFeedbackConstants.CLOCK_TICK;
                }
                break;
            case 1: // Medium
            case 9: // PressDown
                feedbackConstant = HapticFeedbackConstants.KEYBOARD_TAP;
                break;
            case 10: // PressUp
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O_MR1) {
                    feedbackConstant = HapticFeedbackConstants.VIRTUAL_KEY_RELEASE;
                } else {
                    feedbackConstant = HapticFeedbackConstants.CLOCK_TICK;
                }
                break;
            case 2: // Heavy
            case 4: // Rigid
                feedbackConstant = HapticFeedbackConstants.LONG_PRESS;
                break;
            case 6: // Success
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                    feedbackConstant = HapticFeedbackConstants.CONFIRM;
                } else {
                    feedbackConstant = HapticFeedbackConstants.KEYBOARD_TAP;
                }
                break;
            case 7: // Warning
            case 8: // Error
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                    feedbackConstant = HapticFeedbackConstants.REJECT;
                } else {
                    feedbackConstant = HapticFeedbackConstants.LONG_PRESS;
                }
                break;
            default:
                break;
        }
        performHapticFeedback(feedbackConstant);
    }

    public void setDrawsPointer(boolean draws) {
        setPointerIcon(draws ? PointerIcon.getSystemIcon(getContext(), PointerIcon.TYPE_NULL) : null);
    }

    public void onStatusBarStyleFromNative(int style) {
        delegate.onStatusBarStyleChanged(style);
    }

    public void onHomeIndicatorAutoHiddenFromNative(boolean autoHidden) {
        delegate.onHomeIndicatorAutoHiddenChanged(autoHidden);
    }

    private double currentDensity() {
        final float d = getResources().getDisplayMetrics().density;
        return d > 0f ? d : 1.0;
    }

    private void applyInsets(WindowInsets insets) {
        if (insets == null) {
            return;
        }
        final double density = currentDensity();
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            final Insets bars = insets.getInsets(
                WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout()
            );
            safeTopPt = bars.top / density;
            safeLeftPt = bars.left / density;
            safeBottomPt = bars.bottom / density;
            safeRightPt = bars.right / density;
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                final RoundedCorner topLeft = insets.getRoundedCorner(RoundedCorner.POSITION_TOP_LEFT);
                displayCornerRadiusPt = topLeft != null ? (topLeft.getRadius() / density) : 0.0;
            }
        } else {
            safeTopPt = insets.getSystemWindowInsetTop() / density;
            safeLeftPt = insets.getSystemWindowInsetLeft() / density;
            safeBottomPt = insets.getSystemWindowInsetBottom() / density;
            safeRightPt = insets.getSystemWindowInsetRight() / density;
            displayCornerRadiusPt = 0.0;
        }
        pushEnvironment();
    }

    public void pushEnvironment() {
        if (nativeHandle == 0) {
            return;
        }
        final Configuration config = getResources().getConfiguration();
        final boolean darkMode = (config.uiMode & Configuration.UI_MODE_NIGHT_MASK)
            == Configuration.UI_MODE_NIGHT_YES;
        final boolean rtl = config.getLayoutDirection() == View.LAYOUT_DIRECTION_RTL;
        delegate.onUpdateEnvironment(
            nativeHandle,
            currentDensity(),
            darkMode,
            rtl,
            safeTopPt,
            safeLeftPt,
            safeBottomPt,
            safeRightPt,
            displayCornerRadiusPt
        );
    }

    @Override
    protected void onConfigurationChanged(Configuration newConfig) {
        super.onConfigurationChanged(newConfig);
        pushEnvironment();
        requestApplyInsets();
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        if (nativeHandle != 0 && w > 0 && h > 0) {
            pushEnvironment();
            delegate.onResizeSurface(nativeHandle, w, h);
            scheduleFrame();
        }
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        if (nativeHandle == 0) {
            return;
        }
        pushEnvironment();
        final android.graphics.Rect frame = holder.getSurfaceFrame();
        final int w = frame != null ? frame.width() : getWidth();
        final int h = frame != null ? frame.height() : getHeight();
        delegate.onAttachSurface(nativeHandle, holder.getSurface(), w, h);
        scheduleFrame();
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        if (nativeHandle == 0) {
            return;
        }
        pushEnvironment();
        delegate.onResizeSurface(nativeHandle, width, height);
        scheduleFrame();
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        frameCallbackPosted = false;
        Choreographer.getInstance().removeFrameCallback(this);
        if (nativeHandle != 0) {
            delegate.onDetachSurface(nativeHandle);
        }
    }

    @Override
    public void doFrame(long frameTimeNanos) {
        frameCallbackPosted = false;
        if (nativeHandle == 0) {
            return;
        }
        final boolean keepRunning = delegate.onTick(nativeHandle, frameTimeNanos * 1e-9);
        if (keepRunning && !frameCallbackPosted) {
            frameCallbackPosted = true;
            Choreographer.getInstance().postFrameCallback(this);
        }
    }

    private static int extractModifiers(int metaState) {
        int mods = 0;
        if ((metaState & KeyEvent.META_SHIFT_ON) != 0) {
            mods |= 1;
        }
        if ((metaState & KeyEvent.META_CTRL_ON) != 0) {
            mods |= 2;
        }
        if ((metaState & KeyEvent.META_ALT_ON) != 0) {
            mods |= 4;
        }
        if ((metaState & KeyEvent.META_META_ON) != 0) {
            mods |= 8;
        }
        if ((metaState & KeyEvent.META_CAPS_LOCK_ON) != 0) {
            mods |= 16;
        }
        return mods;
    }

    private static int extractButtons(int buttonState) {
        int mask = 0;
        if ((buttonState & MotionEvent.BUTTON_PRIMARY) != 0) {
            mask |= 1;
        }
        if ((buttonState & MotionEvent.BUTTON_SECONDARY) != 0 || (buttonState & MotionEvent.BUTTON_STYLUS_SECONDARY) != 0) {
            mask |= 2;
        }
        return mask;
    }

    private static int pointerKindForTool(int toolType) {
        if (toolType == MotionEvent.TOOL_TYPE_STYLUS || toolType == MotionEvent.TOOL_TYPE_ERASER) {
            return 2; // Pen
        }
        if (toolType == MotionEvent.TOOL_TYPE_MOUSE) {
            return 0; // Mouse
        }
        return 1; // Touch
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        if (nativeHandle == 0 || event == null) {
            return false;
        }
        final double density = currentDensity();
        final int action = event.getActionMasked();
        final int actionIndex = event.getActionIndex();
        final int modifiers = extractModifiers(event.getMetaState());
        final int buttons = extractButtons(event.getButtonState());
        final int count = event.getPointerCount();

        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            final int id = event.getPointerId(actionIndex);
            final int kind = pointerKindForTool(event.getToolType(actionIndex));
            delegate.onPointerEvent(
                nativeHandle,
                0, // Began
                id,
                kind,
                event.getX(actionIndex) / density,
                event.getY(actionIndex) / density,
                event.getPressure(actionIndex),
                buttons,
                modifiers,
                event.getEventTime() * 1e-3
            );
            return true;
        }

        if (action == MotionEvent.ACTION_MOVE) {
            final int historySize = event.getHistorySize();
            for (int h = 0; h < historySize; ++h) {
                final double histTime = event.getHistoricalEventTime(h) * 1e-3;
                for (int i = 0; i < count; ++i) {
                    delegate.onPointerEvent(
                        nativeHandle,
                        1, // Moved
                        event.getPointerId(i),
                        pointerKindForTool(event.getToolType(i)),
                        event.getHistoricalX(i, h) / density,
                        event.getHistoricalY(i, h) / density,
                        event.getHistoricalPressure(i, h),
                        buttons,
                        modifiers,
                        histTime
                    );
                }
            }
            final double eventTime = event.getEventTime() * 1e-3;
            for (int i = 0; i < count; ++i) {
                delegate.onPointerEvent(
                    nativeHandle,
                    1, // Moved
                    event.getPointerId(i),
                    pointerKindForTool(event.getToolType(i)),
                    event.getX(i) / density,
                    event.getY(i) / density,
                    event.getPressure(i),
                    buttons,
                    modifiers,
                    eventTime
                );
            }
            return true;
        }

        if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP) {
            final int id = event.getPointerId(actionIndex);
            final int kind = pointerKindForTool(event.getToolType(actionIndex));
            delegate.onPointerEvent(
                nativeHandle,
                2, // Ended
                id,
                kind,
                event.getX(actionIndex) / density,
                event.getY(actionIndex) / density,
                event.getPressure(actionIndex),
                buttons,
                modifiers,
                event.getEventTime() * 1e-3
            );
            return true;
        }

        if (action == MotionEvent.ACTION_CANCEL) {
            final double eventTime = event.getEventTime() * 1e-3;
            for (int i = 0; i < count; ++i) {
                delegate.onPointerEvent(
                    nativeHandle,
                    3, // Cancelled
                    event.getPointerId(i),
                    pointerKindForTool(event.getToolType(i)),
                    event.getX(i) / density,
                    event.getY(i) / density,
                    event.getPressure(i),
                    buttons,
                    modifiers,
                    eventTime
                );
            }
            return true;
        }

        return super.onTouchEvent(event);
    }

    @Override
    public boolean onHoverEvent(MotionEvent event) {
        if (nativeHandle == 0 || event == null) {
            return false;
        }
        final int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_HOVER_ENTER ||
            action == MotionEvent.ACTION_HOVER_MOVE ||
            action == MotionEvent.ACTION_HOVER_EXIT) {
            final double density = currentDensity();
            delegate.onHoverEvent(
                nativeHandle,
                event.getX() / density,
                event.getY() / density,
                action == MotionEvent.ACTION_HOVER_EXIT,
                extractModifiers(event.getMetaState()),
                event.getEventTime() * 1e-3
            );
            return true;
        }
        return super.onHoverEvent(event);
    }

    @Override
    public boolean onGenericMotionEvent(MotionEvent event) {
        if (nativeHandle != 0 &&
            event != null &&
            (event.getSource() & InputDevice.SOURCE_CLASS_POINTER) != 0 &&
            event.getActionMasked() == MotionEvent.ACTION_SCROLL) {
            final double density = currentDensity();
            final double vScroll = event.getAxisValue(MotionEvent.AXIS_VSCROLL) * 48.0;
            final double hScroll = event.getAxisValue(MotionEvent.AXIS_HSCROLL) * 48.0;
            delegate.onScrollWheelEvent(
                nativeHandle,
                event.getX() / density,
                event.getY() / density,
                hScroll,
                vScroll,
                extractModifiers(event.getMetaState()),
                event.getEventTime() * 1e-3
            );
            return true;
        }
        return super.onGenericMotionEvent(event);
    }
}
