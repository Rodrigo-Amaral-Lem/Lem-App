// SPDX-License-Identifier: GPL-3.0-only
// Part of LEM. See the accompanying LICENSE for license terms and warranty disclaimer.

package pt.lem.app;

/** Runs on a normal JVM. The fake Android start can be denied or accepted asynchronously. */
public final class TransferFlowTest {
    private static int attempts;

    private static void require(boolean condition) {
        if (!condition) throw new AssertionError("Unexpected transfer service lifecycle");
    }

    public static void main(String[] args) {
        TransferFlow flow = new TransferFlow();
        flow.enable(() -> ++attempts > 1);
        flow.ensureStarted(false); // Lost activity visibility before Android accepted the start.
        require(flow.needed() && attempts == 1);
        flow.ensureStarted(false); // Activity visible again, upload still in progress.
        flow.ensureStarted(false); // A second resume before delivery cannot request another start.
        require(attempts == 2);
        flow.startDelivered();
        flow.ensureStarted(false); // Promotion refused, next resume can recover.
        require(attempts == 3);
        flow.startDelivered();
        flow.ensureStarted(true); // Active transfer needs no second service.
        require(attempts == 3);
        require(!flow.needsWakeLock(true));  // Resume must not extend an existing timer.
        require(flow.needsWakeLock(false));  // Still busy after the bounded lock expired.
        require(flow.needsPromotion(false, false));  // Demoted while the user was away.
        require(!flow.needsPromotion(true, false));
        require(flow.needsPromotion(true, true));  // Republish after a permission grant.
        flow.ensureStarted(false); // Service timed out, queue still busy on resume.
        require(attempts == 4);
        flow.disable();
        flow.startDelivered(); // The last file finished before Android delivered the start.
        flow.ensureStarted(false);
        require(!flow.needed() && attempts == 4);
        require(!flow.needsWakeLock(false));
        require(!flow.needsPromotion(false, true));
        System.out.println("PASS: transfer start refusal, resume, timeout and completion");
    }
}
