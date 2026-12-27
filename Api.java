package io.github.virtualrevivalboy;

import android.annotation.TargetApi;
import android.view.Display;
import android.view.InputDevice;
import android.view.Surface;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

/** Llamadas que solo existen en versiones recientes de Android. */
final class Api {
    @TargetApi(28)
    static void useCutout(Window w) { // la imagen se centra en la pantalla entera, cámara incluida
        WindowManager.LayoutParams p = w.getAttributes();
        p.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        w.setAttributes(p);
    }

    @TargetApi(30)
    static void hideBars(Window w) {
        w.setDecorFitsSystemWindows(false);
        WindowInsetsController c = w.getInsetsController();
        if (c == null) return;
        c.hide(WindowInsets.Type.systemBars());
        c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
    }

    @TargetApi(30)
    static void setFrameRate(Surface s, Display d) {
        float best = d.getRefreshRate();
        for (Display.Mode m : d.getSupportedModes()) best = Math.max(best, m.getRefreshRate());
        s.setFrameRate(best, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
    }

    @TargetApi(30)
    static void unbuffered(View v) { v.requestUnbufferedDispatch(InputDevice.SOURCE_CLASS_JOYSTICK); }

    private Api() {}
}
