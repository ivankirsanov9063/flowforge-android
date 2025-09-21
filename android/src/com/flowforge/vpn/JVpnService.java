package com.flowforge.vpn;

import android.app.Activity;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.content.Context;
import android.content.Intent;
import android.net.VpnService;
import android.os.Build;
import android.os.ParcelFileDescriptor;
import android.content.pm.PackageManager;

import androidx.core.app.NotificationCompat;

import java.io.IOException;

/**
 * Foreground VPN service with JNI static API.
 * Public method signatures preserved.
 */
public class JVpnService extends VpnService {

    // ---- Foreground notification ----
    private static final String CHANNEL_ID = "ffvpn";
    private static final int NOTIF_ID = 1001;

    private static JVpnService sInstance;
    // Флаг готовности: true после успешного startForeground(...)
    private static volatile boolean sFgReady = false;

    private ParcelFileDescriptor mTun;

    // ===== Lifecycle =====

    @Override
    public void onCreate() {
        super.onCreate();
        sInstance = this;
        // Стартуем foreground максимально рано, чтобы не поймать таймаут O+
        startForegroundNow();
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        // Если по каким-то причинам foreground ещё не поднялся — дублируем попытку
        if (!sFgReady) {
            startForegroundNow();
        }
        // Держим сервис живым, пока не остановят явно
        return START_STICKY;
    }

    @Override
    public void onDestroy() {
        closeTun();
        try { stopForeground(true); } catch (Throwable ignored) {}
        sFgReady = false;
        sInstance = null;
        super.onDestroy();
    }

    // ===== Foreground helpers =====

    private void ensureChannel() {
        if (Build.VERSION.SDK_INT >= 26) {
            NotificationManager nm =
                    (NotificationManager) getSystemService(Context.NOTIFICATION_SERVICE);
            NotificationChannel ch = new NotificationChannel(
                    CHANNEL_ID, "FlowForge VPN", NotificationManager.IMPORTANCE_LOW);
            ch.setDescription("VPN is running");
            nm.createNotificationChannel(ch);
        }
    }

    private Notification buildNotification() {
        NotificationCompat.Builder b =
                (Build.VERSION.SDK_INT >= 26)
                        ? new NotificationCompat.Builder(this, CHANNEL_ID)
                        : new NotificationCompat.Builder(this);

        // Без своих ресурсов: публичная системная иконка
        b.setSmallIcon(android.R.drawable.ic_lock_lock)
         .setOngoing(true)
         .setOnlyAlertOnce(true)
         .setContentTitle("FlowForge VPN")
         .setContentText("Running");

        // Для API 31+ — немедленное поведение (если доступно)
        try {
            b.setForegroundServiceBehavior(
                NotificationCompat.FOREGROUND_SERVICE_IMMEDIATE);
        } catch (Throwable ignored) {}

        return b.build();
    }

    private void startForegroundNow() {
        try {
            ensureChannel();
            startForeground(NOTIF_ID, buildNotification());
            sFgReady = true;
        } catch (Throwable t) {
            // Если не получилось — оставим false; вызвавшая сторона подождёт
            sFgReady = false;
        }
    }

    // ===== TUN helpers =====

    private void closeTun() {
        if (mTun != null) {
            try { mTun.close(); } catch (IOException ignored) {}
            mTun = null;
        }
    }

    // =========================
    // === Static JNI  API   ===
    // =========================

    // СИГНАТУРА НЕ МЕНЯЛАСЬ
    public static boolean prepare(Activity activity, int requestCode) {
        Intent i = VpnService.prepare(activity);
        if (i != null) {
            activity.startActivityForResult(i, requestCode);
            return false;
        }
        return true;
    }

    // СИГНАТУРА НЕ МЕНЯЛАСЬ
    public static void start(Context ctx) {
        Intent i = new Intent(ctx, JVpnService.class);
        if (Build.VERSION.SDK_INT >= 26) {
            ctx.startForegroundService(i);
        } else {
            ctx.startService(i);
        }
        // Дождаться, пока сервис реально поднимет foreground, иначе возможен краш при раннем stop
        final long deadline = System.currentTimeMillis() + 4000; // до ~4 c
        while (!sFgReady && System.currentTimeMillis() < deadline) {
            try { Thread.sleep(20); } catch (InterruptedException ignored) {}
        }
    }

    // СИГНАТУРА НЕ МЕНЯЛАСЬ
    public static void stop(Context ctx) {
        if (sInstance != null) {
            sInstance.closeTun();
            try { sInstance.stopForeground(true); } catch (Throwable ignored) {}
            sFgReady = false;
        }
        ctx.stopService(new Intent(ctx, JVpnService.class));
    }

    // СИГНАТУРА НЕ МЕНЯЛАСЬ (под VpnService.cpp::Establish → "establishTunnel")
    public static int establishTunnel(
            String session,
            String addr4, int prefix4,
            String addr6, int prefix6,
            int mtu,
            String[] routes,
            String[] dns
    ) {
        if (sInstance == null) return -1;

        Builder builder = sInstance.new Builder();
        builder.setSession(session);
        if (mtu > 0) builder.setMtu(mtu);
		
		try {
			builder.addDisallowedApplication(sInstance.getPackageName());
		} catch (PackageManager.NameNotFoundException e) {
			android.util.Log.w("JVpnService", "Self package not found for disallow", e);
		}

        // Addresses
        if (addr4 != null && !addr4.isEmpty() && prefix4 > 0) {
            builder.addAddress(addr4, prefix4);
        }
        if (addr6 != null && !addr6.isEmpty() && prefix6 > 0) {
            builder.addAddress(addr6, prefix6);
        }

        // Routes (включая дефолт)
        if (routes != null) {
            for (String r : routes) {
                if (r == null || r.isEmpty()) continue;
                int slash = r.indexOf('/');
                if (slash > 0) {
                    String net = r.substring(0, slash);
                    int pfx;
                    try { pfx = Integer.parseInt(r.substring(slash + 1)); }
                    catch (Exception e) { continue; }
                    builder.addRoute(net, pfx);
                } else {
                    if ("0.0.0.0".equals(r)) builder.addRoute("0.0.0.0", 0);
                    else if ("::".equals(r)) builder.addRoute("::", 0);
                }
            }
        }

        // DNS
        if (dns != null) {
            for (String d : dns) {
                if (d == null || d.isEmpty()) continue;
                builder.addDnsServer(d);
            }
        }

        // Блокирующий дескриптор на API 29+
        if (Build.VERSION.SDK_INT >= 29) {
            builder.setBlocking(true);
        }

        sInstance.closeTun();
        ParcelFileDescriptor pfd = builder.establish();
        if (pfd == null) return -1;

        sInstance.mTun = pfd;
        try {
            return pfd.detachFd();
        } catch (Exception e) {
            return -1;
        }
    }

    // СИГНАТУРА НЕ МЕНЯЛАСЬ
    public static boolean protectSocket(int fd) {
        if (sInstance == null) return false;
        try {
            return sInstance.protect(fd);
        } catch (Throwable t) {
            return false;
        }
    }
}
