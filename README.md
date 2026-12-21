<p align="center"><img src="docs/images/kitewifi.svg" width="100%" alt="kitewifi · Windows 与 Android 热点管理"></p>

<h1 align="center">开启热点，让身边的设备扫码加入</h1>

<p align="center">
  查看实时网速，按设备分配带宽。Windows 端还支持校园网自动登录、网络诊断和驱动恢复。
</p>

<p align="center">
  <a href="https://github.com/halfkite/kitewifi/releases/tag/v1.4.0"><img alt="版本 1.4.0" src="https://img.shields.io/badge/release-v1.4.0-079669"></a>
  <a href="https://github.com/halfkite/kitewifi/actions/workflows/build.yml"><img alt="构建状态" src="https://github.com/halfkite/kitewifi/actions/workflows/build.yml/badge.svg?branch=main"></a>
  <a href="LICENSE"><img alt="MIT 许可证" src="https://img.shields.io/badge/license-MIT-2563eb"></a>
  <a href="CHANGELOG.md">更新日志</a>
</p>

## 下载 v1.4.0

| 平台 | 下载 | 适用场景 |
| --- | --- | --- |
| Windows 10 / 11 x64 | [便携版 EXE](https://github.com/halfkite/kitewifi/releases/download/v1.4.0/kitewifi-1.4.0.exe) | 单文件，双击运行 |
| Windows 10 / 11 x64 | [安装向导 EXE](https://github.com/halfkite/kitewifi/releases/download/v1.4.0/kitewifi-setup-1.4.0.exe) | 选择安装位置，创建快捷方式，可设置开机自启 |
| Android 8.0 及以上 | [Android APK](https://github.com/halfkite/kitewifi/releases/download/v1.4.0/kitewifi-1.4.0.apk) | 在手机上开启和管理热点 |

[查看所有版本和 SHA-256 校验值](https://github.com/halfkite/kitewifi/releases) · [扫码连接](#扫码连接) · [Android 诊断](#android-网络与权限诊断) · [校园网](#校园网自动登录) · [常见问题](#常见问题) · [源码构建](#从源码构建)

> **升级提示**　kitewifi 原名 kwifi。Windows 请先退出旧版，配置、凭据及备份继续沿用。Android 保留应用 ID，CI 调试签名可能随构建变化。如系统提示签名冲突，请先记录设置，卸载旧版会清除应用数据。

## 界面预览

<table>
  <tr>
    <td width="78%" align="center"><a href="docs/images/console.png"><img src="docs/images/console.png" alt="Windows 热点控制台，含扫码入口、实时速率、带宽和开机设置"></a></td>
    <td width="22%" align="center"><a href="docs/images/android.png"><img src="docs/images/android.png" alt="Android 总览页与扫码连接按钮"></a></td>
  </tr>
  <tr><td align="center">Windows · 热点控制台</td><td align="center">Android · 总览</td></tr>
</table>

截图使用测试数据。点击图片可放大查看，示例二维码仅用于展示。

## 扫码连接

<table>
<tr>
<td width="34%"><img src="docs/images/share.png" alt="分享热点二维码，可放大或保存为 PNG"></td>
<td>

**1. 开启热点**<br>
在 Windows「热点控制台」或 Android「总览」里设置名称和密码，开启热点。

**2. 展示二维码**<br>
点击「扫码连接」。距离较远时可以放大，也可将二维码保存为 PNG。

**3. 手机扫码加入**<br>
用另一台设备的相机或 Wi-Fi 设置里的扫一扫，按系统提示加入网络。访客无需安装 kitewifi。

**保管好二维码**<br>
二维码在本机生成，包含热点密码。请只向可信的人展示。修改密码后请重新分享，已保存的旧图不会更新。

</td>
</tr>
</table>

## 管理接入设备

查看每台设备的上下行速率，设置备注、封禁或解除封禁。给常用设备更高优先级，或单独限制大流量设备的上传和下载速度。P1 优先级最高，P5 最低。

![设备列表中的实时速率、独立限速开关和优先级](docs/images/devices.png)

Windows 使用 WinDivert 执行设备规则，控制热点和应用限速需要管理员权限。可在「程序与运行」中设置开机自启和无外网时开启本地热点。

<details>
<summary>Android 权限与功能对照</summary>

| 权限模式 | 热点开关 / 重启 | 设备 / ARP 发现 | MAC + IP 双向封禁 | 单设备限速 & P1–P5 优先级 | 隐身模式（IPv6 / 组播 / TTL 64·128） |
|---|---|---|---|---|---|
| **Root** | 支持 | 完整（`ip neigh` + DHCP 租约） | 支持（`iptables` + `ip6tables`） | 支持（`tc HTB` / `iptables hashlimit`） | 支持 |
| **Shizuku** | 取决于系统授权 | 取决于系统可读信息 | 需 Root | 需 Root | 需 Root |
| **只读降级** | 引导系统热点设置 | 已保存历史与基础 ARP | 需 Root | 需 Root | 需 Root |

</details>

## Android 网络与权限诊断

在「隐身与设置」打开 **网络与权限诊断**。报告可以复制或导出为 TXT，包含系统版本、网络状态、可见在线设备数量和权限状态，不包含热点名、密码、IP、MAC 或原始日志。

- **等待网页认证**　通过系统联网通知打开认证页。完成登录后，回到总览检查是否变为「外网已验证」。
- **外网未验证**　手机已连接网络，系统尚未确认能访问互联网。手动诊断会在当前默认网络上尝试解析 `www.msftconnecttest.com`。单个域名解析成功也不能证明可以上网。
- **外网已验证**　请留意显示的是 Wi-Fi、移动数据还是 VPN。结果只代表手机的默认网络，访客设备仍需单独验证。
- **只读模式**　仍可在「系统热点」管理开关。直接控制热点需要 Root 或已连接的 Shizuku 用户服务，部分系统会限制相关操作。限速、封禁等规则需要 Root，提交结果不代表规则已经生效。

**如何连接 Shizuku？** 先在 [Shizuku](https://github.com/RikkaApps/Shizuku) 中启动服务，再回到「权限与能力矩阵」点 **授权 / 重连**。kitewifi 使用 [Shizuku API](https://github.com/RikkaApps/Shizuku-API) 13.1.5，支持的服务端 API 从 11 起。这里显示的 API 编号和管理器应用的版本号可能不同。如果拒绝过授权，请在 Shizuku 的已授权应用列表中检查 kitewifi。用户服务断开后会自动尝试重连，连续失败后可手动重试。

## 校园网自动登录

仅 Windows 支持。可以同时启用多组配置，按列表顺序匹配。热点分享码不包含校园网账号或密码。

![深色模式下的多组校园网配置与连接记录](docs/images/campus.png)

1. 在 kitewifi 桌面窗口打开「校园网」。选择「黑龙江八一农垦大学」会预填深澜门户 `10.252.102.21` 和 AC ID `2`，其他学校请选「新增配置」。
2. 填写 Wi-Fi 名称或认证网址，以及自己的账号和密码。只填 Wi-Fi 名称时，首次发现门户需在「确认门户」中核对地址，并重新输入密码。有线网络可只填认证网址。若系统不允许读取 Wi-Fi 名称，请检查 Windows 位置权限。
3. 设置断网重试间隔（10–86400 秒）及「联网后自动开启热点」。可同时启用多条配置，按列表顺序匹配，使用「上移」调整优先级。程序监控当前默认 IPv4 上行网络，Wi-Fi 接入由 Windows 管理。
4. 保持程序驻留托盘。自动开启热点需要管理员权限。匹配校园网时按该配置决定是否开热点。已联网时跳过认证，手动关闭热点后本次连接期间不会反复开启。收到明确的账号密码错误时暂停重试，请检查配置并保存。

「测试连接」本身不提交账号。需要仅测试时，请先停用自动登录。公网检查优先使用华为和 Apple 的 HTTPS 连通性页面，离线时通过 Microsoft 连接测试地址检测门户跳转。若探测站点均不可用，或 VPN 改变默认路由，判断可能受到影响。

账号等设置保存在 `%LOCALAPPDATA%\Kwifi\data\campus.json`，密码单独存入当前 Windows 用户的凭据管理器。删除配置会一并删除对应凭据。请仅使用可信学校门户，HTTP 无法保护传输中的敏感信息。仅适配常见深澜 SRUN、Dr.COM 和锐捷 ePortal 流程，学校定制的认证字段、验证码和多因素认证可能需要另行适配。

## 网络诊断与驱动恢复

Windows「网络诊断」可指定上行网卡，分 12 项检查硬件、驱动、无线链路、DHCP、地址、路由、DNS、公网、认证门户、代理、共享服务和近期系统事件。执行修复前会提示影响范围。

![网络诊断的分项检查结果](docs/images/diagnosis.png)

<details>
<summary>查看驱动切换预检、备份与回滚说明</summary>

<p align="center"><img src="docs/images/drivers.png" width="450" alt="驱动版本、来源、签名、恢复等待时间和自动回滚设置"></p>

1. 在「网卡与驱动」选择物理网卡，从 Microsoft Update Catalog 或可信 HTTPS 镜像检索版本。选择「下载并检查」核对签名、硬件 ID、系统兼容性和候选 INF。
2. **切换会暂时断网，请先保存工作，准备备用网络。** 确认后先导出并核验当前驱动。备份失败会停止切换。切换只针对所选 PCI 或 USB 网卡。
3. 默认等待恢复 90 秒，可调为 30–300 秒。程序会复核版本与公网状态，尝试重连原 Wi-Fi，必要时续租该网卡的 DHCP。
4. 自动回滚仅适用于切换前正常、目标驱动已绑定且持续出现 10、31、37、39、43 等指定设备错误的情况。DNS、DHCP 和校园认证问题不会触发自动回滚。
5. 在「本机备份与恢复」可分别回滚驱动，或恢复匹配接口的 IPv4 与 DNS 设置。旧版备份可能没有网络快照。系统要求重启时，请在重启后复检。

</details>

## 常见问题

**手机能连热点，为什么没有互联网？**<br>
热点可能只提供本地连接。检查共享设备自身能否访问公网，校园网用户还需完成认证。Windows 可在「网络诊断」中查看获取地址、DNS 和门户状态。

**扫码后提示密码错误怎么办？**<br>
先核对系统实际热点名称和密码与应用内保存的配置。特别是 Android 系统设置直接开启的热点，应用未必能读取真实密码。保存正确配置后重新出码，必要时在访客设备上忘记旧网络。

**二维码在哪里生成？**<br>
编码在本机完成，不向在线制码服务发送热点信息，也无需申请相机权限。图片保存位置由系统或浏览器决定。扫码使用另一台设备的相机。

**设置和日志保存在哪里？**<br>
Windows 沿用 `%LOCALAPPDATA%\Kwifi\data`，其中 `driver-backups` 存放驱动和网络快照，`driver-history` 记录变更结果，`driver-cache` 存放预检文件。Android 设置保存在应用私有存储中。

<details>
<summary>Windows 命令行与静默安装参数</summary>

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

</details>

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

也可在 Linux 或 macOS 中执行以下命令。

```bash
cd android
./gradlew testReleaseUnitTest assembleRelease
```

Gradle 产物位于 `android/app/build/outputs/apk/release/app-release.apk`。PowerShell 构建脚本还会生成 `android/kitewifi-1.4.0.apk` 并归档到 `builds\`。

## 许可与使用范围

项目采用 [MIT 许可证](LICENSE)。二维码编码使用 [Project Nayuki QR Code generator](https://github.com/nayuki/QR-Code-generator)，版本与构建方式见 [第三方组件说明](ui/vendor/README.md)。Windows 流量管理使用 [WinDivert](native/win/WinDivert-LICENSE.txt)。

仅在自己拥有或获授权的网络环境使用。不同系统、无线网卡和校园网门户的支持程度有所差异，网络特征调整不能保证兼容所有共享环境。
