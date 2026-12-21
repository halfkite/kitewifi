package com.halfkite.kwifi.core;

import android.content.ComponentName;
import android.content.Context;
import android.content.ServiceConnection;
import android.content.pm.PackageManager;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.util.Log;
import com.halfkite.kwifi.BuildConfig;
import com.halfkite.kwifi.IShellService;
import rikka.shizuku.Shizuku;

/** All transitions run on the main looper. Workers only consume a live service. */
final class ShizukuSession {
    enum State {
        WAITING("未收到服务连接，请先启动 Shizuku"),
        DISCONNECTED("服务已断开，等待 Shizuku 重连"),
        LEGACY("版本过旧，请升级至 API 11 或更高版本"),
        UNAUTHORIZED("未授权，请点授权或在 Shizuku 中允许 kitewifi"),
        CONNECTING("已授权，正在连接用户服务"),
        UNBOUND("已授权，用户服务未连接，请重试"),
        READY("已授权，用户服务已连接"),
        ERROR("服务检查失败，请重新检测");

        final String label;
        State(String label) { this.label = label; }
    }

    private static final int REQUEST = 1101;
    private static final int BIND_TIMEOUT_MS = 8000;
    private static final int RETRY_DELAY_MS = 1500;
    private static final int MAX_RETRIES = 2;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final Shizuku.UserServiceArgs args;
    private final Runnable changed;
    private volatile State state = State.WAITING;
    private volatile int api;
    private volatile IShellService service;
    private Connection connection;
    private boolean closed;
    private int retries;

    private final Runnable retry = () -> check(false);
    private final Shizuku.OnBinderReceivedListener received = () -> main.post(() -> {
        if (closed) return;
        detach();
        refresh();
    });
    private final Shizuku.OnBinderDeadListener died = () -> main.post(() -> {
        if (closed) return;
        detach();
        publish(State.DISCONNECTED, 0);
        if (Shizuku.pingBinder()) refresh();
    });
    private final Shizuku.OnRequestPermissionResultListener permission = (request, result) -> {
        if (request == REQUEST) main.post(() -> {
            if (closed) return;
            if (result == PackageManager.PERMISSION_GRANTED) refresh();
            else {
                detach();
                publish(State.UNAUTHORIZED, api);
            }
        });
    };

    ShizukuSession(Context context, Runnable changed) {
        this.changed = changed;
        args = new Shizuku.UserServiceArgs(new ComponentName(context, ShizukuShellService.class))
                .daemon(false).processNameSuffix("shizuku_shell")
                .debuggable(BuildConfig.DEBUG).version(BuildConfig.VERSION_CODE);
        Shizuku.addBinderDeadListener(died);
        Shizuku.addRequestPermissionResultListener(permission);
        Shizuku.addBinderReceivedListenerSticky(received);
    }

    private void publish(State next, int version) {
        if (state == next && api == version) return;
        api = version;
        state = next;
        changed.run();
    }

    String describe() {
        return "Shizuku" + (api > 0 ? " API " + api : "") + " · " + state.label;
    }

    IShellService liveService() {
        IShellService current = service;
        if (state != State.READY || current == null) return null;
        if (current.asBinder().isBinderAlive() && Shizuku.pingBinder()) return current;
        failed(current);
        return null;
    }

    void failed(IShellService old) {
        main.post(() -> {
            if (old == service) lost(connection);
        });
    }

    void refresh() {
        if (Looper.myLooper() != main.getLooper()) {
            main.post(this::refresh);
            return;
        }
        retries = 0;
        main.removeCallbacks(retry);
        check(false);
    }

    String request() {
        retries = 0;
        main.removeCallbacks(retry);
        check(true);
        return describe();
    }

    private void check(boolean ask) {
        if (closed) return;
        int version = 0;
        try {
            if (!Shizuku.pingBinder()) {
                detach();
                publish(state == State.WAITING ? State.WAITING : State.DISCONNECTED, 0);
                return;
            }
            if (Shizuku.isPreV11()) {
                detach();
                publish(State.LEGACY, 0);
                return;
            }
            version = Shizuku.getVersion();
            if (Shizuku.checkSelfPermission() != PackageManager.PERMISSION_GRANTED) {
                detach();
                publish(State.UNAUTHORIZED, version);
                if (ask && !Shizuku.shouldShowRequestPermissionRationale()) {
                    Shizuku.requestPermission(REQUEST);
                }
                return;
            }
            if (service != null && service.asBinder().isBinderAlive()) {
                publish(State.READY, version);
                return;
            }
            if (connection != null && state == State.CONNECTING && service == null) return;
            detach();
            connection = new Connection();
            publish(State.CONNECTING, version);
            main.postDelayed(connection, BIND_TIMEOUT_MS);
            Shizuku.bindUserService(args, connection);
        } catch (RuntimeException e) {
            Log.w("kitewifi", "Shizuku check or bind failed", e);
            if (connection != null && state == State.CONNECTING) lost(connection);
            else {
                detach();
                publish(State.ERROR, version);
            }
        }
    }

    // Each bind gets a distinct identity. Late callbacks must not revive an old session.
    private final class Connection implements ServiceConnection, Runnable {
        @Override public void onServiceConnected(ComponentName name, IBinder binder) {
            main.post(() -> {
                if (connection != this) return;
                main.removeCallbacks(this);
                if (binder == null || !binder.pingBinder()) {
                    lost(this);
                    return;
                }
                service = IShellService.Stub.asInterface(binder);
                retries = 0;
                check(false);
            });
        }

        @Override public void onServiceDisconnected(ComponentName name) {
            main.post(this);
        }

        @Override public void run() { lost(this); }
    }

    private void lost(Connection old) {
        if (old == null || connection != old) return;
        detach();
        if (!Shizuku.pingBinder()) {
            publish(State.DISCONNECTED, 0);
            return;
        }
        publish(State.UNBOUND, api);
        if (retries < MAX_RETRIES) main.postDelayed(retry, RETRY_DELAY_MS * ++retries);
    }

    private void detach() {
        main.removeCallbacks(retry);
        service = null;
        Connection old = connection;
        connection = null;
        if (old == null) return;
        main.removeCallbacks(old);
        if (Shizuku.pingBinder()) {
            try {
                Shizuku.unbindUserService(args, old, closed);
            } catch (RuntimeException e) {
                Log.w("kitewifi", "Shizuku disconnected during unbind", e);
            }
        }
    }

    void close() {
        if (Looper.myLooper() != main.getLooper()) {
            main.post(this::close);
            return;
        }
        closed = true;
        Shizuku.removeBinderReceivedListener(received);
        Shizuku.removeBinderDeadListener(died);
        Shizuku.removeRequestPermissionResultListener(permission);
        detach();
    }
}
