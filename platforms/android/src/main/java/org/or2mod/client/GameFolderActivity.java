package org.or2mod.client;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.WindowManager;
import android.widget.*;
import java.io.File;
import java.io.IOException;
import java.util.concurrent.Executors;
import java.util.concurrent.ExecutorService;

public final class GameFolderActivity extends Activity {
    private static final int PICK_GAME = 41;
    private static final ExecutorService IMPORTS = Executors.newSingleThreadExecutor();
    private File root;
    private Button play, choose;
    private TextView status;
    private ProgressBar progress;
    private volatile Thread worker;
    private volatile boolean cancelled;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        root = getExternalFilesDir(null);
        LinearLayout panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setGravity(Gravity.CENTER);
        panel.setBackgroundColor(0xff101927);
        int pad = Math.round(20 * getResources().getDisplayMetrics().density);
        panel.setPadding(pad, pad, pad, pad);
        TextView title = new TextView(this);
        title.setText("OR2-Mod");
        title.setTextSize(28);
        title.setTextColor(0xffffffff);
        panel.addView(title);
        status = new TextView(this);
        status.setTextColor(0xffc7dbef);
        status.setGravity(Gravity.CENTER);
        status.setTextSize(16);
        status.setPadding(0, pad / 2, 0, pad / 2);
        status.setMaxLines(3);
        panel.addView(status);
        progress = new ProgressBar(this);
        panel.addView(progress);
        play = new Button(this);
        play.setText("Play");
        play.setOnClickListener(v -> {
            getPreferences(MODE_PRIVATE).edit().putLong("launch", System.currentTimeMillis()).apply();
            startActivity(new Intent(this, OutRunActivity.class));
            finish();
        });
        panel.addView(play);
        choose = new Button(this);
        panel.addView(choose);
        setContentView(panel);
        if (root == null) {
            status.setText("Storage unavailable. Reopen OR2-Mod when storage is ready.");
            panel.removeView(progress);
            panel.removeView(play);
            panel.removeView(choose);
            return;
        }
        try {
            GameImport.recover(root);
        } catch (IOException e) {
            status.setText("Unable to restore the previous installation. Check storage and reopen the app.");
            progress.setVisibility(ProgressBar.GONE);
            play.setVisibility(Button.GONE);
            choose.setVisibility(Button.GONE);
            return;
        }
        Button report = new Button(this);
        report.setText("Last game report");
        report.setOnClickListener(v -> showReport());
        panel.addView(report);
        showMenu(null);
    }

    private void showReport() {
        IMPORTS.execute(() -> {
            String report = readReport();
            runOnUiThread(() -> {
                if (isFinishing() || isDestroyed()) return;
                new AlertDialog.Builder(this).setTitle("Last game report")
                    .setMessage(report).setPositiveButton("Close", null)
                    .setNeutralButton("Copy", (dialog, which) -> {
                        getSystemService(android.content.ClipboardManager.class).setPrimaryClip(
                            android.content.ClipData.newPlainText("OR2 crash report", report));
                    }).show();
            });
        });
    }

    private String readReport() {
        long launch = getPreferences(MODE_PRIVATE).getLong("launch", 0);
        StringBuilder text = new StringBuilder();
        if (android.os.Build.VERSION.SDK_INT >= 30 && launch > 0) {
            android.app.ActivityManager manager = getSystemService(android.app.ActivityManager.class);
            for (android.app.ApplicationExitInfo exit : manager.getHistoricalProcessExitReasons(null, 0, 16)) {
                if (exit.getTimestamp() < launch) continue;
                if (exit.getReason() != android.app.ApplicationExitInfo.REASON_CRASH_NATIVE
                        && exit.getReason() != android.app.ApplicationExitInfo.REASON_CRASH
                        && exit.getReason() != android.app.ApplicationExitInfo.REASON_LOW_MEMORY
                        && exit.getReason() != android.app.ApplicationExitInfo.REASON_SIGNALED
                        && exit.getReason() != android.app.ApplicationExitInfo.REASON_ANR) continue;
                text.append("Android exit reason ").append(exit.getReason())
                    .append(", status ").append(exit.getStatus())
                    .append("\n").append(exit.getDescription())
                    .append("\nLast RSS ").append(exit.getRss() / 1024).append(" MiB\n");
                if (android.os.Build.VERSION.SDK_INT >= 31 &&
                        exit.getReason() == android.app.ApplicationExitInfo.REASON_CRASH_NATIVE) {
                    try (java.io.InputStream input = exit.getTraceInputStream()) {
                        if (input != null) text.append(NativeTrace.read(input));
                        else text.append("Android has no saved trace.\n");
                    } catch (IOException | RuntimeException ex) {
                        text.append("Could not read native trace.\n");
                    }
                }
                break;
            }
        }
        for (String name : new String[]{"crash.txt", "game-exit.txt"}) {
            File file = new File(root, name);
            if (launch == 0 || !file.isFile() || file.lastModified() < launch) continue;
            try (java.io.FileReader reader = new java.io.FileReader(file)) {
                char[] buf = new char[2048];
                int n = reader.read(buf);
                if (n > 0) text.append(buf, 0, n);
            } catch (IOException ignored) {
                text.append("Cannot read ").append(name).append("\n");
            }
        }
        if (text.length() == 0) text.append("No exit report recorded yet.");
        return text.toString();
    }

    private void showMenu(String message) {
        getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        boolean installed = GameImport.ready(new File(root, "pc"));
        progress.setVisibility(ProgressBar.GONE);
        play.setVisibility(installed ? Button.VISIBLE : Button.GONE);
        status.setText(message != null ? message : installed ? "Game files ready" :
            "Choose the extracted folder containing OR2006C2C.EXE inside Downloads.\nKeep enough free space for one copy of the game.");
        choose.setEnabled(true);
        choose.setText(installed ? "Change game folder" : "Select game folder");
        choose.setOnClickListener(v -> {
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE)
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            try {
                startActivityForResult(intent, PICK_GAME);
            } catch (android.content.ActivityNotFoundException e) {
                status.setText("Enable the Android Files app to select a folder.");
            }
        });
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != PICK_GAME || result != RESULT_OK || data == null || data.getData() == null) return;
        Uri tree = data.getData();
        if (!GameImport.ready(new File(root, "pc"))) {
            startImport(tree);
            return;
        }
        new AlertDialog.Builder(this).setTitle("Replace imported game files?")
            .setMessage("The new copy will replace the current game folder. Saves and the originals in Downloads stay in place.")
            .setNegativeButton("Cancel", null)
            .setPositiveButton("Import", (dialog, which) -> startImport(tree)).show();
    }

    private void startImport(Uri tree) {
        cancelled = false;
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        status.setText("Checking game folder…");
        progress.setVisibility(ProgressBar.VISIBLE);
        play.setVisibility(Button.GONE);
        choose.setText("Cancel import");
        choose.setOnClickListener(v -> {
            choose.setEnabled(false);
            status.setText("Cancelling…");
            cancelImport();
        });
        IMPORTS.execute(() -> {
            worker = Thread.currentThread();
            String result = "Import complete. Ready to play.";
            try {
                if (cancelled) throw new IOException("Cancelled");
                new GameImport(getContentResolver(), tree, text -> runOnUiThread(() -> {
                    if (!cancelled) status.setText(text);
                })).install(root);
            } catch (IOException | RuntimeException e) {
                result = cancelled ? "Import cancelled." : "Import failed. " + e.getMessage();
            } finally {
                worker = null;
                Thread.interrupted();
            }
            String message = result;
            runOnUiThread(() -> {
                if (!isFinishing() && !isDestroyed()) showMenu(message);
            });
        });
    }

    private void cancelImport() {
        cancelled = true;
        Thread thread = worker;
        if (thread != null) thread.interrupt();
    }

    @Override protected void onDestroy() {
        cancelImport();
        super.onDestroy();
    }
}
