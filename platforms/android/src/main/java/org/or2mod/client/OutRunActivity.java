package org.or2mod.client;

import android.os.Bundle;
import android.view.KeyEvent;
import android.view.WindowManager;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import org.libsdl.app.SDLActivity;

// SDL owns the surface and game thread. Touch and pack transfers are adapted from dmillerzx.
public final class OutRunActivity extends SDLActivity {
    private TouchOverlay mTouchOverlay;
    static native void nativeSetTouch(long mask);
    private static native boolean nativeHttpChunk(byte[] data, int len, long total);

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        mTouchOverlay = TouchOverlay.attach(this);
    }

    @Override
    protected void onPause() {
        if (mTouchOverlay != null) mTouchOverlay.releaseInput();
        super.onPause();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (mTouchOverlay != null) mTouchOverlay.refreshVisibility();
    }

    @Override
    protected void onDestroy() {
        if (mTouchOverlay != null) mTouchOverlay.detach();
        mTouchOverlay = null;
        super.onDestroy();
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        final TouchOverlay o = mTouchOverlay;
        if (o != null) {
            final int k = e.getKeyCode();
            final boolean down = e.getAction() == KeyEvent.ACTION_DOWN && e.getRepeatCount() == 0;
            if (o.isQuitShowing()) {
                if (down) {
                    if (k == KeyEvent.KEYCODE_BUTTON_A || k == KeyEvent.KEYCODE_DPAD_CENTER
                            || k == KeyEvent.KEYCODE_ENTER) {
                        o.confirmQuit();
                    } else if (k == KeyEvent.KEYCODE_BUTTON_B || k == KeyEvent.KEYCODE_BACK) {
                        o.hideQuit();
                    }
                }
                return true;
            }
            if (o.isEditMode()) {
                if (down && (k == KeyEvent.KEYCODE_BACK || k == KeyEvent.KEYCODE_BUTTON_B)) {
                    o.exitEditMode(false);
                }
                return true;
            }
            if (k == KeyEvent.KEYCODE_BACK) {
                if (down) o.showQuit();
                return true;
            }
            if (k == KeyEvent.KEYCODE_BUTTON_SELECT && e.getAction() == KeyEvent.ACTION_DOWN
                    && e.getRepeatCount() == 1) {
                o.showQuit();
            }
        }
        return super.dispatchKeyEvent(e);
    }

    private static String httpGet(String urlStr) {
        if (urlStr == null || urlStr.isEmpty()) {
            return "empty URL";
        }
        String current = urlStr;
        for (int hop = 0; hop <= 10; ++hop) {
            HttpURLConnection conn = null;
            try {
                URL url = new URL(current);
                if (!"https".equalsIgnoreCase(url.getProtocol())) return "HTTPS required";
                conn = (HttpURLConnection) url.openConnection();
                conn.setRequestMethod("GET");
                conn.setInstanceFollowRedirects(false);
                conn.setConnectTimeout(15000);
                conn.setReadTimeout(60000);
                conn.setRequestProperty("User-Agent", "OR2-Mod");
                conn.setRequestProperty("Accept-Encoding", "identity");

                int code = conn.getResponseCode();
                if (code == HttpURLConnection.HTTP_MOVED_PERM
                        || code == HttpURLConnection.HTTP_MOVED_TEMP
                        || code == HttpURLConnection.HTTP_SEE_OTHER
                        || code == 307 || code == 308) {
                    String loc = conn.getHeaderField("Location");
                    if (loc == null || loc.isEmpty()) {
                        return "HTTP " + code + " without Location";
                    }
                    current = new URL(url, loc).toString();
                    continue;
                }
                if (code != HttpURLConnection.HTTP_OK) {
                    return "HTTP " + code;
                }

                long total = conn.getContentLengthLong();
                if (total < 0) {
                    total = 0;
                }
                byte[] buf = new byte[65536];
                try (InputStream in = conn.getInputStream()) {
                    int n;
                    while ((n = in.read(buf)) >= 0) {
                        if (n == 0) {
                            continue;
                        }
                        if (!nativeHttpChunk(buf, n, total)) {
                            return "stopped";
                        }
                    }
                }
                return null;
            } catch (Exception e) {
                String msg = e.getMessage();
                return (msg != null && !msg.isEmpty())
                        ? (e.getClass().getSimpleName() + ": " + msg)
                        : e.getClass().getSimpleName();
            } finally {
                if (conn != null) {
                    conn.disconnect();
                }
            }
        }
        return "too many redirects";
    }
}
