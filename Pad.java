package io.github.virtualrevivalboy;

import android.content.Context;
import android.content.SharedPreferences;
import android.util.SparseIntArray;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;

/** Traduce los eventos del mando a botones por posición física (los mismos bits que ui.h). */
final class Pad {
    static final int UP = 1, DOWN = 1 << 1, LEFT = 1 << 2, RIGHT = 1 << 3, EAST = 1 << 4, SOUTH = 1 << 5,
            NORTH = 1 << 6, WEST = 1 << 7, L = 1 << 8, R = 1 << 9, ZL = 1 << 10, ZR = 1 << 11,
            L3 = 1 << 12, R3 = 1 << 13, MINUS = 1 << 14, PLUS = 1 << 15;

    static final int[] BITS = {UP, DOWN, LEFT, RIGHT, EAST, SOUTH, NORTH, WEST, L, R, ZL, ZR, L3, R3, MINUS, PLUS};
    private static final int[] KEYS = {
            KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_DPAD_DOWN, KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.KEYCODE_DPAD_RIGHT,
            // Android nombra estos cuatro por posición: en un mando de Nintendo, BUTTON_B es el que lleva la letra A.
            KeyEvent.KEYCODE_BUTTON_B, KeyEvent.KEYCODE_BUTTON_A, KeyEvent.KEYCODE_BUTTON_Y, KeyEvent.KEYCODE_BUTTON_X,
            KeyEvent.KEYCODE_BUTTON_L1, KeyEvent.KEYCODE_BUTTON_R1, KeyEvent.KEYCODE_BUTTON_L2, KeyEvent.KEYCODE_BUTTON_R2,
            KeyEvent.KEYCODE_BUTTON_THUMBL, KeyEvent.KEYCODE_BUTTON_THUMBR,
            KeyEvent.KEYCODE_BUTTON_SELECT, KeyEvent.KEYCODE_BUTTON_START};

    private static final int NINTENDO = 0x057e;

    private final SharedPreferences prefs;
    private final SparseIntArray map = new SparseIntArray();
    private int deviceId = Integer.MIN_VALUE;
    private int axisRx = MotionEvent.AXIS_Z, axisRy = MotionEvent.AXIS_RZ;

    Pad(Context c) {
        prefs = c.getSharedPreferences("mando", Context.MODE_PRIVATE);
        reload();
    }

    private void reload() {
        map.clear();
        for (int i = 0; i < BITS.length; i++) map.put(key(i), BITS[i]);
    }

    /** Tecla asignada a la función i. */
    int key(int i) { return prefs.getInt("boton" + i, KEYS[i]); }

    void assign(int i, int keyCode) {
        SharedPreferences.Editor e = prefs.edit();
        for (int j = 0; j < BITS.length; j++)
            if (j != i && key(j) == keyCode) e.putInt("boton" + j, key(i)); // se intercambian
        e.putInt("boton" + i, keyCode).apply();
        reload();
    }

    void reset() {
        prefs.edit().clear().apply();
        reload();
    }

    int bit(int keyCode) { return map.get(keyCode, 0); }

    static boolean isPad(InputDevice d) {
        if (d == null || d.isVirtual()) return false;
        int s = d.getSources();
        return (s & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                || (s & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
    }

    static InputDevice connected() {
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice d = InputDevice.getDevice(id);
            if (isPad(d)) return d;
        }
        return null;
    }

    private void use(InputDevice d) {
        if (d == null || d.getId() == deviceId) return;
        deviceId = d.getId();
        Native.setNintendo(d.getVendorId() == NINTENDO);
        boolean z = has(d, MotionEvent.AXIS_Z) && has(d, MotionEvent.AXIS_RZ);
        boolean rx = has(d, MotionEvent.AXIS_RX) && has(d, MotionEvent.AXIS_RY);
        axisRx = !z && rx ? MotionEvent.AXIS_RX : MotionEvent.AXIS_Z;
        axisRy = !z && rx ? MotionEvent.AXIS_RY : MotionEvent.AXIS_RZ;
    }

    private static boolean has(InputDevice d, int axis) {
        return d.getMotionRange(axis, InputDevice.SOURCE_JOYSTICK) != null;
    }

    /** Devuelve true si la pulsación era del mando. */
    boolean key(KeyEvent e) {
        int bit = bit(e.getKeyCode());
        if (bit == 0) return KeyEvent.isGamepadButton(e.getKeyCode());
        use(e.getDevice());
        if (e.getRepeatCount() == 0 && e.getAction() != KeyEvent.ACTION_MULTIPLE)
            Native.button(bit, e.getAction() == KeyEvent.ACTION_DOWN, e.getEventTime());
        return true;
    }

    boolean motion(MotionEvent e) {
        if (!e.isFromSource(InputDevice.SOURCE_JOYSTICK) || e.getAction() != MotionEvent.ACTION_MOVE) return false;
        use(e.getDevice());
        float hx = e.getAxisValue(MotionEvent.AXIS_HAT_X), hy = e.getAxisValue(MotionEvent.AXIS_HAT_Y);
        int extra = (hx < -.5f ? LEFT : 0) | (hx > .5f ? RIGHT : 0) | (hy < -.5f ? UP : 0) | (hy > .5f ? DOWN : 0);
        if (Math.max(e.getAxisValue(MotionEvent.AXIS_LTRIGGER), e.getAxisValue(MotionEvent.AXIS_BRAKE)) > .3f) extra |= ZL;
        if (Math.max(e.getAxisValue(MotionEvent.AXIS_RTRIGGER), e.getAxisValue(MotionEvent.AXIS_GAS)) > .3f) extra |= ZR;
        Native.sticks(e.getAxisValue(MotionEvent.AXIS_X), e.getAxisValue(MotionEvent.AXIS_Y),
                e.getAxisValue(axisRx), e.getAxisValue(axisRy), extra, e.getEventTime());
        return true;
    }
}
