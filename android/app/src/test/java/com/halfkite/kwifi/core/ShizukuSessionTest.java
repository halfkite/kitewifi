package com.halfkite.kwifi.core;

import android.app.Application;
import android.content.ServiceConnection;
import android.content.pm.PackageManager;
import android.os.Looper;
import com.halfkite.kwifi.IShellService;
import com.halfkite.kwifi.core.Models.PrivilegeMode;
import java.time.Duration;
import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.RuntimeEnvironment;
import org.robolectric.Shadows;
import org.robolectric.annotation.Config;
import org.robolectric.annotation.Implementation;
import org.robolectric.annotation.Implements;
import rikka.shizuku.Shizuku;
import static org.junit.Assert.*;

@RunWith(RobolectricTestRunner.class)
@Config(sdk = 34, application = Application.class, manifest = Config.NONE,
        shadows = ShizukuSessionTest.FakeManager.class)
public class ShizukuSessionTest {
    @Implements(value = Shizuku.class, isInAndroidSdk = false)
    public static class FakeManager {
        static boolean running, granted, legacy;
        static int binds, request;
        static ServiceConnection connection;
        static Shizuku.OnBinderReceivedListener received;
        static Shizuku.OnBinderDeadListener dead;
        static Shizuku.OnRequestPermissionResultListener permission;

        @Implementation public static boolean pingBinder() { return running; }
        @Implementation public static int getVersion() { return 13; }
        @Implementation public static boolean isPreV11() { return legacy; }
        @Implementation public static int checkSelfPermission() {
            return granted ? PackageManager.PERMISSION_GRANTED : PackageManager.PERMISSION_DENIED;
        }
        @Implementation public static boolean shouldShowRequestPermissionRationale() { return false; }
        @Implementation public static void requestPermission(int code) { request = code; }
        @Implementation public static void addBinderReceivedListenerSticky(Shizuku.OnBinderReceivedListener l) {
            received = l;
        }
        @Implementation public static void addBinderDeadListener(Shizuku.OnBinderDeadListener l) { dead = l; }
        @Implementation public static void addRequestPermissionResultListener(Shizuku.OnRequestPermissionResultListener l) {
            permission = l;
        }
        @Implementation public static void bindUserService(Shizuku.UserServiceArgs args, ServiceConnection conn) {
            connection = conn;
            binds++;
        }
        @Implementation public static void unbindUserService(Shizuku.UserServiceArgs args,
                                                            ServiceConnection conn, boolean remove) {
            connection = null;
        }
    }

    private PrivilegeExecutor priv;
    private final IShellService.Stub shell = new IShellService.Stub() {
        @Override public int getUid() { return 2000; }
        @Override public String exec(String cmd, int timeoutMs) { throw new IllegalStateException(); }
        @Override public void destroy() {}
    };

    @Before public void setUp() {
        FakeManager.running = FakeManager.granted = FakeManager.legacy = false;
        FakeManager.binds = FakeManager.request = 0;
        priv = new PrivilegeExecutor(RuntimeEnvironment.getApplication());
    }

    @After public void tearDown() { priv.shutdown(); }

    private void advance(int seconds) {
        Shadows.shadowOf(Looper.getMainLooper()).idleFor(Duration.ofSeconds(seconds));
    }

    @Test public void checksBeforeRequestAndRequiresLiveUserService() {
        assertTrue(priv.requestShizukuPermission().contains("未收到"));
        FakeManager.running = true;
        FakeManager.legacy = true;
        assertTrue(priv.requestShizukuPermission().contains("版本过旧"));
        FakeManager.legacy = false;
        assertTrue(priv.requestShizukuPermission().contains("未授权"));
        assertNotEquals(0, FakeManager.request);
        FakeManager.granted = true;
        FakeManager.permission.onRequestPermissionResult(FakeManager.request, PackageManager.PERMISSION_GRANTED);
        advance(0);
        assertTrue(priv.shizukuStatus().contains("API 13"));
        assertEquals(PrivilegeMode.NONE, priv.getMode());
        priv.refreshShizukuPermission();
        assertEquals(1, FakeManager.binds);
        FakeManager.connection.onServiceConnected(null, shell);
        advance(0);
        assertEquals(PrivilegeMode.SHIZUKU, priv.getMode());
        assertFalse(priv.canShapeAndBlock());
        assertFalse(priv.execPrivileged("test", 500).ok());
        advance(0);
        assertEquals(PrivilegeMode.NONE, priv.getMode());
        advance(2);
        assertEquals(2, FakeManager.binds);
    }

    @Test public void binderDeathRejectsLateCallbackAndNewBinderRecovers() {
        FakeManager.running = FakeManager.granted = true;
        priv.refreshShizukuPermission();
        ServiceConnection old = FakeManager.connection;
        FakeManager.running = false;
        FakeManager.dead.onBinderDead();
        old.onServiceConnected(null, shell);
        advance(0);
        assertEquals(PrivilegeMode.NONE, priv.getMode());
        assertTrue(priv.shizukuStatus().contains("已断开"));
        FakeManager.running = true;
        FakeManager.received.onBinderReceived();
        advance(0);
        old.onServiceConnected(null, shell);
        advance(0);
        assertFalse(priv.canControlHotspot());
        FakeManager.connection.onServiceConnected(null, shell);
        advance(0);
        assertTrue(priv.canControlHotspot());
        FakeManager.granted = false;
        priv.refreshShizukuPermission();
        assertFalse(priv.canControlHotspot());
    }

    @Test public void restartDoesNotStopAnExistingHotspotWhenOfflineIsDisabled() {
        FakeManager.running = FakeManager.granted = true;
        priv.refreshShizukuPermission();
        FakeManager.connection.onServiceConnected(null, shell);
        advance(0);
        Application app = RuntimeEnvironment.getApplication();
        Shadows.shadowOf(app.getSystemService(android.net.ConnectivityManager.class)).setActiveNetworkInfo(null);
        ConfigStore store = new ConfigStore(app);
        Models.HotspotConfig cfg = store.getHotspotConfig();
        cfg.offlineHotspot = false;
        store.saveHotspotConfig(cfg);
        HotspotEngine engine = new HotspotEngine(app, store, priv);
        Models.ActionResult result = engine.restartHotspot();
        assertFalse(result.ok);
        assertTrue(result.message.contains("保留当前热点"));
        advance(0);
        assertTrue(priv.canControlHotspot());
    }

    @Test public void retriesAreBoundedAndManualRetryStillWorks() {
        FakeManager.running = FakeManager.granted = true;
        priv.refreshShizukuPermission();
        advance(60);
        assertEquals(3, FakeManager.binds);
        assertTrue(priv.shizukuStatus().contains("用户服务未连接"));
        priv.requestShizukuPermission();
        assertEquals(4, FakeManager.binds);
    }
}
