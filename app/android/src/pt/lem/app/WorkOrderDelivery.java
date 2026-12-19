// SPDX-License-Identifier: GPL-3.0-only
package pt.lem.app;

/** A poll can outlive its session or be stopped while preparing a notification. */
final class WorkOrderDelivery {
    private static long generation;
    private final long session;

    WorkOrderDelivery() {
        synchronized (WorkOrderDelivery.class) {
            session = generation;
        }
    }

    static synchronized void invalidateSession() {
        ++generation;
    }

    boolean post(Runnable notifyUser) {
        // Order the final post against logout's removal of existing notifications.
        // Leave network requests, including the receipt, outside this short section.
        synchronized (WorkOrderDelivery.class) {
            if (session != generation || Thread.currentThread().isInterrupted()) return false;
            notifyUser.run();
            return true;
        }
    }
}
