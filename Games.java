package io.github.virtualrevivalboy;

import android.content.Context;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/** La carpeta de juegos que ha elegido el usuario. */
final class Games {
    static final class Game {
        final String name;
        final Uri uri;
        Game(String name, Uri uri) { this.name = name; this.uri = uri; }
        @Override public String toString() { return name; }
    }

    private static final int MAX = 16 << 20;

    static SharedPreferences prefs(Context c) { return c.getSharedPreferences("app", Context.MODE_PRIVATE); }

    static Uri folder(Context c) {
        String s = prefs(c).getString("carpeta", null);
        return s == null ? null : Uri.parse(s);
    }

    /** Lento: llamar desde un hilo secundario. */
    static List<Game> list(Context c) {
        List<Game> out = new ArrayList<>();
        Uri tree = folder(c);
        if (tree != null) {
            try {
                scan(c, tree, DocumentsContract.getTreeDocumentId(tree), 0, out);
            } catch (RuntimeException e) { // carpeta borrada o permiso retirado
                out.clear();
            }
        }
        Collections.sort(out, (a, b) -> a.name.compareToIgnoreCase(b.name));
        return out;
    }

    private static void scan(Context c, Uri tree, String id, int depth, List<Game> out) {
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, id);
        String[] columns = {Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE};
        try (Cursor q = c.getContentResolver().query(children, columns, null, null, null)) {
            while (q != null && q.moveToNext()) {
                String child = q.getString(0), name = q.getString(1);
                if (name == null) continue;
                if (Document.MIME_TYPE_DIR.equals(q.getString(2))) {
                    if (depth < 3) scan(c, tree, child, depth + 1, out);
                } else if (isGame(name) || name.toLowerCase(Locale.ROOT).endsWith(".zip")) {
                    out.add(new Game(name.substring(0, name.lastIndexOf('.')),
                            DocumentsContract.buildDocumentUriUsingTree(tree, child)));
                }
            }
        }
    }

    private static boolean isGame(String name) {
        String n = name.toLowerCase(Locale.ROOT);
        return n.endsWith(".vb") || n.endsWith(".vboy");
    }

    /** Lee un juego, también si viene dentro de un zip. Devuelve null si no se puede. */
    static byte[] read(Context c, Uri uri) {
        try (InputStream in = c.getContentResolver().openInputStream(uri)) {
            if (in == null) return null;
            byte[] data = all(in);
            if (data.length > 4 && data[0] == 'P' && data[1] == 'K' && data[2] == 3 && data[3] == 4) {
                try (ZipInputStream zip = new ZipInputStream(new java.io.ByteArrayInputStream(data))) {
                    for (ZipEntry e; (e = zip.getNextEntry()) != null; )
                        if (isGame(e.getName())) return all(zip);
                }
                return null;
            }
            return data;
        } catch (IOException | RuntimeException e) {
            return null;
        }
    }

    private static byte[] all(InputStream in) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream(1 << 20);
        byte[] b = new byte[1 << 16];
        for (int n; (n = in.read(b)) > 0; ) {
            out.write(b, 0, n);
            if (out.size() > MAX + (1 << 16)) throw new IOException("demasiado grande");
        }
        return out.toByteArray();
    }

    private Games() {}
}
