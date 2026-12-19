// SPDX-License-Identifier: GPL-3.0-only
// Part of LEM. See the accompanying LICENSE for license terms and warranty disclaimer.

package pt.lem.app;

import java.util.function.BooleanSupplier;

/** Android main thread only. Keep the Qt queue separate from Android's pending service start. */
final class TransferFlow {
    private BooleanSupplier request;
    private boolean starting;

    void enable(BooleanSupplier startRequest) {
        request = startRequest;
    }

    boolean needed() {
        return request != null;
    }

    boolean needsWakeLock(boolean held) {
        return needed() && !held;
    }

    boolean needsPromotion(boolean foreground, boolean permissionJustGranted) {
        // Android may discard the notification shown before permission was granted.
        return needed() && (!foreground || permissionJustGranted);
    }

    void disable() {
        // A pending Android start still has to promote and then stop when delivered.
        request = null;
    }

    void ensureStarted(boolean running) {
        if (needed() && !running && !starting)
            starting = request.getAsBoolean();
    }

    void startDelivered() {
        starting = false;
    }
}
