package com.halfkite.kwifi.core;

import java.util.ArrayList;
import java.util.List;

public final class Models {
    private Models() {}

    public enum PrivilegeMode {
        ROOT("ROOT"),
        SHIZUKU("SHIZUKU"),
        NONE("只读");

        public final String label;

        PrivilegeMode(String label) {
            this.label = label;
        }
    }

    public static final class HotspotConfig {
        public String ssid = "kitewifi";
        public String password = "";
        public String band = "auto"; // "auto", "2.4", "5"
        public double totalMbps = 0; // 0 = auto
        public int hostPrio = 3;     // 1..5
        public boolean offlineHotspot = true;
    }

    public static final class StealthConfig {
        public boolean blockIpv6 = false;
        public boolean blockMulticast = false;
        public int ttlMode = 0; // 0 = off, 64, 128
    }

    public static final class DeviceRule {
        public String mac = "";
        public String alias = "";
        public String note = "";
        public double downMbps = 0;
        public double upMbps = 0;
        public int prio = 3; // 1..5
        public boolean blocked = false;
        public long lastSeen = 0;
        public String lastIp = "";
        public String lastHostname = "";
    }

    public static final class DeviceInfo {
        public String mac = "";
        public String ip = "";
        public String hostname = "";
        public String displayName = "未知设备";
        public String kind = "设备";
        public String model = "";
        public String icon = "device"; // phone, tablet, laptop, console, device
        public boolean randomMac = false;
        public boolean online = false;
        public boolean blocked = false;
        public long inBps = 0;
        public long outBps = 0;
        public long drops = 0;
        public long lastSeen = 0;
        public DeviceRule rule = new DeviceRule();
    }

    public static final class TrafficSample {
        public long inBps;
        public long outBps;

        public TrafficSample(long inBps, long outBps) {
            this.inBps = inBps;
            this.outBps = outBps;
        }
    }

    public enum RuleStatus {
        NEEDS_ROOT("缺少 Root，无法应用规则"),
        SAVED("配置已保存，等待提交"),
        FAILED("规则执行失败，请检查 Root 和系统支持"),
        SUBMITTED("规则已提交，实际效果未核实");

        public final String label;
        RuleStatus(String label) { this.label = label; }
    }

    public static final class StatusSnapshot {
        public long ts = 0;
        public boolean active = false;
        public String apIface = "";
        public String uplinkIface = "";
        public String uplinkIp = "";
        public int uplinkSpeedMbps = 0;
        public String ssid = "";
        public String band = "auto";
        public long inBps = 0;
        public long outBps = 0;
        public List<TrafficSample> history = new ArrayList<>();
        public List<DeviceInfo> clients = new ArrayList<>();
        public PrivilegeMode privilegeMode = PrivilegeMode.NONE;
        public String shizukuStatus = "Shizuku · 检查中";
        public String networkStatus = "正在检查默认网络";
        public RuleStatus ruleStatus = RuleStatus.NEEDS_ROOT;
        public String shapingBackend = "未启用";
        public long pssKb = 0;
        public boolean guardRunning = false;
        public List<String> logs = new ArrayList<>();
    }

    public static final class ActionResult {
        public final boolean ok;
        public final String message;

        public ActionResult(boolean ok, String message) {
            this.ok = ok;
            this.message = message;
        }

        public static ActionResult success(String msg) {
            return new ActionResult(true, msg);
        }

        public static ActionResult fail(String msg) {
            return new ActionResult(false, msg);
        }
    }
}
