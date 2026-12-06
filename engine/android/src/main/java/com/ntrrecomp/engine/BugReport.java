package com.ntrrecomp.engine;

import android.app.Activity;
import android.app.ActivityManager;
import android.content.ClipData;
import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.Build;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import android.util.DisplayMetrics;
import android.util.Log;
import android.widget.Toast;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileNotFoundException;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;
import java.util.Map;
import java.util.TreeMap;

/**
 * "Report a bug" (the launcher and the game's menu): one text file with what a report needs -- the app's version
 * and commit, the ROM's release code and SHA-1 (never the ROM), the phone, Android, GPU and driver, the settings, the
 * on-device game build's log and the end of the program's log (files/log.txt, frontend/src/log_file.cpp) -- handed
 * to the share sheet (email, Discord, Drive...). The file is served by {@link Files}, this app's own small provider.
 * The PC's is frontend/src/bug_report.cpp.
 */
final class BugReport {
    private BugReport() {}

    private static final long BUILD_LOG_MAX = 256 * 1024;

    /** A line of the on-device game build's output: to logcat and files/build-log.txt (for the report). */
    static void buildLog(Context c, String line) { buildLog(c, GameConfig.of(c), line); }

    static synchronized void buildLog(Context c, GameConfig cfg, String line) {
        Log.i(cfg.logTagOpt, line);
        final File files = GameRegistry.filesDir(c, cfg);
        //noinspection ResultOfMethodCallIgnored
        files.mkdirs();
        final File log = new File(files, "build-log.txt");
        if (log.length() > BUILD_LOG_MAX) {
            final File old = new File(files, "build-log.old.txt");
            //noinspection ResultOfMethodCallIgnored
            old.delete();
            //noinspection ResultOfMethodCallIgnored
            log.renameTo(old);
        }
        final String stamp = new SimpleDateFormat("yyyy-MM-dd HH:mm:ss ", Locale.US).format(new Date());
        try (FileOutputStream out = new FileOutputStream(log, true)) {
            out.write((stamp + line + "\n").getBytes(StandardCharsets.UTF_8));
        } catch (IOException ignored) {
            // (logcat still has it)
        }
    }

    /** Gathers the report (a moment: the ROM's SHA-1) and opens the share sheet with it. */
    static void share(Activity a) { share(a, GameConfig.of(a)); }

    static void share(Activity a, GameConfig cfg) {
        Toast.makeText(a, "Gathering the bug report\u2026", Toast.LENGTH_SHORT).show();
        new Thread(() -> {
            File report = null;
            String error = null;
            try {
                report = write(a, cfg);
            } catch (IOException e) {
                error = e.getMessage();
            }
            final File f = report;
            final String e = error;
            a.runOnUiThread(() -> {
                if (f == null) {
                    Toast.makeText(a, "Cannot write the bug report: " + e, Toast.LENGTH_LONG).show();
                    return;
                }
                final Uri uri = Uri.parse("content://" + a.getPackageName() + Files.SUFFIX + "/" + f.getName());
                final Intent send = new Intent(Intent.ACTION_SEND)
                        .setType("text/plain")
                        .putExtra(Intent.EXTRA_STREAM, uri)
                        .putExtra(Intent.EXTRA_SUBJECT, cfg.reportGameName + " bug report (" + cfg.versionLabel() + ")")
                        .putExtra(Intent.EXTRA_TEXT, "What happened (and what you were doing):\n\n\n"
                                + "Can you make it happen again?\n\n\n"
                                + "The attached " + f.getName() + " has the versions and logs. You can also post it "
                                + "on GitHub: " + cfg.issuesUrl)
                        .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
                send.setClipData(ClipData.newRawUri(f.getName(), uri));
                try {
                    a.startActivity(Intent.createChooser(send, "Send the bug report"));
                } catch (android.content.ActivityNotFoundException x) {
                    Toast.makeText(a, "No app to send it with", Toast.LENGTH_LONG).show();
                }
            });
        }).start();
    }

    /** cache/reports/bug-report-<date>.txt (the older ones are removed). */
    static File write(Context c) throws IOException { return write(c, GameConfig.of(c)); }

    static File write(Context c, GameConfig cfg) throws IOException {
        final StringBuilder out = new StringBuilder();
        final File files = GameRegistry.filesDir(c, cfg);
        out.append(cfg.reportGameName).append(" bug report\n");
        out.append("Written:  ").append(new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.US).format(new Date())).append('\n');
        out.append("App:      ").append(cfg.versionLabel()).append(", version code ").append(cfg.versionCode)
                .append(cfg.shell ? ", shell APK" : "").append(", ").append(c.getPackageName()).append('\n');
        out.append("ROM:      ").append(romLine(new File(files, cfg.romRelPath))).append('\n');
        out.append("Phone:    ").append(Build.MANUFACTURER).append(' ').append(Build.MODEL).append(" (")
                .append(Build.DEVICE).append(")");
        if (Build.VERSION.SDK_INT >= 31) out.append(", SoC ").append(Build.SOC_MANUFACTURER).append(' ').append(Build.SOC_MODEL);
        out.append('\n');
        out.append("Displays: ").append(DualDisplay.list(c)).append('\n');
        out.append("Android:  ").append(Build.VERSION.RELEASE).append(" (API ").append(Build.VERSION.SDK_INT).append("), ")
                .append(Build.SUPPORTED_ABIS.length > 0 ? Build.SUPPORTED_ABIS[0] : "?").append('\n');
        final ActivityManager am = (ActivityManager) c.getSystemService(Context.ACTIVITY_SERVICE);
        if (am != null) {
            final ActivityManager.MemoryInfo mem = new ActivityManager.MemoryInfo();
            am.getMemoryInfo(mem);
            out.append("Memory:   ").append(mem.totalMem >> 20).append(" MB, ").append(mem.availMem >> 20).append(" MB free\n");
        }
        final DisplayMetrics dm = c.getResources().getDisplayMetrics();
        out.append("Screen:   ").append(dm.widthPixels).append('x').append(dm.heightPixels).append(", ")
                .append(dm.densityDpi).append(" dpi\n");
        out.append("GPU:      ").append(firstLine(tail(new File(files, "gpu.txt"), 400), "(not known yet: start the game once)"))
                .append("  (OpenGL ES version, renderer)\n");
        final File module = new File(files, "game/" + cfg.moduleLibName);
        out.append("Game:     ").append(module.isFile() ? (module.length() >> 10) + " KB, "
                + new SimpleDateFormat("yyyy-MM-dd HH:mm", Locale.US).format(new Date(module.lastModified()))
                + ", " + firstLine(tail(new File(files, "game/optimised.txt"), 400), "quick compiler or built into the APK")
                : "not built").append('\n');

        final String screen = NtrGameActivity.screenLog();
        if (!screen.isEmpty()) section(out, "game screen (display, window, surface, system bars)", screen);
        section(out, "settings (" + cfg.prefsName + ")", prefs(c.getSharedPreferences(cfg.prefsName, Context.MODE_PRIVATE)));
        section(out, "settings.ini", tail(new File(files, "settings.ini"), 16 * 1024));
        section(out, "perf.txt (frame timing, one line a second, the last two minutes of play)",
                tail(new File(files, "perf.txt"), 40 * 1024));
        section(out, "build-log.txt (the game build on this phone)",
                tail(new File(files, "build-log.old.txt"), 8 * 1024) + tail(new File(files, "build-log.txt"), 32 * 1024));
        section(out, "log.txt (the end)",
                tailLines(tail(new File(files, "log.old.txt"), 96 * 1024) + tail(new File(files, "log.txt"), 96 * 1024), 96 * 1024));

        final File dir = new File(c.getCacheDir(), "reports");
        if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("cannot create " + dir);
        final File[] old = dir.listFiles();
        if (old != null) for (File f : old) //noinspection ResultOfMethodCallIgnored
            f.delete();
        final File report = new File(dir, "bug-report-" + new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(new Date()) + ".txt");
        try (FileOutputStream f = new FileOutputStream(report)) {
            f.write(out.toString().getBytes(StandardCharsets.UTF_8));
        }
        return report;
    }

    /** The ROM's release code (header 0x0C) and SHA-1. */
    static String romLine(File rom) {
        if (!rom.isFile()) return "none yet";
        try (InputStream in = new FileInputStream(rom)) {
            final MessageDigest sha1 = MessageDigest.getInstance("SHA-1");
            final byte[] buf = new byte[1 << 16];
            final byte[] head = new byte[16];
            int n, at = 0;
            while ((n = in.read(buf)) > 0) {
                for (int i = 0; i < n && at + i < 16; i++) head[at + i] = buf[i];
                at += n;
                sha1.update(buf, 0, n);
            }
            final StringBuilder hex = new StringBuilder();
            for (byte b : sha1.digest()) hex.append(String.format(Locale.US, "%02x", b & 0xFF));
            final String code = new String(head, 12, 4, StandardCharsets.US_ASCII);
            final String region = code.endsWith("E") ? "USA" : code.endsWith("P") ? "Europe" : code.endsWith("J") ? "Japan" : "?";
            return code + " (" + region + "), " + (rom.length() >> 20) + " MB, SHA-1 " + hex;
        } catch (IOException | java.security.NoSuchAlgorithmException e) {
            return "cannot read: " + e.getMessage();
        }
    }

    private static String prefs(SharedPreferences p) {
        final StringBuilder s = new StringBuilder();
        for (Map.Entry<String, ?> e : new TreeMap<>(p.getAll()).entrySet())
            s.append(e.getKey()).append(" = ").append(e.getValue()).append('\n');
        return s.toString();
    }

    private static void section(StringBuilder out, String name, String text) {
        out.append("\n==== ").append(name).append(" ====\n").append(text.isEmpty() ? "(none)\n" : text);
        if (!text.isEmpty() && text.charAt(text.length() - 1) != '\n') out.append('\n');
    }

    static String firstLine(String s, String none) {
        final String line = s.split("[\r\n]", 2)[0].trim();
        return line.isEmpty() ? none : line;
    }

    /** The last `max` bytes of a file ("" when there is none). */
    static String tail(File f, int max) {
        if (!f.isFile()) return "";
        try (RandomAccessFile r = new RandomAccessFile(f, "r")) {
            final long start = Math.max(0, r.length() - max);
            final byte[] b = new byte[(int) (r.length() - start)];
            r.seek(start);
            r.readFully(b);
            return (start > 0 ? "[...]\n" : "") + new String(b, StandardCharsets.UTF_8);
        } catch (IOException e) {
            return "(cannot read " + f.getName() + ": " + e.getMessage() + ")\n";
        }
    }

    /** The end of `s`, at most `max` characters, from a line start. */
    static String tailLines(String s, int max) {
        if (s.length() <= max) return s;
        final String t = s.substring(s.length() - max);
        final int nl = t.indexOf('\n');
        return "[...]\n" + (nl >= 0 ? t.substring(nl + 1) : t);
    }

    /**
     * The reports, for the app that the share sheet sends them to (read only, for the one it was granted): the
     * framework's FileProvider would need AndroidX, which this app does not use.
     */
    public static final class Files extends ContentProvider {
        static final String SUFFIX = ".reports";

        private File file(Uri uri) throws FileNotFoundException {
            final String name = uri.getLastPathSegment();
            if (name == null || !name.matches("bug-report-[0-9-]+\\.txt")) throw new FileNotFoundException(String.valueOf(uri));
            final File f = new File(new File(getContext().getCacheDir(), "reports"), name);
            if (!f.isFile()) throw new FileNotFoundException(name);
            return f;
        }

        @Override public boolean onCreate() { return true; }

        @Override public String getType(Uri uri) { return "text/plain"; }

        @Override public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
            if (!"r".equals(mode)) throw new FileNotFoundException("read only");
            return ParcelFileDescriptor.open(file(uri), ParcelFileDescriptor.MODE_READ_ONLY);
        }

        @Override public Cursor query(Uri uri, String[] projection, String selection, String[] args, String order) {
            final File f;
            try {
                f = file(uri);
            } catch (FileNotFoundException e) {
                return null;
            }
            final String[] cols = projection != null ? projection : new String[] {OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE};
            final Object[] row = new Object[cols.length];
            for (int i = 0; i < cols.length; i++)
                row[i] = OpenableColumns.DISPLAY_NAME.equals(cols[i]) ? f.getName()
                        : OpenableColumns.SIZE.equals(cols[i]) ? (Object) f.length() : null;
            final MatrixCursor cursor = new MatrixCursor(cols, 1);
            cursor.addRow(row);
            return cursor;
        }

        @Override public Uri insert(Uri uri, ContentValues values) { throw new UnsupportedOperationException(); }

        @Override public int delete(Uri uri, String selection, String[] args) { return 0; }

        @Override public int update(Uri uri, ContentValues values, String selection, String[] args) { return 0; }
    }
}
