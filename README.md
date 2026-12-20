# kitewifi

极简轻量的跨平台热点控制台（**v1.3.0**），提供 **Windows 10/11 原生便携版与安装版**及 **Android 超低内存原生 APK**，采用统一的**现代极简工具风**界面（高对比净面卡片、等宽实时速率、浅色 / OLED 深色双主题），集成本机网卡检测、官方/镜像源驱动下载安装与回滚、全面网络诊断以及**未联网也能开启本地热点**。

> kitewifi 原名 kwifi。Windows 延用原数据目录、凭据与计划任务，Android 保留原应用 ID。升级前请退出旧版。Android 若提示签名冲突，请先备份设置，卸载旧版会清除应用数据。
>
> 完整版本变更请查看 [CHANGELOG.md](CHANGELOG.md)。

## 下载与快速开始

前往 [GitHub Releases](https://github.com/halfkite/kitewifi/releases) 下载对应版本：

- **Windows 10 / 11（便携单文件版）**：下载 `kitewifi-1.3.0.exe`（单个可执行文件，网络工具使用系统自带的 Windows PowerShell 5.1 和 .NET Framework，放到任意目录双击运行）。
- **Windows 10 / 11（标准安装版）**：下载 `kitewifi-setup-1.3.0.exe`，提供安装目录选择、桌面/开始菜单快捷方式、可选开机自启与标准 Windows 卸载入口。
- **Android 8.0+**：下载 `kitewifi-1.3.0.apk` 安装使用（极简原生打包，体积约 67 KB）。

## 核心特性

### 1. Windows 端（现代极简控制台 · 网卡驱动管理 · 网络诊断）
- **开 / 关 / 重启热点**：联网时优先使用 WinRT `NetworkOperatorTetheringManager`，自动配置名称、密码与频段（自动 / 2.4 GHz / 5 GHz）。
- **未联网也能开启热点（默认开启）**：检测到无外网连接时，自动通过 WinRT `WiFiDirectAdvertisementPublisher` Legacy SoftAP 创建标准 WPA2 本地热点（不可用时回落承载网络），满足局域网传输与离线联机需求。
- **本机网卡检测与驱动下载安装**：
  - 自动检测所有物理/虚拟网卡硬件 ID（HWID）、当前驱动版本/日期、INF 包名、异常代码与无线能力；
  - 从 Microsoft Update Catalog 官方源与自定义镜像源（支持 JSON 清单与 Catalog 反代）检索**最新版本与历史版本**驱动；
  - 选择「下载并检查」后，仅下载和核对 CAB 或 ZIP。通过签名、硬件 ID、版本和系统兼容性检查的唯一 INF 才能进入确认页。切换前必须成功导出并校验当前驱动。
  - 仅对选中的 PCI 或 USB 物理网卡切换驱动。切换期间会断网，请先保存工作并准备备用网络。恢复等待时间默认为 90 秒，可设为 30–300 秒。程序会尝试重连原 Wi-Fi，在缺少地址时续租该网卡的 DHCP，并核对实际版本、INF 和公网状态。
  - 默认启用自动回滚。仅当切换前正常、目标驱动已绑定、等待期结束时连续出现设备错误 10、31、37、39 或 43，且再次核对通过时，才尝试恢复原版本。若系统要求重启，重启后请重新诊断。设备消失或系统无法启动时请使用 Windows 恢复工具。
  - 在「本机备份与恢复」分别回滚驱动或恢复匹配接口的 IPv4 与 DNS 设置。旧版备份可能没有网络快照。驱动备份、预检文件、变更记录分别保存在 `%LOCALAPPDATA%\Kwifi\data` 下的 `driver-backups`、`driver-cache`、`driver-history`。网络快照含接口地址和 Wi-Fi 配置名，不保存 Wi-Fi 密码。
- **网络诊断与修复**
  - 可选上行网卡，检查设备、驱动、链路、DHCP、IPv4、路由、DNS、公网、认证门户、代理与 VPN、共享服务和近期事件。公网探测绑定所选 IPv4，结合 HTTPS 预期响应、HTTP 跳转与 TCP 连接，DNS 使用系统解析器。探测站点被屏蔽时可能无法验证公网。
  - 优先按诊断建议处理。修复前提示影响范围，执行后复检。刷新 DNS、关闭代理、重启共享服务和重置 Winsock 会影响其他应用。重置 Winsock 之后需要重启。
- **实时设备与智能识别**：基于 ARP + `hosts.ics` + 反向 DNS + NetBIOS 与 OUI 品牌规则识别手机/平板/电脑/主机名称与型号，支持随机 MAC 合并、别名与备注持久化。
- **单设备限速与优先级 P1–P5**：内嵌 WinDivert 数据面（`ttlfix`）实时执行各设备下载/上传 Mbps 限速与 5 档优先级调度（含本机优先级）。
- **封禁 / 黑名单与隐身模式**：按 MAC + IPv4/IPv6 双向丢包封禁；隐身模式支持屏蔽热点网卡 IPv6、阻断 mDNS/LLMNR/NetBIOS 组播探测、将出站包 TTL 统一改写为 128。
- **关闭界面退回托盘释放内存**：关闭窗口退回托盘时自动释放 WebView2 控制器与渲染进程并修剪工作集，再次打开按需重建。
- **免确认开机自启**：基于 Windows 计划任务 `\KwifiAutoStart`（`HighestAvailable`）实现首次授权后开机静默驻留托盘（0 次 UAC 弹窗），并支持开机自动开热点与一键平滑接管旧版进程。

### 2. Android 端（超低内存原生架构）
- **极致轻量化**：纯 Java 17 + Android Framework 原生视图 + R8 Full Mode 深度压缩，**零 Compose / Flutter / WebView / AppCompat / Material 重库 / 位图资源**，自定义零分配 `SparklineView` 实时曲线图；无后台守护时切后台自动停止轮询，并在设置页实时展示当前进程 PSS 内存占用。
- **未联网也能开启热点（默认开启）**：未检测到外网上行接口时优先调用 `cmd wifi start-softap` 开启本地热点，总览页明确提示离线运行状态。
- **三层权限自适配**：

| 权限模式 | 热点开关 / 重启 | 设备 / ARP 发现 | MAC + IP 双向封禁 | 单设备限速 & P1–P5 优先级 | 隐身模式（IPv6 / 组播 / TTL 64·128） |
|---|---|---|---|---|---|
| **Root** | 支持 | 完整（`ip neigh` + DHCP 租约） | 支持（`iptables` + `ip6tables`） | 支持（`tc HTB` / `iptables hashlimit`） | 支持 |
| **Shizuku** | 支持 | 完整（`ip neigh` + DHCP 租约） | 需 Root（可保存配置） | 需 Root（可保存配置） | 需 Root（可保存配置） |
| **只读降级** | 引导系统热点设置 | 已保存历史与基础 ARP | 需 Root | 需 Root | 需 Root |

- **三页精简界面**：总览（Hero 开关 + 一键复制/显隐凭证 + 实时速率曲线 + 总带宽/本机优先级）、设备（已连接/黑名单分段切换 + 限速/备注编辑弹窗）、隐身与设置（IPv6/组播/TTL `64`·`128` 切换 + 能力矩阵 + 可选低功耗前台守护 + 环境诊断）。

## Windows 校园网自动登录（测试版）

1. 在 kitewifi 桌面窗口打开「校园网」。选择「黑龙江八一农垦大学」会预填深澜门户 `10.252.102.21` 和 AC ID `2`，其他学校请选「新增配置」。
2. 填写 Wi-Fi 名称或认证网址，以及自己的账号和密码。只填 Wi-Fi 名称时，首次发现门户需在「确认门户」中核对地址，并重新输入密码。有线网络可只填认证网址。若系统不允许读取 Wi-Fi 名称，请检查 Windows 位置权限。
3. 设置断网重试间隔（10–86400 秒）及「联网后自动开启热点」。可同时启用多条配置，按列表顺序匹配，使用「上移」调整优先级。程序监控当前默认 IPv4 上行网络，Wi-Fi 接入由 Windows 管理。
4. 保持程序驻留托盘。自动开启热点需要管理员权限。匹配校园网时按该配置决定是否开热点。已联网时跳过认证，手动关闭热点后本次连接期间不会反复开启。收到明确的账号密码错误时暂停重试，请检查配置并保存。

「测试连接」本身不提交账号。需要仅测试时，请先停用自动登录。公网检查优先使用华为和 Apple 的 HTTPS 连通性页面，离线时通过 Microsoft 连接测试地址检测门户跳转。若探测站点均不可用，或 VPN 改变默认路由，判断可能受到影响。

账号等设置保存在 `%LOCALAPPDATA%\Kwifi\data\campus.json`，密码单独存入当前 Windows 用户的凭据管理器。删除配置会一并删除对应凭据。请仅使用可信学校门户，HTTP 无法保护传输中的敏感信息。仅适配常见深澜 SRUN、Dr.COM 和锐捷 ePortal 流程，学校定制的认证字段、验证码和多因素认证可能需要另行适配。

## Windows 命令行参数

```text
kitewifi.exe --tray               静默启动到系统托盘（计划任务默认参数）
kitewifi.exe --autostart on       开启免确认开机自启（并清理旧版残留）
kitewifi.exe --autostart off      关闭开机自启（并清理所有自启项）
kitewifi.exe --autostart status   检查当前自启状态与路径匹配情况
kitewifi.exe --selftest           运行环境自检并输出诊断报告

kitewifi-setup.exe /S             静默安装到默认目录（Program Files\kitewifi）
kitewifi-setup.exe /S /D=D:\kitewifi 静默安装到指定目录
kitewifi-setup.exe --uninstall    卸载已安装的 kitewifi（支持配合 /S 与 --purge-data）
```

## 从源码构建

### Windows 端（需 Windows 与 `zig 0.16.0`）

```powershell
powershell -ExecutionPolicy Bypass -File native\build.ps1
```

产物为仓库根目录下的便携单文件 `kitewifi.exe`（内嵌 Web UI、`ps\net.ps1`、`ps\tools.ps1`、`ps\health.ps1`、`ps\drivers.ps1`、`ps\DriverApi.cs`、`ttlfix.exe`、`WinDivert` 驱动与 `WebView2Loader.dll`）与安装程序 `kitewifi-setup.exe`，并归档到 `builds\`。

### Android 端（需 JDK 17 与 Android SDK）

```powershell
powershell -ExecutionPolicy Bypass -File android\build.ps1
```

或在 Linux / macOS：

```bash
cd android
./gradlew testReleaseUnitTest assembleRelease
```

产物位于 `android/kitewifi-1.3.0.apk`（及 `android/app/build/outputs/apk/release/app-release.apk`）并自动归档到 `builds\`。

## 数据位置与隐私声明

- **Windows**：配置与日志保存在本地 `%LOCALAPPDATA%\Kwifi\data\`（`config.json`、`devices.json`、`server.log`、`kwifi.log`）。
- **Android**：配置与设备规则保存在应用私有 `SharedPreferences`，不申请存储/通讯录等无关权限。
- **隐私与溯源**：本程序不会向任何外部服务器上传任何网络配置或设备信息；所有发布二进制均由 `.github/workflows/release.yml` 与 `.github/workflows/build.yml` 从仓库源码构建。

## 已知限制

- 控制热点、限速、封禁与隐身改写需要系统高权限（Windows 管理员 / Android Root 或 Shizuku）。
- 隐身模式仅处理常见特征（TTL、组播探测、IPv6），不能保证绕过所有网络共享检测机制。
- 请仅在自己拥有或获授权的网络环境中使用本工具（[MIT License](LICENSE)）。
