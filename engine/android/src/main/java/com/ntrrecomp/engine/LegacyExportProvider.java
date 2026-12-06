package com.ntrrecomp.engine;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileNotFoundException;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * Signature-permission-protected read-only ContentProvider exposed by standalone PH/ST apps so the
 * Phantom Tracks suite can copy saves, save states, settings, and optionally the ROM directly without
 * touching shared storage. Never deletes or modifies source files.
 */
public final class LegacyExportProvider extends ContentProvider {
    static final String SUFFIX = ".migrate";

    @Override
    public boolean onCreate() {
        return true;
    }

    @Override
    public String getType(Uri uri) {
        final String path = uri.getPath();
        return "/manifest".equals(path) ? "application/json" : "application/octet-stream";
    }

    @Override
    public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        if (!"r".equals(mode)) throw new SecurityException("Read-only provider");
        if (getContext() == null) throw new FileNotFoundException("No context");
        final String path = uri.getPath();
        if (path == null) throw new FileNotFoundException("Empty path");

        if ("/manifest".equals(path)) {
            try {
                final File tmp = new File(getContext().getCacheDir(), "migrate-manifest.json");
                final byte[] json = buildManifest().toString().getBytes(StandardCharsets.UTF_8);
                try (FileOutputStream out = new FileOutputStream(tmp)) {
                    out.write(json);
                }
                return ParcelFileDescriptor.open(tmp, ParcelFileDescriptor.MODE_READ_ONLY);
            } catch (Exception e) {
                throw new FileNotFoundException("Manifest failed: " + e.getMessage());
            }
        }

        if (path.startsWith("/file/")) {
            final String rel = path.substring("/file/".length());
            final File target = resolveAllowed(rel);
            if (target == null || !target.isFile()) throw new FileNotFoundException(rel);
            return ParcelFileDescriptor.open(target, ParcelFileDescriptor.MODE_READ_ONLY);
        }

        throw new FileNotFoundException(path);
    }

    private File resolveAllowed(String rel) {
        if (rel == null || rel.isEmpty() || rel.contains("..") || rel.startsWith("/")) return null;
        final File files = getContext().getFilesDir();
        if (rel.startsWith("saves/") || rel.startsWith("states/") || rel.startsWith("rom/")) {
            return new File(files, rel);
        }
        if ("shared_prefs/prefs.xml".equals(rel)) {
            final GameConfig cfg = GameConfig.of(getContext());
            return new File(getContext().getApplicationInfo().dataDir + "/shared_prefs", cfg.prefsName + ".xml");
        }
        return null;
    }

    private JSONObject buildManifest() throws Exception {
        final GameConfig cfg = GameConfig.of(getContext());
        final File files = getContext().getFilesDir();
        final List<FileEntry> entries = new ArrayList<>();
        collectDir(new File(files, "saves"), "saves/", entries);
        collectDir(new File(files, "states"), "states/", entries);
        collectDir(new File(files, "rom"), "rom/", entries);
        final File prefs = new File(getContext().getApplicationInfo().dataDir + "/shared_prefs", cfg.prefsName + ".xml");
        if (prefs.isFile()) entries.add(new FileEntry("shared_prefs/prefs.xml", prefs));

        final JSONArray arr = new JSONArray();
        for (FileEntry e : entries) {
            final JSONObject o = new JSONObject();
            o.put("path", e.relPath);
            o.put("size", e.file.length());
            o.put("sha256", sha256(e.file));
            arr.put(o);
        }
        final JSONObject root = new JSONObject();
        root.put("version", 1);
        root.put("game", cfg.shortTitle);
        root.put("files", arr);
        return root;
    }

    private static void collectDir(File dir, String prefix, List<FileEntry> out) {
        final File[] kids = dir.listFiles();
        if (kids == null) return;
        for (File k : kids) {
            if (k.isFile() && !k.getName().endsWith(".tmp")) {
                out.add(new FileEntry(prefix + k.getName(), k));
            }
        }
    }

    private static String sha256(File f) throws Exception {
        final MessageDigest md = MessageDigest.getInstance("SHA-256");
        try (FileInputStream in = new FileInputStream(f)) {
            final byte[] buf = new byte[1 << 16];
            int n;
            while ((n = in.read(buf)) > 0) md.update(buf, 0, n);
        }
        final StringBuilder hex = new StringBuilder();
        for (byte b : md.digest()) hex.append(String.format(Locale.US, "%02x", b));
        return hex.toString();
    }

    private static final class FileEntry {
        final String relPath;
        final File file;

        FileEntry(String relPath, File file) {
            this.relPath = relPath;
            this.file = file;
        }
    }

    @Override public Cursor query(Uri u, String[] p, String s, String[] sa, String so) { return null; }
    @Override public Uri insert(Uri u, ContentValues v) { return null; }
    @Override public int delete(Uri u, String s, String[] sa) { return 0; }
    @Override public int update(Uri u, ContentValues v, String s, String[] sa) { return 0; }
}
