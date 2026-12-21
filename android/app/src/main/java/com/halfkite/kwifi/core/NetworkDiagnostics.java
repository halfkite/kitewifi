package com.halfkite.kwifi.core;

import android.content.Context;
import android.net.ConnectivityManager;
import android.net.LinkProperties;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.util.Log;
import java.net.UnknownHostException;
import java.util.concurrent.ExecutionException;
import java.util.concurrent.Future;
import java.util.concurrent.RejectedExecutionException;
import java.util.concurrent.SynchronousQueue;
import java.util.concurrent.ThreadPoolExecutor;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.TimeoutException;

import static android.net.NetworkCapabilities.*;

/** Monitors the phone's default network. Tethered clients may use a different route. */
final class NetworkDiagnostics {
    enum Access {
        NONE("无默认网络", "连接 Wi-Fi 或启用移动数据。"),
        UNKNOWN("暂时无法判断", "请稍后复检，确认系统网络状态。"),
        LOCAL("仅本地连接", "可使用局域网，外网需要可上网的连接。"),
        PORTAL("等待网页认证", "从系统联网通知打开认证页，登录后再检查。"),
        UNVERIFIED("外网未验证", "检查网页登录、信号及 DNS，稍后复检。"),
        ONLINE("外网已验证", "若仅访客无法上网，请检查系统热点设置和访客设备。");

        final String label;
        final String suggestion;
        Access(String label, String suggestion) {
            this.label = label;
            this.suggestion = suggestion;
        }
    }

    enum Dns {
        SKIPPED("未测试"), NO_SERVERS("系统未提供 DNS 服务器"),
        RESOLVED("测试域名可解析"), FAILED("测试域名解析失败，请检查 DNS 或网络"),
        TIMEOUT("解析超时，请稍后重试"), CHANGED("网络已切换，请重新诊断"),
        BUSY("上次查询尚未结束"), UNKNOWN("暂时无法检测");

        final String label;
        Dns(String label) { this.label = label; }
    }

    static final class Result {
        final Access access;
        final String transport;
        final Dns dns;
        Result(Access access, String transport, Dns dns) {
            this.access = access;
            this.transport = transport;
            this.dns = dns;
        }

        String summary() {
            return transport.isEmpty() ? access.label : transport + " · " + access.label;
        }
    }

    private final ConnectivityManager manager;
    private final Runnable changed;
    private boolean registered;
    // No queue: a slow platform resolver must not accumulate jobs or hold up the engine.
    private final ThreadPoolExecutor resolver = new ThreadPoolExecutor(0, 1, 10, TimeUnit.SECONDS,
            new SynchronousQueue<>(), r -> new Thread(r, "kwifi-dns"));
    private final ConnectivityManager.NetworkCallback callback = new ConnectivityManager.NetworkCallback() {
        @Override public void onCapabilitiesChanged(Network network, NetworkCapabilities capabilities) {
            changed.run();
        }
        @Override public void onLost(Network network) { changed.run(); }
    };

    NetworkDiagnostics(Context context, Runnable changed) {
        manager = context.getSystemService(ConnectivityManager.class);
        this.changed = changed;
    }

    void start() {
        if (registered || manager == null) return;
        try {
            manager.registerDefaultNetworkCallback(callback);
            registered = true;
        } catch (RuntimeException e) {
            Log.w("kitewifi", "Network callback unavailable, using periodic checks", e);
        }
    }

    void stop() {
        if (!registered) return;
        try {
            manager.unregisterNetworkCallback(callback);
        } catch (RuntimeException e) {
            Log.w("kitewifi", "Could not remove network callback", e);
        } finally {
            registered = false;
        }
    }

    static Access classify(boolean portal, boolean validated, boolean internet) {
        if (portal) return Access.PORTAL;
        if (!internet) return Access.LOCAL;
        return validated ? Access.ONLINE : Access.UNVERIFIED;
    }

    Result read(boolean testDns) {
        if (manager == null) return new Result(Access.UNKNOWN, "", Dns.SKIPPED);
        try {
            Network net = manager.getActiveNetwork();
            if (net == null) return new Result(Access.NONE, "", Dns.SKIPPED);
            NetworkCapabilities caps = manager.getNetworkCapabilities(net);
            if (caps == null) return new Result(Access.UNKNOWN, "", Dns.SKIPPED);
            Access access = classify(caps.hasCapability(NET_CAPABILITY_CAPTIVE_PORTAL),
                    caps.hasCapability(NET_CAPABILITY_VALIDATED), caps.hasCapability(NET_CAPABILITY_INTERNET));
            Dns dns = Dns.SKIPPED;
            if (testDns && (access == Access.UNVERIFIED || access == Access.ONLINE)) {
                LinkProperties link = manager.getLinkProperties(net);
                dns = link == null ? Dns.UNKNOWN :
                        link.getDnsServers().isEmpty() ? Dns.NO_SERVERS : lookup(net);
                if (!net.equals(manager.getActiveNetwork())) {
                    return new Result(Access.UNKNOWN, "", Dns.CHANGED);
                }
            }
            return new Result(access, transport(caps), dns);
        } catch (RuntimeException e) {
            Log.w("kitewifi", "Cannot read default network", e);
            return new Result(Access.UNKNOWN, "", Dns.UNKNOWN);
        }
    }

    private static String transport(NetworkCapabilities caps) {
        if (caps.hasTransport(TRANSPORT_VPN)) return "VPN";
        if (caps.hasTransport(TRANSPORT_WIFI)) return "Wi-Fi";
        if (caps.hasTransport(TRANSPORT_CELLULAR)) return "移动数据";
        if (caps.hasTransport(TRANSPORT_ETHERNET)) return "以太网";
        return "其他网络";
    }

    private Dns lookup(Network net) {
        Future<Dns> task;
        try {
            task = resolver.submit(() -> {
                try {
                    return net.getAllByName("www.msftconnecttest.com").length > 0 ? Dns.RESOLVED : Dns.FAILED;
                } catch (UnknownHostException e) {
                    return Dns.FAILED;
                }
            });
        } catch (RejectedExecutionException busy) {
            return Dns.BUSY;
        }
        try {
            return task.get(3, TimeUnit.SECONDS);
        } catch (InterruptedException e) {
            task.cancel(true);
            Thread.currentThread().interrupt();
            return Dns.UNKNOWN;
        } catch (TimeoutException e) {
            task.cancel(true);
            return Dns.TIMEOUT;
        } catch (ExecutionException e) {
            return Dns.UNKNOWN;
        }
    }
}
