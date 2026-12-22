package org.sanopendreas.game;

import android.content.ContentResolver;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import java.io.*;
import java.util.Locale;
import java.util.function.Consumer;

final class GameFiles {
    static boolean ready(File root) {
        return !new File(root, ".importing").exists()
            && new File(root, "data/script/main.scm").length() == 3079599
            && new File(root, "data/script/script.img").length() == 581632
            && new File(root, "models/gta3.img").length() > 0
            && new File(root, "anim/ped.ifp").length() > 0;
    }

    static void copy(ContentResolver resolver, Uri tree, File root, Consumer<String> progress) throws IOException {
        if (!root.isDirectory() && !root.mkdirs()) throw new IOException("Cannot create game folder");
        File marker = new File(root, ".importing");
        marker.createNewFile();
        visit(resolver, tree, DocumentsContract.getTreeDocumentId(tree), root, "", progress, new byte[262144]);
        if (!marker.delete() || !ready(root)) throw new IOException("Select the PC 1.0 folder containing data, anim and models.");
    }

    private static void visit(ContentResolver resolver, Uri tree, String id, File root, String prefix,
                              Consumer<String> progress, byte[] buffer) throws IOException {
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, id);
        String[] fields = {Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE};
        try (Cursor cursor = resolver.query(children, fields, null, null, null)) {
            if (cursor == null) throw new IOException("Cannot read " + prefix);
            while (cursor.moveToNext()) {
                String name = cursor.getString(1);
                if (name == null || name.isEmpty() || name.contains("/") || name.startsWith(".")) continue;
                String path = prefix + name;
                String lower = path.toLowerCase(Locale.ROOT);
                String child = cursor.getString(0);
                if (Document.MIME_TYPE_DIR.equals(cursor.getString(2))) {
                    if (lower.matches("anim|models|models/(generic|txd)|audio|audio/(config|sfx|streams)|text|movies|samp|data(/.*)?")
                            && path.length() < 200)
                        visit(resolver, tree, child, root, path + "/", progress, buffer);
                    continue;
                }
                if (!lower.matches("data/.*|anim/(anim.img|cuts.img|ped.ifp)|models/(cutscene.img|gta3.img|gta_int.img|player.img|particle.txd|fonts.txd|hud.txd|fronten2.txd|generic/vehicle.txd|txd/(loadscs|ld_.*).txd)|audio/(config/(eventvol.dat|banklkup.dat|pakfiles.dat)|sfx/(genrl|feet|pain_a|script)|streams/((ambience|aa|beats|cutscene)\\.dsst|1(7[5-9]|8[0-4])\\.dbet))|samp/samp.img|movies/logo.mpg|text/american.gxt")) continue;
                progress.accept(path);
                File out = new File(root, path);
                out.getParentFile().mkdirs();
                Uri source = DocumentsContract.buildDocumentUriUsingTree(tree, child);
                try (InputStream in = resolver.openInputStream(source); OutputStream dest = new FileOutputStream(out)) {
                    if (in == null) throw new IOException("Cannot open " + path);
                    int n;
                    while ((n = in.read(buffer)) != -1) dest.write(buffer, 0, n);
                }
            }
        }
    }
}
