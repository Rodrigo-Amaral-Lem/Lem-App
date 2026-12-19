// SPDX-License-Identifier: GPL-3.0-only
// Part of LEM. See the accompanying LICENSE for license terms and warranty disclaimer.

package pt.lem.app;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;

/** Lifecycle state for normal camera -> explicit evidence picker, without media scanning. */
final class CameraFlow {
    static final int READY = 0, CAMERA = 1, PICKER = 2, CAPTURE = 3, FINISHED = 4;
    static final int NONE = 0, OPEN_CAMERA = 1, OPEN_PICKER = 2;
    int state = READY;
    boolean cameraLeft;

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
