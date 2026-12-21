// SPDX-License-Identifier: GPL-3.0-only
// Part of LEM. See the accompanying LICENSE for license terms and warranty disclaimer.

package pt.lem.app;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;

/** Lifecycle state for normal camera -> explicit evidence picker, without media scanning. */
final class CameraFlow {
    static final int READY = 0, CAMERA = 1, PICKER = 2, CAPTURE = 3, FINISHED = 4;
    static final int NONE = 0, OPEN_CAMERA = 1, OPEN_PICKER = 2;
    int state = READY;
    boolean cameraLeft;

    // Qt starts only one capture at a time. If the cache cannot accept the
    // result, the Android and Qt threads can still exchange it in this process.
    private static String undeliveredResult;

    static synchronized void publishResult(File cache, String result) {
        File temporary = new File(cache, "camera-result.tmp");
        try {
            try (FileOutputStream output = new FileOutputStream(temporary)) {
                output.write(result.getBytes(StandardCharsets.UTF_8));
                output.getFD().sync();
            }
            if (!temporary.renameTo(new File(cache, "camera-result.json")))
                throw new IOException("Camera result save failed");
        } catch (IOException | SecurityException error) {
            undeliveredResult = result;
            temporary.delete();
        }
    }

    static synchronized String takeUndeliveredResult() {
        String result = undeliveredResult;
        undeliveredResult = null;
        return result;
    }

    int resume() {
        if (state == READY) {
            state = CAMERA;
            return OPEN_CAMERA;
        }
        if (state == CAMERA && cameraLeft) {
            state = PICKER;
            return OPEN_PICKER;
        }
        return NONE;
    }

    void pause() { if (state == CAMERA) cameraLeft = true; }

    // A nonempty EXTRA_OUTPUT belongs to the fallback camera. The ordinary picker
    // returns a URI instead, even if a previous interrupted copy left bytes behind.
    static boolean needsProviderCopy(boolean fromPicker, File destination) {
        return fromPicker || destination.length() == 0;
    }

    /** The caller owns the stream. Publish only a complete private copy to Qt. */
    static void copySelection(InputStream input, File destination, long limitBytes) throws IOException {
        if (input == null)
            throw new IOException("No camera data");

        // Android may reclaim the cache directory while another app has focus.
        File directory = destination.getParentFile();
        Files.createDirectories(directory.toPath());
        File partial = new File(directory, destination.getName() + ".part");
        try {
            try (FileOutputStream output = new FileOutputStream(partial)) {
                byte[] buffer = new byte[65536];
                long total = 0;
                int count;
                while ((count = input.read(buffer)) != -1) {
                    total += count;
                    if (total > limitBytes)
                        throw new IOException("Evidence too large");
                    output.write(buffer, 0, count);
                }
                if (total == 0)
                    throw new IOException("Empty camera data");
                output.getFD().sync();
            }
            Files.move(partial.toPath(), destination.toPath(),
                       StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
        } finally {
            partial.delete();
        }
    }
}
