// SPDX-License-Identifier: GPL-3.0-only
package pt.lem.app;

import android.app.Notification;
import android.app.Activity;
import android.Manifest;
import android.content.pm.PackageManager;
import android.os.Build;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.os.PowerManager;
import android.util.Log;

/** Protect a transfer started while the activity is visible, until the Qt queue drains. */
public final class TransferService extends Service {
    private static final String CHANNEL = "lem-transfers";
    private static final Handler main = new Handler(Looper.getMainLooper());
    private static final TransferFlow transfers = new TransferFlow();
    private static TransferService promoted;
    private PowerManager.WakeLock wakeLock;
    private Notification transferNotification;
    private boolean awaitingNotificationPermission;

    public static void permissionChanged() {
        main.post(() -> {
            // Qt calls this whenever the activity returns with an active transfer.
            // Android may have refused or timed out the previous service.
            transfers.ensureStarted(promoted != null);
            TransferService service = promoted;
            if (service == null || !transfers.needed()) return;
            // Battery restrictions can demote a live service after Home without
            // calling onDestroy. Only request promotion again on a visible return.
            // The manifest declares dataSync, so an active service has a type.
            boolean foreground = Build.VERSION.SDK_INT < 29 || service.getForegroundServiceType() != 0;
            boolean permissionGranted = service.awaitingNotificationPermission &&
                service.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)
                    == PackageManager.PERMISSION_GRANTED;
            if (transfers.needsPromotion(foreground, permissionGranted)) {
                if (!service.promote(service.transferNotification)) return;
                if (permissionGranted) service.awaitingNotificationPermission = false;
            }
            service.ensureWakeLock();
        });
    }

    public static void offerNotification(Context context) {
        if (Build.VERSION.SDK_INT < 33 || !(context instanceof Activity)) return;
        main.post(() -> {
            Activity activity = (Activity) context;
            if (activity.isFinishing() || activity.isDestroyed() ||
                activity.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)
                    == PackageManager.PERMISSION_GRANTED) return;
            // A declined notification does not prevent the download. Offer it
            // once. Later changes belong to the application's system settings.
            android.content.SharedPreferences prefs =
                activity.getSharedPreferences("transfers", MODE_PRIVATE);
            if (prefs.getBoolean("offered", false)) return;
            prefs.edit().putBoolean("offered", true).apply();
            activity.requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS}, 2702);
        });
    }

    public static void setNeeded(Context context, boolean needed) {
        main.post(() -> {
            if (needed) {
                // A long transfer can outlive the activity that requested it.
                Context application = context.getApplicationContext();
                transfers.enable(() -> {
                    try {
                        return application.startForegroundService(
                            new Intent(application, TransferService.class)) != null;
                    } catch (IllegalStateException | SecurityException error) {
                        Log.w("Lem", "Android não autorizou o serviço de transferência.", error);
                        return false;
                    }
                });
                transfers.ensureStarted(promoted != null);
            } else {
                transfers.disable();
                if (promoted != null) {
                    promoted.stopSelf();
                    promoted = null;
                }
            }
        });
    }

    private boolean promote(Notification notice) {
        try {
            startForeground(2702, notice);
            return true;
        } catch (IllegalStateException | SecurityException error) {
            // Visibility can change between requesting and promoting the service.
            Log.w("Lem", "Android não autorizou o serviço de transferência.", error);
            return false;
        }
    }

    @Override public int onStartCommand(Intent intent, int flags, int startId) {
        transfers.startDelivered();
        getSystemService(NotificationManager.class).createNotificationChannel(
            new NotificationChannel(CHANNEL, "Sincronização", NotificationManager.IMPORTANCE_LOW));
        Intent open = getPackageManager().getLaunchIntentForPackage(getPackageName());
        PendingIntent show = PendingIntent.getActivity(this, 0, open,
            PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
        Notification.Builder notification = new Notification.Builder(this, CHANNEL)
            .setSmallIcon(android.R.drawable.stat_notify_sync)
            .setContentTitle("Lem").setContentText("A sincronizar dados em segundo plano")
            .setContentIntent(show).setOnlyAlertOnce(true).setOngoing(true);
        if (Build.VERSION.SDK_INT >= 31)
            notification.setForegroundServiceBehavior(Notification.FOREGROUND_SERVICE_IMMEDIATE);
        // Always promote a pending start, even if its request has already completed.
        transferNotification = notification.build();
        awaitingNotificationPermission = Build.VERSION.SDK_INT >= 33 &&
            checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED;
        if (!promote(transferNotification)) {
            stopSelf(startId);
            return START_NOT_STICKY;
        }
        if (transfers.needed()) {
            promoted = this;
            ensureWakeLock();
        } else {
            stopSelf(startId);
        }
        return START_NOT_STICKY;
    }

    private void ensureWakeLock() {
        // A large queue can outlast the lock. Only a new start or a return to
        // the activity can acquire another bounded interval after it expires.
        if (!transfers.needsWakeLock(wakeLock != null && wakeLock.isHeld())) return;
        try {
            if (wakeLock == null) {
                wakeLock = getSystemService(PowerManager.class).newWakeLock(
                    PowerManager.PARTIAL_WAKE_LOCK, "Lem:transfer");
                wakeLock.setReferenceCounted(false);
            }
            wakeLock.acquire(30 * 60 * 1000L);
        } catch (SecurityException error) {
            // Foreground work can continue without an optional CPU lock.
            Log.w("Lem", "Android não autorizou o bloqueio de suspensão.", error);
        }
    }

    @Override public void onTimeout(int startId, int type) {
        if (promoted == this) promoted = null;
        stopSelf(startId);
    }

    @Override public void onDestroy() {
        if (promoted == this) promoted = null;
        if (wakeLock != null && wakeLock.isHeld()) wakeLock.release();
        stopForeground(STOP_FOREGROUND_REMOVE);
        super.onDestroy();
    }

    @Override public IBinder onBind(Intent intent) { return null; }
}
