// SPDX-License-Identifier: GPL-3.0-only
package pt.lem.app;

/** Run with WorkOrderDelivery.java on a standard JVM. */
public final class WorkOrderDeliveryTest {
    public static void main(String[] args) {
        int[] posted = {0};
        Runnable notifyUser = () -> ++posted[0];
        WorkOrderDelivery previous = new WorkOrderDelivery();
        WorkOrderDelivery.invalidateSession();
        WorkOrderDelivery current = new WorkOrderDelivery();
        if (previous.post(notifyUser))
            throw new AssertionError("Previous session received a notice after logout");

        Thread.currentThread().interrupt();
        if (current.post(notifyUser) || !Thread.interrupted())
            throw new AssertionError("Stopped job posted a notice or swallowed cancellation");
        if (!new WorkOrderDelivery().post(notifyUser) || posted[0] != 1)
            throw new AssertionError("Fresh retry should deliver one notice");
        System.out.println("PASS interrupted and signed-out work order deliveries");
    }
}
