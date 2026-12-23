package com.halfkite.kwifi;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.SharedPreferences;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.net.ConnectivityManager;
import android.net.VpnService;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.os.Process;
import java.io.IOException;
import java.net.InetSocketAddress;
import java.util.Map;
import org.json.JSONException;
import org.json.JSONObject;

/** Only packages with explicit rules enter this local tunnel. No remote VPN server. */
public final class AppVpn extends VpnService {
    private static final String CHANNEL = "kwifi_apps";
    private static volatile AppVpn active;
    static volatile String state = "管理已关闭 · 规则保留在本机";
    static volatile JSONObject sample;
    private final Handler main = new Handler(Looper.getMainLooper());
    private ConnectivityManager manager;
    private boolean loaded;
    private boolean watching;
    private static native int startEngine(int tun, String rules);
    private static native void stopEngine();
    private static native String stats();

    static SharedPreferences rules(Context c) {
        return c.getSharedPreferences("application_rules", MODE_PRIVATE);
    }

    static boolean running() { return active != null; }

    static void apply(Context c) {
        c.startForegroundService(new Intent(c, AppVpn.class));
    }

    static boolean eligible(Context c, ApplicationInfo a) {
        if (a.uid % 100000 < 10000 || a.uid == Process.myUid() || !a.enabled) return false;
        PackageManager pm = c.getPackageManager();
        String[] names = pm.getPackagesForUid(a.uid);
        return names != null && names.length == 1 && names[0].equals(a.packageName)
            && pm.checkPermission("android.permission.INTERNET", a.packageName) == PackageManager.PERMISSION_GRANTED;
    }

    private static int owner(int protocol, String src, int sp, String dst, int dp) {
        AppVpn vpn = active;
        if (vpn == null || Build.VERSION.SDK_INT < 29) return -1;
        try {
            return vpn.manager.getConnectionOwnerUid(protocol, new InetSocketAddress(src, sp),
                new InetSocketAddress(dst, dp));
        } catch (SecurityException | IllegalArgumentException ex) {
            return -1; // The engine refuses unattributed connections and counts them.
        }
    }

    private static boolean protectSocket(int fd) {
        AppVpn vpn = active;
        return vpn != null && vpn.protect(fd);
    }

    private final Runnable heartbeat = new Runnable() {
        @Override public void run() {
            if (active != AppVpn.this) return;
            try {
                JSONObject s = new JSONObject(stats());
                if (!s.optBoolean("running")) {
                    fail("网络转发已中断，请重新启动");
                    return;
                }
                sample = s;
                main.postDelayed(this, 1000);
            } catch (JSONException err) {
                fail("无法读取网络引擎状态");
            }
        }
    };

    private final BroadcastReceiver packages = new BroadcastReceiver() {
        @Override public void onReceive(Context c, Intent intent) {
            if (intent.getData() == null) return;
            String key = "pkg:" + intent.getData().getSchemeSpecificPart();
            if (!rules(c).contains(key)) return;
            if (Intent.ACTION_PACKAGE_REMOVED.equals(intent.getAction()) &&
                !intent.getBooleanExtra(Intent.EXTRA_REPLACING, false)) {
                rules(c).edit().remove(key).apply();
            }
            if (active != null && !intent.getBooleanExtra(Intent.EXTRA_REPLACING, false)) configure();
        }
    };

    @Override public void onCreate() {
        super.onCreate();
        manager = getSystemService(ConnectivityManager.class);
        NotificationManager nm = getSystemService(NotificationManager.class);
        nm.createNotificationChannel(new NotificationChannel(CHANNEL, "应用网络管理",
            NotificationManager.IMPORTANCE_LOW));
        PendingIntent open = PendingIntent.getActivity(this, 0, new Intent(this, MainActivity.class),
            PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
        startForeground(1002, new Notification.Builder(this, CHANNEL)
            .setSmallIcon(R.drawable.ic_stat_kwifi).setContentTitle("kitewifi · 本机应用管理")
            .setContentText("正在本地处理所选应用的网络流量").setContentIntent(open).setOngoing(true).build());
        IntentFilter changes = new IntentFilter(Intent.ACTION_PACKAGE_REMOVED);
        changes.addAction(Intent.ACTION_PACKAGE_REPLACED);
        changes.addDataScheme("package");
        if (Build.VERSION.SDK_INT >= 33) registerReceiver(packages, changes, RECEIVER_NOT_EXPORTED);
        else registerReceiver(packages, changes);
        watching = true;
    }

    @Override public int onStartCommand(Intent intent, int flags, int startId) {
        configure();
        return START_STICKY;
    }

    private void configure() {
        main.removeCallbacks(heartbeat);
        try {
            if (Build.VERSION.SDK_INT < 29 || prepare(this) != null) {
                fail("VPN 未授权或已被其他应用接管");
                return;
            }
            Builder b = new Builder().setSession("kitewifi · 应用管理").setMtu(1500)
                .addAddress("10.211.0.1", 32).addAddress("fd6b:7769:6669::1", 128)
                .addRoute("0.0.0.0", 0).addRoute("::", 0).setBlocking(false);
            JSONObject apps = new JSONObject();
            SharedPreferences prefs = rules(this);
            PackageManager pm = getPackageManager();
            for (Map.Entry<String, ?> entry : prefs.getAll().entrySet()) {
                if (!entry.getKey().startsWith("pkg:")) continue;
                String pkg = entry.getKey().substring(4);
                JSONObject r = new JSONObject((String)entry.getValue());
                try {
                    ApplicationInfo a = pm.getApplicationInfo(pkg, 0);
                    if (!eligible(this, a) || a.uid != r.getInt("uid")) continue;
                    b.addAllowedApplication(pkg);
                    apps.put(String.valueOf(a.uid), r);
                } catch (PackageManager.NameNotFoundException removed) {
                    prefs.edit().remove(entry.getKey()).apply();
                }
            }
            if (apps.length() == 0) {
                fail("请先为至少一个可用应用设置规则");
                return;
            }
            JSONObject config = new JSONObject().put("apps", apps)
                .put("up", prefs.getFloat("up", 0)).put("down", prefs.getFloat("down", 0));
            if (!loaded) {
                System.loadLibrary("kwtraffic");
                loaded = true;
            }
            try (ParcelFileDescriptor tun = b.establish()) {
                if (tun == null) { fail("无法建立本地 VPN"); return; }
                sample = null;
                active = this;
                int code = startEngine(tun.getFd(), config.toString());
                if (code != 0) { fail("网络引擎启动失败 · " + code); return; }
                state = "管理中 · " + apps.length() + " 个应用";
                heartbeat.run();
            }
        } catch (IOException | JSONException | RuntimeException | UnsatisfiedLinkError e) {
            fail("应用管理未生效 · " + e.getClass().getSimpleName() + " " + e.getMessage());
        }
    }

    private void release() {
        main.removeCallbacks(heartbeat);
        active = null;
        sample = null;
        if (loaded) stopEngine();
    }
    private void fail(String message) {
        state = message;
        release();
        stopSelf();
    }
    @Override public void onRevoke() {
        main.post(() -> fail("VPN 已被撤销，应用管控已停止"));
    }
    @Override public void onDestroy() {
        if (active == this) state = "管理已关闭 · 规则保留在本机";
        release();
        if (watching) unregisterReceiver(packages);
        super.onDestroy();
    }
}
