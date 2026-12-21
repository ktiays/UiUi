//
//  Created by ktiays on 2026/11/18.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

package me.ktiays.kitgallery;

import android.app.Activity;
import android.content.Intent;
import android.content.res.Configuration;
import android.graphics.Color;
import android.os.Build;
import android.os.Bundle;
import android.view.Surface;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

import me.ktiays.uiui.UiUiHostView;

public final class MainActivity extends Activity implements UiUiHostView.HostDelegate {
    static {
        System.loadLibrary("KitGalleryAndroid");
    }

    private UiUiHostView hostView;
    private long nativeSessionHandle;
    private int requestedStatusBarStyle;
    private String forcedAppearance;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        configureEdgeToEdgeWindow();

        final Intent intent = getIntent();
        final String component = intent != null ? intent.getStringExtra("component") : null;
        final String alert = intent != null ? intent.getStringExtra("alert") : null;
        final String appearance = intent != null ? intent.getStringExtra("appearance") : null;
        final boolean validation = intent != null && intent.getBooleanExtra("validation", false);
        forcedAppearance = appearance;

        hostView = new UiUiHostView(this, this);
        setContentView(hostView);

        nativeSessionHandle = nativeCreateSession(hostView, component, alert, appearance, validation);
        hostView.setNativeHandle(nativeSessionHandle);
        applyStatusBarAppearance();
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        if (nativeSessionHandle != 0 && intent != null) {
            final String component = intent.getStringExtra("component");
            if (component != null && !component.isEmpty()) {
                nativeShowComponent(nativeSessionHandle, component);
                hostView.scheduleFrame();
            }
        }
    }

    @Override
    protected void onDestroy() {
        if (hostView != null) {
            hostView.setNativeHandle(0);
        }
        if (nativeSessionHandle != 0) {
            nativeDestroySession(nativeSessionHandle);
            nativeSessionHandle = 0;
        }
        super.onDestroy();
    }

    @Override
    public void onTrimMemory(int level) {
        super.onTrimMemory(level);
        if (nativeSessionHandle != 0 && level >= TRIM_MEMORY_RUNNING_LOW) {
            nativeTrimMemory(nativeSessionHandle);
        }
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onBackPressed() {
        if (nativeSessionHandle != 0 && nativeHandleBackPressed(nativeSessionHandle)) {
            return;
        }
        super.onBackPressed();
    }

    @Override
    public void onConfigurationChanged(Configuration newConfig) {
        super.onConfigurationChanged(newConfig);
        applyStatusBarAppearance();
    }

    @SuppressWarnings("deprecation")
    private void configureEdgeToEdgeWindow() {
        final Window window = getWindow();
        window.setStatusBarColor(Color.TRANSPARENT);
        window.setNavigationBarColor(Color.TRANSPARENT);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            window.setNavigationBarContrastEnforced(false);
            window.setStatusBarContrastEnforced(false);
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            final WindowManager.LayoutParams lp = window.getAttributes();
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS;
            } else {
                lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            }
            window.setAttributes(lp);
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            window.setDecorFitsSystemWindows(false);
        } else {
            window.getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_LAYOUT_STABLE |
                View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN |
                View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
            );
        }
    }

    @SuppressWarnings("deprecation")
    private void applyStatusBarAppearance() {
        final boolean darkBackground;
        if (requestedStatusBarStyle == 1) { // LightContent -> dark background
            darkBackground = true;
        } else if (requestedStatusBarStyle == 2) { // DarkContent -> light background
            darkBackground = false;
        } else if ("dark".equalsIgnoreCase(forcedAppearance)) {
            darkBackground = true;
        } else if ("light".equalsIgnoreCase(forcedAppearance)) {
            darkBackground = false;
        } else {
            final int mask = getResources().getConfiguration().uiMode & Configuration.UI_MODE_NIGHT_MASK;
            darkBackground = (mask == Configuration.UI_MODE_NIGHT_YES);
        }

        final Window window = getWindow();
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            final WindowInsetsController controller = window.getInsetsController();
            if (controller != null) {
                final int appearanceBits = darkBackground
                    ? 0
                    : (WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS |
                       WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS);
                controller.setSystemBarsAppearance(
                    appearanceBits,
                    WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS |
                    WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS
                );
            }
        } else {
            int flags = window.getDecorView().getSystemUiVisibility();
            if (darkBackground) {
                flags &= ~View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR;
            } else {
                flags |= View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR;
            }
            window.getDecorView().setSystemUiVisibility(flags);
        }
    }

    @Override
    public void onAttachSurface(long nativeHandle, Surface surface, int width, int height) {
        nativeAttachSurface(nativeHandle, surface, width, height);
    }

    @Override
    public void onResizeSurface(long nativeHandle, int width, int height) {
        nativeResizeSurface(nativeHandle, width, height);
    }

    @Override
    public void onDetachSurface(long nativeHandle) {
        nativeDetachSurface(nativeHandle);
    }

    @Override
    public boolean onTick(long nativeHandle, double frameTimeSeconds) {
        return nativeTick(nativeHandle, frameTimeSeconds);
    }

    @Override
    public void onUpdateEnvironment(
        long nativeHandle,
        double displayScale,
        boolean systemDarkMode,
        boolean rightToLeft,
        double safeTop,
        double safeLeft,
        double safeBottom,
        double safeRight,
        double displayCornerRadius
    ) {
        nativeUpdateEnvironment(
            nativeHandle,
            displayScale,
            systemDarkMode,
            rightToLeft,
            safeTop,
            safeLeft,
            safeBottom,
            safeRight,
            displayCornerRadius
        );
    }

    @Override
    public void onPointerEvent(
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
    ) {
        nativePointerEvent(
            nativeHandle,
            phase,
            pointerId,
            kind,
            xPoints,
            yPoints,
            pressure,
            buttonBits,
            modifierBits,
            eventTimeSeconds
        );
    }

    @Override
    public void onHoverEvent(
        long nativeHandle,
        double xPoints,
        double yPoints,
        boolean exited,
        int modifierBits,
        double eventTimeSeconds
    ) {
        nativeHoverEvent(nativeHandle, xPoints, yPoints, exited, modifierBits, eventTimeSeconds);
    }

    @Override
    public void onScrollWheelEvent(
        long nativeHandle,
        double xPoints,
        double yPoints,
        double deltaXPoints,
        double deltaYPoints,
        int modifierBits,
        double eventTimeSeconds
    ) {
        nativeScrollWheelEvent(
            nativeHandle,
            xPoints,
            yPoints,
            deltaXPoints,
            deltaYPoints,
            modifierBits,
            eventTimeSeconds
        );
    }

    @Override
    public void onStatusBarStyleChanged(int statusBarStyle) {
        requestedStatusBarStyle = statusBarStyle;
        runOnUiThread(this::applyStatusBarAppearance);
    }

    @Override
    public void onHomeIndicatorAutoHiddenChanged(boolean autoHidden) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            runOnUiThread(() -> {
                final WindowInsetsController controller = getWindow().getInsetsController();
                if (controller == null) {
                    return;
                }
                if (autoHidden) {
                    controller.setSystemBarsBehavior(
                        WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
                    );
                    controller.hide(WindowInsets.Type.navigationBars());
                } else {
                    controller.show(WindowInsets.Type.navigationBars());
                }
            });
        }
    }

    private static native long nativeCreateSession(
        UiUiHostView hostView,
        String componentExtra,
        String alertExtra,
        String appearanceExtra,
        boolean enablesValidation
    );

    private static native void nativeDestroySession(long handle);
    private static native void nativeAttachSurface(long handle, Surface surface, int width, int height);
    private static native void nativeResizeSurface(long handle, int width, int height);
    private static native void nativeDetachSurface(long handle);
    private static native void nativeTrimMemory(long handle);
    private static native boolean nativeTick(long handle, double frameTimeSeconds);
    private static native void nativeUpdateEnvironment(
        long handle,
        double displayScale,
        boolean systemDarkMode,
        boolean rightToLeft,
        double safeTop,
        double safeLeft,
        double safeBottom,
        double safeRight,
        double displayCornerRadius
    );
    private static native void nativePointerEvent(
        long handle,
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
    private static native void nativeHoverEvent(
        long handle,
        double xPoints,
        double yPoints,
        boolean exited,
        int modifierBits,
        double eventTimeSeconds
    );
    private static native void nativeScrollWheelEvent(
        long handle,
        double xPoints,
        double yPoints,
        double deltaXPoints,
        double deltaYPoints,
        int modifierBits,
        double eventTimeSeconds
    );
    private static native boolean nativeHandleBackPressed(long handle);
    private static native void nativeShowComponent(long handle, String componentName);
}
