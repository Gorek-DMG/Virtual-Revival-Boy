package io.github.virtualrevivalboy;

import android.app.Activity;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ArrayAdapter;
import android.widget.ListView;
import android.widget.TextView;

/** Reasignar botones, por si el móvil no reconoce bien el mando. */
public final class ControlsActivity extends Activity {
    private Pad pad;
    private String[] names;
    private int waiting = -1, lastPressed = -1;
    private ArrayAdapter<String> adapter;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        setContentView(R.layout.controls);
        pad = new Pad(this);
        names = getResources().getStringArray(R.array.buttons);
        adapter = new ArrayAdapter<String>(this, R.layout.row, R.id.title, names) {
            @Override public View getView(int i, View old, ViewGroup parent) {
                View v = super.getView(i, old, parent);
                TextView value = v.findViewById(R.id.value);
                value.setText(i == waiting ? getString(R.string.press)
                        : KeyEvent.keyCodeToString(pad.key(i)).replace("KEYCODE_", "").replace("BUTTON_", ""));
                v.setActivated(i == waiting || i == lastPressed);
                return v;
            }
        };
        ListView list = findViewById(R.id.buttons);
        list.setAdapter(adapter);
        list.setOnItemClickListener((p, v, i, id) -> {
            waiting = i;
            adapter.notifyDataSetChanged();
        });
        findViewById(R.id.reset).setOnClickListener(v -> {
            pad.reset();
            waiting = -1;
            adapter.notifyDataSetChanged();
        });
    }

    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        int code = e.getKeyCode();
        boolean fromPad = Pad.isPad(e.getDevice());
        if (!fromPad || code == KeyEvent.KEYCODE_VOLUME_UP || code == KeyEvent.KEYCODE_VOLUME_DOWN)
            return super.dispatchKeyEvent(e);
        if (e.getAction() == KeyEvent.ACTION_DOWN && e.getRepeatCount() == 0) {
            if (waiting >= 0) {
                pad.assign(waiting, code);
                lastPressed = waiting;
                waiting = -1;
            } else {
                lastPressed = -1;
                for (int i = 0; i < Pad.BITS.length; i++) if (pad.key(i) == code) lastPressed = i;
            }
            adapter.notifyDataSetChanged();
        }
        return true;
    }
}
