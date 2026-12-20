package com.halfkite.kwifi.core;

import io.nayuki.qrcodegen.QrCode;
import java.nio.charset.StandardCharsets;

/** Builds a Wi-Fi join code from the hotspot configuration only. */
public final class WifiQr {
    private WifiQr() {}

    public static String payload(String ssid, String password) {
        if (ssid == null || ssid.trim().isEmpty() || ssid.getBytes(StandardCharsets.UTF_8).length > 32)
            throw new IllegalArgumentException("请检查热点名称，长度上限为 32 字节");
        if (password == null || (!password.isEmpty() && (password.length() < 8 || password.length() > 63)))
            throw new IllegalArgumentException("请检查热点密码长度");
        String network = escape(ssid);
        if (password.isEmpty()) return "WIFI:T:nopass;S:" + network + ";;";
        return "WIFI:T:WPA;S:" + network + ";P:" + escape(password) + ";;";
    }

    private static String escape(String value) {
        StringBuilder out = new StringBuilder();
        for (int i = 0; i < value.length(); i++) {
            char c = value.charAt(i);
            if (Character.isISOControl(c)) throw new IllegalArgumentException("热点信息包含控制字符");
            if ("\\;,:\"".indexOf(c) >= 0) out.append('\\');
            out.append(c);
        }
        return out.toString();
    }

    public static QrCode encode(String ssid, String password) {
        return QrCode.encodeText(payload(ssid, password), QrCode.Ecc.MEDIUM);
    }
}
