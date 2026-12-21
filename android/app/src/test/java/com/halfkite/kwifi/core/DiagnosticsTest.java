package com.halfkite.kwifi.core;

import com.halfkite.kwifi.core.Models.DeviceInfo;
import com.halfkite.kwifi.core.Models.PrivilegeMode;
import com.halfkite.kwifi.core.Models.StatusSnapshot;
import com.halfkite.kwifi.core.NetworkDiagnostics.Access;
import com.halfkite.kwifi.core.NetworkDiagnostics.Dns;
import org.junit.Test;
import static org.junit.Assert.*;

public class DiagnosticsTest {
    @Test public void internetCapabilityAloneIsNotOnline() {
        assertEquals(Access.LOCAL, NetworkDiagnostics.classify(false, false, false));
        assertEquals(Access.UNVERIFIED, NetworkDiagnostics.classify(false, false, true));
        assertEquals(Access.ONLINE, NetworkDiagnostics.classify(false, true, true));
        assertEquals(Access.PORTAL, NetworkDiagnostics.classify(true, false, true));
        assertEquals(Access.PORTAL, NetworkDiagnostics.classify(true, true, true));
    }

    @Test public void invalidShellResponsesCannotSucceed() {
        for (String raw : new String[]{null, "", "0", "bad\n", "unexpected", "1\nrejected", "124\ntimeout"}) {
            assertFalse(PrivilegeExecutor.parseServiceOutput(raw).ok());
        }
        assertTrue(PrivilegeExecutor.parseServiceOutput("0\n").ok());
        assertEquals("hello\n", PrivilegeExecutor.parseServiceOutput("0\nhello\n").out);
    }

    @Test public void reportDoesNotCopyIdentifiersOrLogs() {
        StatusSnapshot s = new StatusSnapshot();
        s.ts = 1;
        s.active = true;
        s.ssid = "PrivateWifi";
        s.apIface = "private-ap";
        s.uplinkIp = "192.0.2.4";
        s.logs.add("password=secret");
        DeviceInfo visitor = new DeviceInfo();
        visitor.online = true;
        visitor.mac = "02:00:00:00:00:10";
        visitor.displayName = "PrivatePhone";
        s.clients.add(visitor);
        String report = HotspotEngine.formatReport(s,
                new NetworkDiagnostics.Result(Access.UNVERIFIED, "Wi-Fi", Dns.RESOLVED),
                PrivilegeMode.NONE, "Shizuku · 未授权", 34);
        assertTrue(report.contains(Access.UNVERIFIED.label));
        assertTrue(report.contains(Dns.RESOLVED.label));
        assertTrue(report.contains("1 台"));
        for (String field : new String[]{s.ssid, s.apIface, s.uplinkIp, visitor.mac, visitor.displayName, "secret"}) {
            assertFalse(report.contains(field));
        }
    }
}
