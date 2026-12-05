package com.ntrrecomp.engine;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.RandomAccessFile;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.Locale;

/**
 * Migrate: save states made with another ROM of the game (a patched or clean dump). A state loads only with the ROM it
 * was made with (its cart id: the header's game code, its CRC above; runtime savestate.cpp). Such a state opens with
 * that ROM, built beside the game in files/migrate/ (the quick TinyCC build), and the player saves in the game: the
 * in-game save is the same for every dump of a release, so it then plays with the current ROM. The ROM a new one
 * replaces is kept in files/rom/previous/ (named by SHA-1) for this. Same as the PC launcher's Migrate (main.cpp).
 */
final class Migrate {
    private Migrate() {}

    /** A save state slot made with another ROM. */
    static final class Foreign {
        final int slot, id;
        final String when;
        final long time;

        Foreign(int slot, int id, String when, long time) {
            this.slot = slot;
            this.id = id;
            this.when = when;
            this.time = time;
        }
    }

    static final int SLOTS = 12;

    static File previousDir(File files) { return new File(files, "rom/previous"); }

    static File module(File files, GameConfig cfg) { return new File(files, "migrate/" + cfg.moduleLibName); }

    /** The cart id this ROM's save states carry (0 when it cannot be read). */
    static int romId(File rom) {
        final byte[] h = read(rom, 0x160);
        if (h == null) return 0;
        return le32(h, 0x0C) ^ (((h[0x15E] & 0xFF) | ((h[0x15F] & 0xFF) << 8)) << 16);
    }

    /** The ROM's game code (4 ASCII chars), "" when it cannot be read. */
    static String gameCode(File rom) {
        final byte[] h = read(rom, 16);
        return h == null ? "" : new String(h, 12, 4, java.nio.charset.StandardCharsets.US_ASCII);
    }

    /** The cart id in a save state file's header (magic "NTRS", version, id), 0 when it is not a state. */
    static int stateId(File state) {
        final byte[] h = read(state, 12);
        return h != null && le32(h, 0) == 0x5354524E ? le32(h, 8) : 0;
    }

    /** The slots made with another ROM of this game than `current` (the low half of the id: the same game code
     *  start), newest first. */
    static List<Foreign> foreign(File files, File current) {
        final List<Foreign> out = new ArrayList<>();
        final int id = romId(current);
        if (id == 0) return out;
        for (int slot = 1; slot <= SLOTS; slot++) {
            final File state = new File(files, String.format(Locale.US, "states/slot-%02d.state", slot));
            final int s = stateId(state);
            if (s == 0 || s == id || ((s ^ id) & 0xFFFF) != 0) continue;
            String when = "saved";
            final byte[] t = read(new File(files, String.format(Locale.US, "states/slot-%02d.txt", slot)), -1);
            if (t != null) {
                final String line = new String(t, java.nio.charset.StandardCharsets.UTF_8).split("\n")[0].trim();
                if (!line.isEmpty()) when = line;
            }
            out.add(new Foreign(slot, s, when, state.lastModified()));
        }
        Collections.sort(out, (a, b) -> Long.compare(b.time, a.time));
        return out;
    }

    /** A kept ROM whose save states carry `id` (rom/previous/, or another file kept next to the ROM), or null. */
    static File romFor(File files, int id, File current) {
        final List<File> candidates = new ArrayList<>();
        for (File dir : new File[] {previousDir(files), new File(files, "rom")}) {
            final File[] kids = dir.listFiles();
            if (kids != null) for (File k : kids) if (k.isFile() && !k.equals(current)) candidates.add(k);
        }
        for (File f : candidates)
            if (f.length() > 0x160 && romId(f) == id) return f;
        return null;
    }

    /** Keeps a copy of `rom` in rom/previous/ (unless its SHA-1 is `skipSha1`: the ROM replacing it). */
    static void keepPrevious(File files, File rom, String skipSha1) throws IOException {
        if (!rom.isFile()) return;
        final String sha = sha1(rom);
        if (sha.equals(skipSha1)) return;
        final File dir = previousDir(files), to = new File(dir, sha + ".nds");
        //noinspection ResultOfMethodCallIgnored
        dir.mkdirs();
        if (to.isFile()) return;
        final File tmp = new File(to.getPath() + ".tmp");
        try (InputStream in = new FileInputStream(rom); java.io.OutputStream out = new java.io.FileOutputStream(tmp)) {
            final byte[] buf = new byte[1 << 16];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
        }
        if (!tmp.renameTo(to)) throw new IOException("cannot keep the previous ROM");
    }

    static String sha1(File f) throws IOException {
        try (InputStream in = new FileInputStream(f)) {
            final MessageDigest sha = MessageDigest.getInstance("SHA-1");
            final byte[] buf = new byte[1 << 16];
            int n;
            while ((n = in.read(buf)) > 0) sha.update(buf, 0, n);
            final StringBuilder hex = new StringBuilder();
            for (byte b : sha.digest()) hex.append(String.format(Locale.US, "%02x", b));
            return hex.toString();
        } catch (java.security.NoSuchAlgorithmException e) {
            throw new IOException(e);
        }
    }

    /** The first `n` bytes of `f` (n < 0: all of it, for small files), null when it is shorter or unreadable. */
    private static byte[] read(File f, int n) {
        try (RandomAccessFile r = new RandomAccessFile(f, "r")) {
            final int len = n < 0 ? (int) Math.min(r.length(), 4096) : n;
            if (r.length() < len) return null;
            final byte[] b = new byte[len];
            r.readFully(b);
            return b;
        } catch (IOException e) {
            return null;
        }
    }

    private static int le32(byte[] b, int at) {
        return (b[at] & 0xFF) | ((b[at + 1] & 0xFF) << 8) | ((b[at + 2] & 0xFF) << 16) | ((b[at + 3] & 0xFF) << 24);
    }
}
