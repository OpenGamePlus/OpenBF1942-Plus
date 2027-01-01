package io.github.opengameplus.openbf1942;

import android.app.Activity;
import android.content.ContentResolver;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import android.view.Gravity;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

// The first screen: starts the game if its files are here, else asks for the folder of a Battlefield 1942
// installation and copies its Mods. A copy, as the engine reads plain files and Android lets an app open those of other
// folders only through its own documents, or with access to everything on the phone.
public class ChooseActivity extends Activity {
    private static boolean copying;  // outlives the activity, as its thread does
    private static ChooseActivity open;  // the one there is now, for that thread to tell; null: none
    private TextView text;
    private Button button;
    private long copied, shown;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (new File(getExternalFilesDir(null), "game/Mods").isDirectory()) {
            play();
            return;
        }
        open = this;
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        text = new TextView(this);
        text.setTextSize(18);
        text.setGravity(Gravity.CENTER);
        text.setText(copying ? R.string.busy : R.string.choose);
        button = new Button(this);
        button.setText(R.string.button);
        button.setEnabled(!copying);
        button.setOnClickListener(v -> startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), 1));
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setGravity(Gravity.CENTER);
        box.setPadding(64, 32, 64, 32);
        box.addView(text);
        box.addView(button, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT));
        setContentView(box);
    }

    @Override
    protected void onDestroy() {
        if (open == this) open = null;
        super.onDestroy();
    }

    private void play() {
        startActivity(new Intent(this, GameActivity.class));
        finish();
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        if (result != RESULT_OK || data == null || data.getData() == null || copying) return;
        final Uri tree = data.getData();
        copying = true;
        button.setEnabled(false);
        new Thread(() -> {
            String failed = null;
            try {
                final File game = new File(getExternalFilesDir(null), "game"), part = new File(game, "Mods.part");
                final String mods = child(tree, DocumentsContract.getTreeDocumentId(tree), "Mods");
                if (mods == null || child(tree, mods, "bf1942") == null) failed = getString(R.string.not_there);
                else {
                    delete(part);  // ours, of a copy cut short
                    copy(tree, mods, part);
                    if (!part.renameTo(new File(game, "Mods"))) throw new IOException("rename");
                }
            } catch (Exception e) {  // no room, a card taken out, a provider's own
                failed = getString(R.string.failed) + "\n" + e.getMessage();
            }
            final String why = failed;
            copying = false;
            runOnUiThread(() -> {
                if (open == null) return;
                if (why == null) open.play();
                else {
                    open.text.setText(why);
                    open.button.setEnabled(true);
                }
            });
        }).start();
    }

    private Cursor children(Uri tree, String id) throws IOException {
        Cursor c = getContentResolver().query(DocumentsContract.buildChildDocumentsUriUsingTree(tree, id),
                new String[] {Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE}, null, null, null);
        if (c == null) throw new IOException(id);
        return c;
    }

    private String child(Uri tree, String id, String name) throws IOException {
        try (Cursor c = children(tree, id)) {
            while (c.moveToNext())
                if (name.equalsIgnoreCase(c.getString(1)) && Document.MIME_TYPE_DIR.equals(c.getString(2))) return c.getString(0);
        }
        return null;
    }

    private void copy(Uri tree, String id, File to) throws IOException {
        if (!to.isDirectory() && !to.mkdirs()) throw new IOException(to.getName());
        ContentResolver files = getContentResolver();
        byte[] block = new byte[1 << 20];
        try (Cursor c = children(tree, id)) {
            while (c.moveToNext()) {
                final String name = c.getString(1);
                if (name == null || name.contains("/") || name.equals("..") || name.equals(".")) continue;  // another app gives the names
                final File out = new File(to, name);
                if (Document.MIME_TYPE_DIR.equals(c.getString(2))) {
                    copy(tree, c.getString(0), out);
                    continue;
                }
                try (InputStream in = files.openInputStream(DocumentsContract.buildDocumentUriUsingTree(tree, c.getString(0))); OutputStream o = new FileOutputStream(out)) {
                    if (in == null) throw new IOException(name);
                    for (int n; (n = in.read(block)) > 0; ) {
                        o.write(block, 0, n);
                        copied += n;
                        if (copied - shown < 10 << 20) continue;
                        shown = copied;
                        final String now = getString(R.string.copying, copied >> 20);
                        runOnUiThread(() -> { if (open != null) open.text.setText(now); });
                    }
                }
            }
        }
    }

    private static void delete(File f) {
        File[] inside = f.listFiles();
        if (inside != null) for (File i : inside) delete(i);
        f.delete();
    }
}
