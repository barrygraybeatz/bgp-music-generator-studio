package com.bgp.hitmaker.gcloud;

import android.content.Context;
import java.io.BufferedInputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Comparator;
import java.util.List;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

final class FactoryContent {
    private FactoryContent() {}

    static File install(Context context) throws IOException {
        final File root = new File(context.getFilesDir(), "Factory Content");
        if (new File(root, ".complete").isFile()) return root;
        final File staging = new File(context.getFilesDir(), "factory-staging");
        erase(staging);
        if (!staging.mkdirs()) throw new IOException("Can't prepare the sounds folder.");
        final String allowed = staging.getCanonicalPath() + File.separator;
        long total = 0;
        try (ZipInputStream zip = new ZipInputStream(new BufferedInputStream(context.getAssets().open("factory-content.zip")))) {
            byte[] buffer = new byte[65536];
            for (ZipEntry entry; (entry = zip.getNextEntry()) != null;) {
                final File file = new File(staging, entry.getName());
                if (!file.getCanonicalPath().startsWith(allowed)) throw new IOException("Invalid factory archive path.");
                if (entry.isDirectory()) {
                    if (!file.isDirectory() && !file.mkdirs()) throw new IOException("Can't create a sounds folder.");
                    continue;
                }
                final File parent = file.getParentFile();
                if (parent == null || (!parent.isDirectory() && !parent.mkdirs())) throw new IOException("Can't create a sounds folder.");
                try (FileOutputStream out = new FileOutputStream(file)) {
                    for (int read; (read = zip.read(buffer)) != -1;) {
                        total += read;
                        if (total > 1024L * 1024 * 1024) throw new IOException("Invalid factory archive size.");
                        out.write(buffer, 0, read);
                    }
                }
            }
            if (!new File(staging, "Sounds").isDirectory() || !new File(staging, "Presets").isDirectory()
                    || !new File(staging, "MIDIs").isDirectory()) throw new IOException("Factory sounds, MIDI, or presets are missing.");
            if (!new File(staging, ".complete").createNewFile() || !staging.renameTo(root)) {
                throw new IOException("Can't activate the factory library.");
            }
        } catch (IOException error) {
            erase(staging);
            throw error;
        }
        return root;
    }

    static List<File> kits(File root) {
        final ArrayList<File> result = new ArrayList<>();
        for (File group : children(new File(root, "Sounds"))) {
            if (!group.isDirectory()) continue;
            for (File kit : children(group)) {
                if (kit.isDirectory() && Arrays.stream(children(kit)).anyMatch(file ->
                        file.getName().startsWith("01 ") && file.getName().endsWith(".wav"))) result.add(kit);
            }
        }
        return result;
    }

    static File[] children(File folder) {
        final File[] children = folder.listFiles();
        if (children == null) return new File[0];
        Arrays.sort(children, Comparator.comparing(File::getName, String.CASE_INSENSITIVE_ORDER));
        return children;
    }

    private static void erase(File file) {
        for (File child : children(file)) erase(child);
        file.delete();
    }
}
