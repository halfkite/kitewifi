package com.halfkite.kwifi.core;

import android.content.Context;
import android.os.RemoteException;
import com.halfkite.kwifi.IShellService;
import com.halfkite.kwifi.core.Models.PrivilegeMode;
import java.io.BufferedReader;
import java.io.BufferedWriter;
import java.io.InputStreamReader;
import java.io.OutputStreamWriter;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.atomic.AtomicInteger;

public final class PrivilegeExecutor {
    public interface Listener {
        void onPrivilegeChanged(PrivilegeMode mode);
    }

    public static final class ExecResult {
        public final int code;
        public final String out;

        public ExecResult(int code, String out) {
            this.code = code;
            this.out = out == null ? "" : out;
        }

        public boolean ok() {
            return code == 0;
        }
    }

    private final ShizukuSession shizuku;
    private final Object rootLock = new Object();
    private final AtomicInteger cmdSeq = new AtomicInteger(1);

    private volatile boolean rootAvailable = false;
    private volatile Listener listener;

    private volatile Process suProcess;
    private BufferedWriter suIn;
    private BufferedReader suOut;

    public PrivilegeExecutor(Context context) {
        shizuku = new ShizukuSession(context.getApplicationContext(), this::notifyChanged);
    }

    public void setListener(Listener l) {
        this.listener = l;
    }

    public void probeAll() {
        probeRoot();
        refreshShizukuPermission();
        notifyChanged();
    }

    public boolean probeRoot() {
        synchronized (rootLock) {
            ExecResult r = execViaSuInternal("id -u", 3000);
            rootAvailable = r.ok() && r.out.trim().equals("0");
            if (!rootAvailable) {
                closeSuLocked();
            }
            return rootAvailable;
        }
    }

    public void refreshShizukuPermission() {
        shizuku.refresh();
    }

    public String requestShizukuPermission() {
        return shizuku.request();
    }

    public String shizukuStatus() {
        return shizuku.describe();
    }

    public PrivilegeMode getMode() {
        if (rootAvailable && isProcessAlive(suProcess)) return PrivilegeMode.ROOT;
        return shizuku.liveService() != null ? PrivilegeMode.SHIZUKU : PrivilegeMode.NONE;
    }

    public boolean canControlHotspot() {
        PrivilegeMode m = getMode();
        return m == PrivilegeMode.ROOT || m == PrivilegeMode.SHIZUKU;
    }

    public boolean canShapeAndBlock() {
        return getMode() == PrivilegeMode.ROOT;
    }

    public boolean canStealthRewrite() {
        return getMode() == PrivilegeMode.ROOT;
    }

    public ExecResult execPrivileged(String cmd, int timeoutMs) {
        if (getMode() == PrivilegeMode.ROOT) return execRootOnly(cmd, timeoutMs);
        IShellService svc = shizuku.liveService();
        if (svc == null) return new ExecResult(-1, "privilege_unavailable");
        try {
            return parseServiceOutput(svc.exec(cmd, timeoutMs));
        } catch (RemoteException | RuntimeException e) {
            shizuku.failed(svc);
            return new ExecResult(-1, "shizuku_disconnected");
        }
    }

    public ExecResult execRootOnly(String cmd, int timeoutMs) {
        synchronized (rootLock) {
            if (!rootAvailable || !isProcessAlive(suProcess)) {
                return new ExecResult(-1, "root_required");
            }
            return execViaSuInternal(cmd, timeoutMs);
        }
    }

    private ExecResult execViaSuInternal(String cmd, int timeoutMs) {
        if (!ensureSuLocked()) {
            return new ExecResult(-99, "su_unavailable");
        }
        int seq = cmdSeq.getAndIncrement();
        String sentinel = "__KWIFI_DONE_" + seq + "_";
        try {
            suIn.write(cmd);
            suIn.write("\necho " + sentinel + "$?__\n");
            suIn.flush();

            StringBuilder out = new StringBuilder(512);
            long deadline = System.currentTimeMillis() + Math.max(800L, timeoutMs);
            while (System.currentTimeMillis() < deadline) {
                while (!suOut.ready()) {
                    if (!isProcessAlive(suProcess)) {
                        closeSuLocked();
                        return new ExecResult(-99, "su_exited");
                    }
                    if (System.currentTimeMillis() >= deadline) {
                        closeSuLocked();
                        return new ExecResult(124, out.toString());
                    }
                    Thread.sleep(12);
                }
                String line = suOut.readLine();
                if (line == null) {
                    closeSuLocked();
                    return new ExecResult(-99, "su_eof");
                }
                int idx = line.indexOf(sentinel);
                if (idx >= 0) {
                    if (idx > 0) {
                        out.append(line, 0, idx).append('\n');
                    }
                    String rest = line.substring(idx + sentinel.length());
                    int end = rest.indexOf("__");
                    if (end <= 0) return new ExecResult(-1, "invalid_su_status");
                    int exitCode = Integer.parseInt(rest.substring(0, end).trim());
                    return new ExecResult(exitCode, out.toString());
                }
                if (out.length() < 131072) {
                    out.append(line).append('\n');
                }
            }
            closeSuLocked();
            return new ExecResult(124, out.toString());
        } catch (Exception e) {
            closeSuLocked();
            return new ExecResult(-99, e.getMessage());
        }
    }

    private boolean ensureSuLocked() {
        if (suProcess != null && isProcessAlive(suProcess)) return true;
        closeSuLocked();
        try {
            ProcessBuilder pb = new ProcessBuilder("su");
            pb.redirectErrorStream(true);
            suProcess = pb.start();
            suIn = new BufferedWriter(new OutputStreamWriter(suProcess.getOutputStream(), StandardCharsets.UTF_8));
            suOut = new BufferedReader(new InputStreamReader(suProcess.getInputStream(), StandardCharsets.UTF_8));
            return true;
        } catch (Exception e) {
            closeSuLocked();
            return false;
        }
    }

    private void closeSuLocked() {
        rootAvailable = false;
        try { if (suIn != null) suIn.close(); } catch (Exception ignored) {}
        try { if (suOut != null) suOut.close(); } catch (Exception ignored) {}
        try { if (suProcess != null) suProcess.destroyForcibly(); } catch (Exception ignored) {}
        suIn = null;
        suOut = null;
        suProcess = null;
    }

    private static boolean isProcessAlive(Process p) {
        if (p == null) return false;
        try {
            p.exitValue();
            return false;
        } catch (IllegalThreadStateException e) {
            return true;
        }
    }

    static ExecResult parseServiceOutput(String raw) {
        if (raw == null) return new ExecResult(-1, "empty_response");
        int nl = raw.indexOf('\n');
        if (nl < 1) return new ExecResult(-1, "invalid_response");
        try {
            return new ExecResult(Integer.parseInt(raw.substring(0, nl).trim()), raw.substring(nl + 1));
        } catch (NumberFormatException e) {
            return new ExecResult(-1, "invalid_status");
        }
    }

    private void notifyChanged() {
        Listener l = this.listener;
        if (l != null) {
            l.onPrivilegeChanged(getMode());
        }
    }

    public void shutdown() {
        synchronized (rootLock) {
            closeSuLocked();
        }
        shizuku.close();
    }
}
