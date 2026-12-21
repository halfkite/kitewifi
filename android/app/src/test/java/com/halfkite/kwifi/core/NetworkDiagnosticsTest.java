package com.halfkite.kwifi.core;

import android.app.Application;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.LinkProperties;
import com.halfkite.kwifi.core.NetworkDiagnostics.Access;
import com.halfkite.kwifi.core.NetworkDiagnostics.Dns;
import java.util.concurrent.atomic.AtomicInteger;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.RuntimeEnvironment;
import org.robolectric.annotation.Config;
import org.robolectric.shadows.ShadowConnectivityManager;

import static android.net.NetworkCapabilities.*;
import static org.junit.Assert.*;
import static org.robolectric.Shadows.shadowOf;

@RunWith(RobolectricTestRunner.class)
@Config(sdk = 34, application = Application.class, manifest = Config.NONE)
public class NetworkDiagnosticsTest {
    private final Application app = RuntimeEnvironment.getApplication();
    private final ConnectivityManager manager = app.getSystemService(ConnectivityManager.class);
    private final ShadowConnectivityManager shadow = shadowOf(manager);

    @Test public void lifecycleDoesNotAccumulateCallbacks() {
        AtomicInteger changes = new AtomicInteger();
        NetworkDiagnostics monitor = new NetworkDiagnostics(app, changes::incrementAndGet);
        monitor.start();
        monitor.start();
        assertEquals(1, shadow.getNetworkCallbacks().size());
        ConnectivityManager.NetworkCallback cb = shadow.getNetworkCallbacks().iterator().next();
        cb.onCapabilitiesChanged(manager.getActiveNetwork(), new NetworkCapabilities());
        cb.onLost(manager.getActiveNetwork());
        assertEquals(2, changes.get());
        monitor.stop();
        monitor.stop();
        assertTrue(shadow.getNetworkCallbacks().isEmpty());
    }

    @Test public void portalValidationAndDisconnectAreDistinct() {
        NetworkDiagnostics monitor = new NetworkDiagnostics(app, () -> {});
        Network net = manager.getActiveNetwork();
        NetworkCapabilities caps = new NetworkCapabilities();
        shadowOf(caps).addTransportType(TRANSPORT_WIFI);
        shadowOf(caps).addCapability(NET_CAPABILITY_INTERNET);
        shadowOf(caps).addCapability(NET_CAPABILITY_CAPTIVE_PORTAL);
        shadow.setNetworkCapabilities(net, caps);
        assertEquals(Access.PORTAL, monitor.read(true).access);
        assertEquals(Dns.SKIPPED, monitor.read(true).dns);
        caps = new NetworkCapabilities();
        shadowOf(caps).addTransportType(TRANSPORT_WIFI);
        shadowOf(caps).addCapability(NET_CAPABILITY_INTERNET);
        shadowOf(caps).addCapability(NET_CAPABILITY_VALIDATED);
        shadow.setNetworkCapabilities(net, caps);
        shadow.setLinkProperties(net, new LinkProperties());
        assertEquals(Access.ONLINE, monitor.read(false).access);
        assertEquals(Dns.SKIPPED, monitor.read(false).dns);
        assertEquals(Dns.NO_SERVERS, monitor.read(true).dns);
        shadow.setActiveNetworkInfo(null);
        assertEquals(Access.NONE, monitor.read(false).access);
    }
}
