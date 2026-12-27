package io.github.virtualrevivalboy;

import android.view.Surface;

/** Puente con el motor en C++ (jni.cpp). */
final class Native {
    static { System.loadLibrary("virtualrevivalboy"); }

    static final int MENU = 0, GAMES = 1, ADJUST = 2;
    static final int REQUEST_GAME = 1, REQUEST_EXIT = 2;

    interface Listener { void onRequest(int what, int arg); }

    static volatile Listener listener;

    /** La llama el hilo del emulador. */
    @SuppressWarnings("unused")
    private static void onRequest(int what, int arg) {
        Listener l = listener;
        if (l != null) l.onRequest(what, arg);
    }

    static native void start(String dir);
    static native void setSurface(Surface surface);
    static native void setScreen(float dpiX, float dpiY, float hz);
    static native void setActive(boolean active);
    static native void loadGame(byte[] rom, String name);
    static native void setGames(String[] names);
    static native void open(int what);
    static native void button(int bit, boolean down, long uptimeMs);
    static native void sticks(float lx, float ly, float rx, float ry, int extra, long uptimeMs);
    static native void releaseAll();
    static native void setNintendo(boolean nintendo);
    static native void setSpanish(boolean spanish);

    private Native() {}
}
