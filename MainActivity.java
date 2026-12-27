package io.github.virtualrevivalboy;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.hardware.input.InputManager;
import android.net.Uri;
import android.os.Bundle;
import android.view.InputDevice;
import android.view.View;
import android.widget.ArrayAdapter;
import android.widget.CheckBox;
import android.widget.ListView;
import android.widget.TextView;
import android.widget.Toast;

import java.util.List;

/** Lista de juegos y opciones que se tocan antes de meter el móvil en las gafas. */
public final class MainActivity extends Activity implements InputManager.InputDeviceListener {
    private static final int PICK = 1;
    private ArrayAdapter<Games.Game> adapter;
    private TextView empty;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        setContentView(R.layout.main);
        adapter = new ArrayAdapter<>(this, R.layout.row, R.id.title);
        empty = findViewById(R.id.empty);
        ListView list = findViewById(R.id.games);
        list.setAdapter(adapter);
        list.setEmptyView(empty);
        list.setOnItemClickListener((p, v, i, id) -> {
            Games.Game g = adapter.getItem(i);
            if (g != null) startActivity(new Intent(this, PlayActivity.class)
                    .putExtra(PlayActivity.EXTRA_URI, g.uri.toString()).putExtra(PlayActivity.EXTRA_NAME, g.name));
        });
        findViewById(R.id.folder).setOnClickListener(v -> pick());
        findViewById(R.id.adjust).setOnClickListener(v -> startActivity(new Intent(this, PlayActivity.class)));
        findViewById(R.id.controls).setOnClickListener(v -> startActivity(new Intent(this, ControlsActivity.class)));
        CheckBox flip = findViewById(R.id.flip);
        flip.setChecked(Games.prefs(this).getBoolean("girada", false));
        flip.setOnCheckedChangeListener((b, on) -> Games.prefs(this).edit().putBoolean("girada", on).apply());
        refresh();
    }

    private void pick() {
        try {
            startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), PICK);
        } catch (ActivityNotFoundException e) {
            Toast.makeText(this, R.string.no_picker, Toast.LENGTH_LONG).show();
        }
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != PICK || result != RESULT_OK || data == null || data.getData() == null) return;
        Uri tree = data.getData();
        getContentResolver().takePersistableUriPermission(tree, Intent.FLAG_GRANT_READ_URI_PERMISSION);
        Games.prefs(this).edit().putString("carpeta", tree.toString()).apply();
        refresh();
    }

    private void refresh() {
        boolean chosen = Games.folder(this) != null;
        empty.setText(chosen ? R.string.searching : R.string.choose_first);
        new Thread(() -> {
            List<Games.Game> found = Games.list(this);
            runOnUiThread(() -> {
                adapter.clear();
                adapter.addAll(found);
                if (chosen) empty.setText(R.string.none_found);
            });
        }).start();
    }

    // ---------------------------------------------------------------- estado del mando

    private void showPad() {
        InputDevice d = Pad.connected();
        TextView t = findViewById(R.id.pad);
        t.setText(d == null ? getString(R.string.no_pad) : getString(R.string.pad, d.getName()));
        t.setTextColor(getColor(d == null ? R.color.muted : R.color.text));
    }

    @Override protected void onResume() {
        super.onResume();
        ((InputManager) getSystemService(INPUT_SERVICE)).registerInputDeviceListener(this, null);
        showPad();
    }

    @Override protected void onPause() {
        ((InputManager) getSystemService(INPUT_SERVICE)).unregisterInputDeviceListener(this);
        super.onPause();
    }

    @Override public void onInputDeviceAdded(int id) { showPad(); }
    @Override public void onInputDeviceRemoved(int id) { showPad(); }
    @Override public void onInputDeviceChanged(int id) { showPad(); }
}
