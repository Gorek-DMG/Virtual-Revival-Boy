package io.github.virtualrevivalboy;

import android.app.Activity;
import android.content.pm.ActivityInfo;
import android.graphics.PixelFormat;
import android.hardware.display.DisplayManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.util.DisplayMetrics;
import android.view.Display;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;

import java.io.File;
import java.util.Collections;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/** Pantalla de juego: todo lo que se ve lo dibuja el motor; aquí solo se le pasan mando y pantalla. */
public final class PlayActivity extends Activity
        implements SurfaceHolder.Callback, Native.Listener, DisplayManager.DisplayListener {
    static final String EXTRA_URI = "uri", EXTRA_NAME = "nombre";

    private static PlayActivity current;

    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private volatile List<Games.Game> games = Collections.emptyList();
    private SurfaceView view;
    private Pad pad;
    private long lastBack;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        current = this;
        setRequestedOrientation(Games.prefs(this).getBoolean("girada", false)
                ? ActivityInfo.SCREEN_ORIENTATION_REVERSE_LANDSCAPE : ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON
                // Sin teclado en pantalla: si no, cada pulsación pasa antes por la app del teclado y se retrasa.
                | WindowManager.LayoutParams.FLAG_ALT_FOCUSABLE_IM);
        fastestMode();
        if (Build.VERSION.SDK_INT >= 28) Api.useCutout(getWindow());

        File dir = getExternalFilesDir(null); // visible por USB, para poder copiar las partidas
        Native.start((dir != null ? dir : getFilesDir()).getAbsolutePath());
        Native.listener = this;
        pad = new Pad(this);

        view = new SurfaceView(this);
        view.setFocusable(true);
        view.setFocusableInTouchMode(true);
        view.getHolder().setFormat(PixelFormat.RGBX_8888);
        view.getHolder().addCallback(this);
        setContentView(view);
        view.requestFocus();

        String uri = getIntent().getStringExtra(EXTRA_URI), name = getIntent().getStringExtra(EXTRA_NAME);
        if (uri == null) Native.open(Native.ADJUST);
        else load(Uri.parse(uri), name);
        worker.execute(() -> {
            List<Games.Game> found = Games.list(this);
            String[] names = new String[found.size()];
            for (int i = 0; i < names.length; i++) names[i] = found.get(i).name;
            games = found;
            Native.setGames(names);
        });
    }

    private void load(Uri uri, String name) {
        worker.execute(() -> Native.loadGame(Games.read(this, uri), name));
    }

    // ---------------------------------------------------------------- pantalla

    /** Pide el refresco más alto con la resolución actual: a 120 Hz cada imagen espera la mitad que a 60. */
    private void fastestMode() {
        Display d = getWindowManager().getDefaultDisplay();
        Display.Mode now = d.getMode(), best = now;
        for (Display.Mode m : d.getSupportedModes())
            if (m.getPhysicalWidth() == now.getPhysicalWidth() && m.getPhysicalHeight() == now.getPhysicalHeight()
                    && m.getRefreshRate() > best.getRefreshRate() + .5f)
                best = m;
        WindowManager.LayoutParams p = getWindow().getAttributes();
        p.preferredDisplayModeId = best.getModeId();
        getWindow().setAttributes(p);
    }

    private void sendScreen() {
        Display d = getWindowManager().getDefaultDisplay();
        DisplayMetrics m = new DisplayMetrics();
        d.getRealMetrics(m);
        float dpi = (m.xdpi + m.ydpi) / 2;
        if (!(dpi > m.densityDpi * .6f && dpi < m.densityDpi * 1.6f)) dpi = m.densityDpi; // algún móvil miente
        Native.setScreen(dpi, dpi, d.getRefreshRate());
    }

    @Override public void surfaceCreated(SurfaceHolder h) {}

    @Override public void surfaceChanged(SurfaceHolder h, int format, int w, int height) {
        sendScreen();
        if (Build.VERSION.SDK_INT >= 30) Api.setFrameRate(h.getSurface(), getWindowManager().getDefaultDisplay());
        Native.setSurface(h.getSurface());
    }

    @Override public void surfaceDestroyed(SurfaceHolder h) {
        if (current == this) Native.setSurface(null);
    }

    @Override public void onDisplayChanged(int id) { sendScreen(); }
    @Override public void onDisplayAdded(int id) {}
    @Override public void onDisplayRemoved(int id) {}

    @SuppressWarnings("deprecation")
    private void fullScreen() {
        if (Build.VERSION.SDK_INT >= 30) Api.hideBars(getWindow());
        else getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }

    // ---------------------------------------------------------------- ciclo de vida

    @Override protected void onResume() {
        super.onResume();
        ((DisplayManager) getSystemService(DISPLAY_SERVICE)).registerDisplayListener(this, new Handler(Looper.getMainLooper()));
        Native.setSpanish(getResources().getBoolean(R.bool.spanish));
        Native.setActive(true);
    }

    @Override protected void onPause() {
        Native.setActive(false); // guarda la partida
        ((DisplayManager) getSystemService(DISPLAY_SERVICE)).unregisterDisplayListener(this);
        super.onPause();
    }

    @Override protected void onDestroy() {
        worker.shutdown();
        if (current == this) {
            current = null;
            Native.listener = null;
        }
        super.onDestroy();
    }

    @Override public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (!focus) {
            Native.releaseAll();
            return;
        }
        fullScreen();
        view.requestFocus();
        // Sin esto Android guarda los movimientos de sticks y cruceta hasta el siguiente refresco.
        if (Build.VERSION.SDK_INT >= 30) Api.unbuffered(view);
    }

    /** Llega desde el hilo del motor. */
    @Override public void onRequest(int what, int arg) {
        runOnUiThread(() -> {
            if (what == Native.REQUEST_EXIT) {
                finish();
            } else if (what == Native.REQUEST_GAME && arg >= 0 && arg < games.size()) {
                Games.Game g = games.get(arg);
                load(g.uri, g.name);
            }
        });
    }

    // ---------------------------------------------------------------- mando

    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        if (e.getKeyCode() == KeyEvent.KEYCODE_BACK && pad.bit(KeyEvent.KEYCODE_BACK) == 0) {
            if (e.getAction() == KeyEvent.ACTION_UP) {
                long now = SystemClock.uptimeMillis();
                if (now - lastBack < 2500) finish(); // dos veces seguidas: salir
                else Native.open(Native.MENU);
                lastBack = now;
            }
            return true;
        }
        return pad.key(e) || super.dispatchKeyEvent(e);
    }

    @Override public boolean dispatchGenericMotionEvent(MotionEvent e) {
        return pad.motion(e) || super.dispatchGenericMotionEvent(e);
    }
}
