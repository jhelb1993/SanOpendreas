package org.sanopendreas.game;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.view.Gravity;
import android.widget.*;
import java.io.File;

public final class Launcher extends Activity {
    private File root;
    private TextView status;
    private Button choose;

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        File files = getExternalFilesDir(null);
        if (files == null) {
            Toast.makeText(this, "Game storage unavailable", Toast.LENGTH_LONG).show();
            finish();
            return;
        }
        root = new File(files, "game");
        if (GameFiles.ready(root)) {
            play();
            return;
        }
        LinearLayout panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setGravity(Gravity.CENTER);
        panel.setBackgroundColor(0xff101b26);
        TextView title = new TextView(this);
        title.setText("SanOpendreas");
        title.setTextSize(32);
        title.setTextColor(0xffffc670);
        panel.addView(title);
        status = new TextView(this);
        status.setText("Choose your San Andreas PC 1.0 folder.\nThe game will copy about 1.6 GB to app storage.");
        status.setGravity(Gravity.CENTER);
        status.setPadding(32,24,32,24);
        panel.addView(status);
        choose = new Button(this);
        choose.setText("Choose game folder");
        choose.setOnClickListener(v -> startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), 1));
        panel.addView(choose);
        setContentView(panel);
    }

    private void play() {
        startActivity(new Intent(this, Game.class));
        finish();
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != 1 || result != RESULT_OK || data == null || data.getData() == null) return;
        choose.setEnabled(false);
        status.setText("Checking game files...");
        new Thread(() -> {
            try {
                GameFiles.copy(getContentResolver(), data.getData(), root,
                    name -> runOnUiThread(() -> status.setText("Copying " + name)));
                runOnUiThread(() -> { if (!isFinishing() && !isDestroyed()) play(); });
            } catch (Exception e) {
                runOnUiThread(() -> {
                    status.setText("Import failed. " + e.getMessage());
                    choose.setEnabled(true);
                });
            }
        }, "GameImport").start();
    }
}
