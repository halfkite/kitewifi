package com.halfkite.kwifi;

import com.halfkite.kwifi.core.WifiQr;
import org.junit.Test;
import static org.junit.Assert.*;

public class WifiQrTest {
    @Test public void secured() {
        assertEquals("WIFI:T:WPA;S:教室\\;A;P:abc\\:de\\,f\\\\g\\\";;",
                WifiQr.payload("教室;A", "abc:de,f\\g\""));
        assertTrue(WifiQr.encode("教室;A", "abc:de,f\\g\"").size >= 21);
    }
    @Test public void openNetwork() {
        assertEquals("WIFI:T:nopass;S:Open;;", WifiQr.payload("Open", ""));
    }
    @Test(expected=IllegalArgumentException.class)
    public void invalidPassword() { WifiQr.payload("Demo","short"); }
    @Test(expected=IllegalArgumentException.class)
    public void byteLimit() { WifiQr.payload("一二三四五六七八九十甲",""); }
}
