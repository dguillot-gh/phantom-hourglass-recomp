package com.ntrrecomp.engine;

import android.content.ContentResolver;
import android.content.Context;
import android.content.pm.ProviderInfo;
import android.net.Uri;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.HashMap;
import java.util.Locale;
import java.util.Map;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import java.util.zip.ZipOutputStream;

/**
 * One-time non-destructive migration of saves, save states, and settings from standalone PH/ST apps
 * into the Phantom Tracks universal suite. Supports both the signature-permission ContentProvider
 * fast path (when signing keys match) and a user-initiated SAF .zip bundle fallback (never includes ROMs).
 */
final class SuiteImporter {
    private SuiteImporter() {}

    static final String MARKER = "imported.marker";

    static final class ImportResult {
        final boolean ok;
        final boolean keyMismatch;
        final int filesCopied;
        final boolean romCopied;
        final String message;

        ImportResult(boolean ok, boolean keyMismatch, int filesCopied, boolean romCopied, String message) {
            this.ok = ok;
            this.keyMismatch = keyMismatch;
            this.filesCopied = filesCopied;
            this.romCopied = romCopied;
            this.message = message;
        }
    }

    static boolean isImported(File gameFilesDir) {
        return new File(gameFilesDir, MARKER).isFile();
    }

    static String findLegacyAuthority(Context c, String gameId) {
        final String[] pkgs;
        if ("ph".equals(gameId)) {
            pkgs = new String[] {"com.phrecomp.ph", "com.phrecomp.ph.test"};
        } else if ("st".equals(gameId)) {
            pkgs = new String[] {"com.strecomp.st", "com.strecomp.st.test"};
        } else {
            return null;
        }
        for (String pkg : pkgs) {
            final String auth = pkg + LegacyExportProvider.SUFFIX;
            final ProviderInfo pi = c.getPackageManager().resolveContentProvider(auth, 0);
            if (pi != null) return auth;
        }
        return null;
    }

    /**
     * Exports saves/, states/, and prefsFile into a .zip bundle with a SHA-256 manifest.
     * Never includes rom/, game/, opt/, or migrate/.
     */
    static int exportBundle(File filesDir, File prefsFile, OutputStream out) throws IOException {
        final JSONArray manifestFiles = new JSONArray();
        int count = 0;
        try (ZipOutputStream zos = new ZipOutputStream(out)) {
            count += addDirToZip(zos, new File(filesDir, "saves"), "saves/", manifestFiles);
            count += addDirToZip(zos, new File(filesDir, "states"), "states/", manifestFiles);
            if (prefsFile != null && prefsFile.isFile()) {
                addFileToZip(zos, prefsFile, "shared_prefs/prefs.xml", manifestFiles);
                count++;
            }
            final JSONObject manifest = new JSONObject();
            try {
                manifest.put("version", 1);
                manifest.put("files", manifestFiles);
            } catch (Exception e) {
                throw new IOException(e);
            }
            zos.putNextEntry(new ZipEntry("manifest.json"));
            zos.write(manifest.toString().getBytes(StandardCharsets.UTF_8));
            zos.closeEntry();
        }
        return count;
    }

    /** Imports a SAF .zip bundle atomically into targetFilesDir (saves/, states/) and targetPrefsFile. */
    static ImportResult importBundle(InputStream in, File targetFilesDir, File targetPrefsFile) throws IOException {
        final File stage = new File(targetFilesDir, "migrate_stage");
        GameBuilder.deleteTree(stage);
        //noinspection ResultOfMethodCallIgnored
        stage.mkdirs();

        final Map<String, String> actualHashes = new HashMap<>();
        final Map<String, Long> actualSizes = new HashMap<>();
        String manifestJson = null;

        try (ZipInputStream zis = new ZipInputStream(in)) {
            ZipEntry entry;
            while ((entry = zis.getNextEntry()) != null) {
                if (entry.isDirectory()) continue;
                final String name = entry.getName();
                if ("manifest.json".equals(name)) {
                    manifestJson = new String(readAll(zis), StandardCharsets.UTF_8);
                    continue;
                }
                if (!isAllowedBundlePath(name)) continue;
                final File dst = new File(stage, name);
                //noinspection ResultOfMethodCallIgnored
                dst.getParentFile().mkdirs();
                final String hash = copyAndHash(zis, dst);
                actualHashes.put(name, hash);
                actualSizes.put(name, dst.length());
            }
        }

        if (manifestJson == null) {
            GameBuilder.deleteTree(stage);
            return new ImportResult(false, false, 0, false, "Invalid save bundle (missing manifest.json).");
        }

        int verified = 0;
        try {
            final JSONObject root = new JSONObject(manifestJson);
            final JSONArray files = root.getJSONArray("files");
            for (int i = 0; i < files.length(); i++) {
                final JSONObject item = files.getJSONObject(i);
                final String path = item.getString("path");
                if (!isAllowedBundlePath(path)) continue;
                final String expectedSha = item.getString("sha256");
                final long expectedSize = item.getLong("size");
                if (!expectedSha.equals(actualHashes.get(path)) || Long.valueOf(expectedSize) != actualSizes.get(path).longValue()) {
                    GameBuilder.deleteTree(stage);
                    return new ImportResult(false, false, 0, false, "Checksum mismatch for " + path);
                }
                verified++;
            }
        } catch (Exception e) {
            GameBuilder.deleteTree(stage);
            return new ImportResult(false, false, 0, false, "Corrupt bundle manifest: " + e.getMessage());
        }

        commitStage(stage, targetFilesDir, targetPrefsFile);
        GameBuilder.deleteTree(stage);
        writeMarker(targetFilesDir);
        return new ImportResult(true, false, verified, false, "Imported " + verified + " files.");
    }

    static ImportResult importFromProvider(Context c, String authority, File targetFilesDir, File targetPrefsFile) {
        final ContentResolver cr = c.getContentResolver();
        final File stage = new File(targetFilesDir, "migrate_stage");
        GameBuilder.deleteTree(stage);
        //noinspection ResultOfMethodCallIgnored
        stage.mkdirs();

        try {
            final Uri manifestUri = Uri.parse("content://" + authority + "/manifest");
            final String json;
            try (InputStream in = cr.openInputStream(manifestUri)) {
                if (in == null) return new ImportResult(false, false, 0, false, "Cannot read standalone manifest.");
                json = new String(readAll(in), StandardCharsets.UTF_8);
            }
            final JSONObject root = new JSONObject(json);
            final JSONArray files = root.getJSONArray("files");
            int copied = 0;
            boolean romCopied = false;
            for (int i = 0; i < files.length(); i++) {
                final JSONObject item = files.getJSONObject(i);
                final String path = item.getString("path");
                if (!isAllowedProviderPath(path)) continue;
                final String expectedSha = item.getString("sha256");
                final File dst = new File(stage, path);
                //noinspection ResultOfMethodCallIgnored
                dst.getParentFile().mkdirs();
                try (InputStream fin = cr.openInputStream(Uri.parse("content://" + authority + "/file/" + path))) {
                    if (fin == null) throw new IOException("Missing " + path);
                    final String got = copyAndHash(fin, dst);
                    if (!expectedSha.equals(got)) throw new IOException("SHA-256 mismatch for " + path);
                }
                if (path.startsWith("rom/")) romCopied = true;
                copied++;
            }
            commitStage(stage, targetFilesDir, targetPrefsFile);
            GameBuilder.deleteTree(stage);
            writeMarker(targetFilesDir);
            return new ImportResult(true, false, copied, romCopied, "Imported " + copied + " files from standalone app.");
        } catch (SecurityException se) {
            GameBuilder.deleteTree(stage);
            return new ImportResult(false, true, 0, false, "Signing keys differ; use Export/Import bundle (.zip).");
        } catch (Exception e) {
            GameBuilder.deleteTree(stage);
            return new ImportResult(false, false, 0, false, "Migration failed: " + e.getMessage());
        }
    }

    private static boolean isAllowedBundlePath(String path) {
        if (path == null || path.contains("..") || path.startsWith("/")) return false;
        return path.startsWith("saves/") || path.startsWith("states/") || "shared_prefs/prefs.xml".equals(path);
    }

    private static boolean isAllowedProviderPath(String path) {
        return isAllowedBundlePath(path) || (path != null && !path.contains("..") && path.startsWith("rom/"));
    }

    private static void commitStage(File stage, File targetFilesDir, File targetPrefsFile) throws IOException {
        for (String sub : new String[] {"saves", "states", "rom"}) {
            final File srcDir = new File(stage, sub);
            if (srcDir.isDirectory()) copyDir(srcDir, new File(targetFilesDir, sub));
        }
        final File srcPrefs = new File(stage, "shared_prefs/prefs.xml");
        if (srcPrefs.isFile() && targetPrefsFile != null) {
            //noinspection ResultOfMethodCallIgnored
            targetPrefsFile.getParentFile().mkdirs();
            copyFile(srcPrefs, targetPrefsFile);
        }
    }

    private static void writeMarker(File targetFilesDir) throws IOException {
        //noinspection ResultOfMethodCallIgnored
        targetFilesDir.mkdirs();
        try (FileOutputStream out = new FileOutputStream(new File(targetFilesDir, MARKER))) {
            out.write("1\n".getBytes(StandardCharsets.UTF_8));
        }
    }

    private static int addDirToZip(ZipOutputStream zos, File dir, String prefix, JSONArray manifest) throws IOException {
        final File[] kids = dir.listFiles();
        if (kids == null) return 0;
        int n = 0;
        for (File k : kids) {
            if (k.isFile() && !k.getName().endsWith(".tmp")) {
                addFileToZip(zos, k, prefix + k.getName(), manifest);
                n++;
            }
        }
        return n;
    }

    private static void addFileToZip(ZipOutputStream zos, File f, String entryPath, JSONArray manifest) throws IOException {
        zos.putNextEntry(new ZipEntry(entryPath));
        final MessageDigest md;
        try {
            md = MessageDigest.getInstance("SHA-256");
        } catch (Exception e) {
            throw new IOException(e);
        }
        try (FileInputStream in = new FileInputStream(f)) {
            final byte[] buf = new byte[1 << 16];
            int n;
            while ((n = in.read(buf)) > 0) {
                zos.write(buf, 0, n);
                md.update(buf, 0, n);
            }
        }
        zos.closeEntry();
        try {
            final JSONObject o = new JSONObject();
            o.put("path", entryPath);
            o.put("size", f.length());
            o.put("sha256", toHex(md.digest()));
            manifest.put(o);
        } catch (Exception e) {
            throw new IOException(e);
        }
    }

    private static String copyAndHash(InputStream in, File dst) throws IOException {
        final MessageDigest md;
        try {
            md = MessageDigest.getInstance("SHA-256");
        } catch (Exception e) {
            throw new IOException(e);
        }
        try (FileOutputStream out = new FileOutputStream(dst)) {
            final byte[] buf = new byte[1 << 16];
            int n;
            while ((n = in.read(buf)) > 0) {
                out.write(buf, 0, n);
                md.update(buf, 0, n);
            }
        }
        return toHex(md.digest());
    }

    private static void copyDir(File src, File dst) throws IOException {
        //noinspection ResultOfMethodCallIgnored
        dst.mkdirs();
        final File[] kids = src.listFiles();
        if (kids == null) return;
        for (File k : kids) {
            if (k.isFile()) copyFile(k, new File(dst, k.getName()));
        }
    }

    private static void copyFile(File src, File dst) throws IOException {
        final File tmp = new File(dst.getPath() + ".tmp");
        try (FileInputStream in = new FileInputStream(src); FileOutputStream out = new FileOutputStream(tmp)) {
            final byte[] buf = new byte[1 << 16];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
        }
        if (dst.exists() && !dst.delete()) throw new IOException("Cannot replace " + dst);
        if (!tmp.renameTo(dst)) throw new IOException("Cannot write " + dst);
    }

    private static byte[] readAll(InputStream in) throws IOException {
        final ByteArrayOutputStream bos = new ByteArrayOutputStream();
        final byte[] buf = new byte[8192];
        int n;
        while ((n = in.read(buf)) > 0) bos.write(buf, 0, n);
        return bos.toByteArray();
    }

    private static String toHex(byte[] bytes) {
        final StringBuilder hex = new StringBuilder();
        for (byte b : bytes) hex.append(String.format(Locale.US, "%02x", b));
        return hex.toString();
    }
}
