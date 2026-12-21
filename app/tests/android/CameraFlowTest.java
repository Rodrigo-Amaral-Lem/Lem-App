// SPDX-License-Identifier: GPL-3.0-only
// Part of LEM. See the accompanying LICENSE for license terms and warranty disclaimer.

package pt.lem.app;

import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.util.Arrays;

/** Runs on a normal JVM; no Android services or media are accessed. */
public final class CameraFlowTest {
    private static void require(boolean condition) {
        if (!condition) throw new AssertionError("Unexpected camera lifecycle transition");
    }

    private static void interruptedSelection() throws IOException {
        File root = Files.createTempDirectory("lem-picker").toFile();
        File directory = new File(root, "camera");
        File destination = new File(directory, "capture-1.jpg");
        byte[] selected = {3, 5, 7};
        try {
            // The camera cache was reclaimed before the picker returned.
            CameraFlow.copySelection(new ByteArrayInputStream(selected), destination, selected.length);
            require(Arrays.equals(Files.readAllBytes(destination.toPath()), selected));
            require(!CameraFlow.needsProviderCopy(false, destination)); // Keep fallback camera output.

            Files.write(destination.toPath(), new byte[] {3});
            require(CameraFlow.needsProviderCopy(true, destination)); // A stale prefix is not a selection.
            CameraFlow.copySelection(new ByteArrayInputStream(selected), destination, selected.length);
            require(Arrays.equals(Files.readAllBytes(destination.toPath()), selected));

            try {
                CameraFlow.copySelection(new ByteArrayInputStream(new byte[65537]), destination, 65536);
                throw new AssertionError("Oversized copy accepted");
            } catch (IOException expected) {
                require(Arrays.equals(Files.readAllBytes(destination.toPath()), selected));
            }
        } finally {
            Files.deleteIfExists(destination.toPath());
            Files.deleteIfExists(directory.toPath()); // No partial copy should remain.
            Files.deleteIfExists(root.toPath());
        }
    }

    public static void main(String[] args) throws IOException {
        File cache = Files.createTempDirectory("lem-camera-result").toFile();
        File mailbox = new File(cache, "camera-result.json");
        try {
            // A directory in place of the mailbox forces an atomic rename failure.
            require(mailbox.mkdir());
            CameraFlow.publishResult(cache, "Ângela · ligação / field");
            require("Ângela · ligação / field".equals(CameraFlow.takeUndeliveredResult()));
            require(CameraFlow.takeUndeliveredResult() == null);
            require(mailbox.delete());
            CameraFlow.publishResult(cache, "next capture");
            require(CameraFlow.takeUndeliveredResult() == null);
            require("next capture".equals(Files.readString(mailbox.toPath())));
        } finally {
            Files.deleteIfExists(mailbox.toPath());
            Files.deleteIfExists(cache.toPath());
        }
        interruptedSelection();
        CameraFlow flow = new CameraFlow();
        require(flow.resume() == CameraFlow.OPEN_CAMERA);
        require(flow.resume() == CameraFlow.NONE); // No duplicate onResume launch.
        flow.pause();
        require(flow.resume() == CameraFlow.OPEN_PICKER);
        require(flow.resume() == CameraFlow.NONE);
        flow.pause();
        require(flow.resume() == CameraFlow.NONE); // Returning from picker does not relaunch.
        CameraFlow restored = new CameraFlow();
        restored.state = CameraFlow.CAMERA;
        restored.cameraLeft = true;
        require(restored.resume() == CameraFlow.OPEN_PICKER);
        restored.state = CameraFlow.PICKER;
        require(restored.resume() == CameraFlow.NONE);
        restored.state = CameraFlow.CAPTURE;
        restored.pause();
        require(restored.resume() == CameraFlow.NONE); // Capture fallback uses its result callback.
        restored.state = CameraFlow.FINISHED;
        restored.pause();
        require(restored.resume() == CameraFlow.NONE);
        System.out.println("PASS: camera/picker lifecycle, recreation, fallback, completion and interrupted selection");
    }
}
