<p align="center"><img src="android/netstack/share/brand.svg" width="80" alt="kitewifi 风筝图标"></p>

<h1 align="center">kitewifi</h1>

<p align="center"><strong>扫码连热点，按应用分配带宽，在手机和电脑之间传文件。</strong></p>
<p align="center">适用于 Windows 和 Android。接收文件只需浏览器，无需安装 kitewifi。</p>

<p align="center">
  <a href="https://github.com/halfkite/kitewifi/releases/tag/v1.6.2"><img alt="版本 1.6.2" src="https://img.shields.io/badge/release-v1.6.2-079669"></a>
  <a href="https://github.com/halfkite/kitewifi/actions/workflows/build.yml"><img alt="构建状态" src="https://github.com/halfkite/kitewifi/actions/workflows/build.yml/badge.svg?branch=main"></a>
  <a href="LICENSE"><img alt="MIT 许可证" src="https://img.shields.io/badge/license-MIT-2563eb"></a>
  <a href="CHANGELOG.md">更新日志</a>
</p>

## 下载 v1.6.2

| 平台 | 下载 | 适用场景 |
| --- | --- | --- |
| Windows 10 / 11 x64 | [便携版 EXE](https://github.com/halfkite/kitewifi/releases/download/v1.6.2/kitewifi-1.6.2.exe) | 双击即用，也可从顶部提示离线安装 |
| Windows 10 / 11 x64 | [安装向导 EXE](https://github.com/halfkite/kitewifi/releases/download/v1.6.2/kitewifi-setup-1.6.2.exe) | 选择安装位置，创建快捷方式，可设置开机自启 |
| Android 8.0 及以上 | [Android APK](https://github.com/halfkite/kitewifi/releases/download/v1.6.2/kitewifi-1.6.2.apk) | 管理热点。应用限速和文件分享需 Android 10 及以上 |

[所有版本与 SHA-256 校验值](https://github.com/halfkite/kitewifi/releases) · [安装说明](#windows-便携启动与安装) · [检查更新](#检查和下载软件更新) · [常见问题](#常见问题) · [源码构建](#从源码构建)

> **升级提示**　kitewifi 原名 kwifi。Windows 请先退出旧版，配置、凭据及备份继续沿用。Android 保留应用 ID，CI 调试签名可能随构建变化。如系统提示签名冲突，请先记录设置，卸载旧版会清除应用数据。

## 快速上手

| 想做什么 | 从这里开始 |
| --- | --- |
| [手机和电脑互传文件](#局域网文件分享) | 连上同一 Wi-Fi 或热点，选择文件夹，分享局域网链接或二维码。默认只读，需要接收文件时再开启上传。 |
| [给应用限速或断网](#管理本机应用) | 不用开热点。为本机应用设置上下行速度和 P1–P5 优先级，在「已禁用」中恢复联网。 |
| [让朋友扫码连热点](#扫码连接) | 开启热点后点「扫码连接」，对方用相机或 Wi-Fi 设置扫码加入。 |
| [管理连入热点的设备](#管理接入设备) | 查看实时网速、备注设备、分配带宽或封禁设备。Android 可用功能取决于权限。 |
| [自动登录校园网](#校园网自动登录) | Windows 可保存多组账号，断线后自动重试，也能用默认浏览器打开认证页。 |

遇到连接问题？查看 [Windows 网络诊断与驱动恢复](#网络诊断与驱动恢复) 或 [Android 网络与权限诊断](#android-网络与权限诊断)。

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

## Windows 便携启动与安装

双击 `kitewifi.exe` 即可使用。未安装时点击顶部「立即安装」，本机版本较旧时点击「更新安装」。安装使用当前文件，无需联网，确认后才请求管理员权限。选择「稍后再说」可继续便携运行。安装向导默认保留已有配置和安装位置。切换进程会结束本次文件分享。

## 局域网文件分享

<table>
  <tr>
    <td width="77%"><a href="docs/images/files-desktop.png"><img src="docs/images/files-desktop.png" alt="桌面浏览器中的分享页，左侧目录树，右侧文件列表和搜索框"></a></td>
    <td width="23%"><a href="docs/images/files-mobile.png"><img src="docs/images/files-mobile.png" alt="手机浏览器中的分享页，可搜索和下载文件"></a></td>
  </tr>
  <tr><td align="center">电脑浏览器 · 浏览目录、筛选、批量下载</td><td align="center">手机浏览器 · 扫码访问</td></tr>
</table>

1. **选文件夹。** 两台设备连上同一局域网。Windows 打开「文件分享」，Android 10 及以上在「总览」点「局域网文件分享」。建议只选要发送的文件夹。
2. **发局域网链接。** Windows 在「同时开放局域网」选中 Wi-Fi 或热点网卡，点击「开启分享」。把局域网链接和密码发给对方，或让对方扫码。**127.0.0.1 只能在分享设备上打开。**
3. **下载或上传。** 对方可以在浏览器里搜索、预览和下载。首次使用默认只读。需要对方发回文件时，开启上传，文件会存入独立的「kitewifi 收件箱」。访客不能覆盖、改名或删除原文件。
4. **结束分享。** 关闭窗口后分享仍会继续。点击「停止分享」让链接失效，或在开启前设置定时关闭。下次分享前请核对上次保存的共享范围和上传权限。

> **请只在可信网络使用。** HTTP 传输未加密。勾选「链接和二维码附带临时密码」后，拿到链接或二维码的人都能访问。分享整个电脑前，请先排除私人目录。

<details>
<summary>共享范围、密码、收件箱与定时设置</summary>

- **共享范围**　Windows 可选多个本地磁盘或整个电脑，需至少 6 位临时密码和本机确认。包括开启时可用的固定磁盘和可移动盘，跳过网络映射盘、隐藏项、系统项、链接和部分敏感目录。排除框每行填写一个完整文件夹路径。Android 使用系统文件夹选择器授权。
- **临时密码**　默认自动生成 8 位密码，可显示、复制或重新生成。只有自动生成的密码才能随链接填入，默认不附带。每次分享都会生成新链接，手动密码需重新输入。
- **收件箱**　分享单个文件夹时位于该文件夹下，分享磁盘时位于当前 Windows 用户主目录下。收件箱和以点开头的文件、目录不会出现在访客列表中。单个上传文件最大 4 GiB。打开收到的文件前请确认来源。
- **定时关闭**　可选预设时长或输入 1–1440 分钟，从开启分享时计时，到时会中断正在进行的传输。Android 也可从前台服务通知停止分享。重启应用不会自动开始分享。
- **设置与记录**　成功启动后记住共享位置、网卡、上传权限、密码选项和定时设置。网卡不可用时退回仅本机，文件夹授权失效时需重新选择。面板显示最近 30 条传输和近 45 秒内活跃的客户端 IP 数量。

</details>

<details>
<summary>目录、搜索与下载限制</summary>

- 电脑可拖动调整左侧目录树宽度，手机点左上角菜单打开目录。支持详细信息、列表、大图标视图，可按名称、大小、类型或修改时间排序。收藏和最近访问保存在当前分享的浏览器标签页中。
- 搜索范围可选「当前目录」「含子目录」或「全部共享」。递归搜索可取消，单次最多扫描 5 万个目录、返回 2,000 项。单目录最多读取 1 万项。右键或点击更多菜单可定位文件夹。
- 可预览常见图片、音视频，一次最多选择 150 个文件打包下载 ZIP。单文件分段下载需要文件支持随机读取。
- 若其他设备打不开链接，请核对局域网地址、网卡、防火墙和无线客户端隔离设置。管理后台只允许本机访问。

</details>

## 管理本机应用

热点关闭时也能使用。Windows 打开「应用管理」，Android 打开「应用」。在列表中搜索应用，设置下载和上传上限、优先级，或点「禁用」阻止联网。「恢复」保留之前的限速值。保存规则后还要 **启用管理**，以页面中的实际运行状态为准。

- 单位为 Mbps，0 表示不限。应用共享带宽分别设置上传、下载上限，独立于热点设备的带宽设置。某个方向未设置共享上限时，该方向只执行单应用限速。共享带宽不足时，P1 到 P5 按 16、8、4、2、1 的相对权重分配，空闲份额可以再分配。
- **Windows** 需要管理员权限。按 EXE 完整路径合并多进程，已配置的应用退出后仍可编辑。程序移到新目录后需重设。规则保存在本机数据目录的 `applications.json`。最小化到托盘可继续管理，完全退出时解除管控，下次以管理员身份启动后恢复已启用的规则。受保护的系统进程、本机回环和无法确定归属的流量不参与应用限速，使用代理时请核对实际联网进程。
- **Android 10 及以上** 无需 Root。只列出可启动、具备联网权限且使用独立 UID 的应用。先轻触应用保存规则，再授权本地 VPN。仅已设置规则的应用进入隧道，修改规则时会重连，无法识别归属的隧道连接会被拒绝。该功能占用当前用户的 VPN 通道，其他 VPN 接管时管理会停止。停止后保留规则，可再次手动启用。Android 8、9 仍可使用原热点功能。
- 限速和流量统计覆盖可归属的 IPv4、IPv6 TCP/UDP 流量，包括局域网单播。Android 显示转发的有效载荷，Windows 统计网络包字节数，两者可能与系统账单不同。优先级不保证公网延迟或运营商侧的带宽。

点应用旁的星标加入「收藏」，再点一次取消。Windows 点「设置」、Android 点应用行可编辑备注，搜索框也能按备注筛选。备注和收藏只保存在本机，单独修改它们不会新增网络规则。删除规则后仍保留这两项。Windows 使用 `app-profiles.json` 保存，应用退出后仍能找到它。

在「已禁用」中可以逐个恢复联网。清空搜索框后可一次恢复全部，确认后保留原来的限速和优先级。这里列出的是保存了禁用规则的应用，实际拦截需要开启应用管理。

## 检查和下载软件更新

点击顶部版本号打开更新设置，也可在 Windows「程序与运行」或 Android 设置页点击「手动检测更新」。启动自动检查默认开启，每天最多一次，可关闭。

「自动下载更新并提示安装」默认关闭。开启后会同时启用启动检查，发现未忽略的新正式版时自动下载 Windows 安装包或 Android APK，可能使用移动数据。缓存结果不会触发自动下载。校验通过后可选择「立即安装」或「稍后安装」。稍后可在本次运行中再打开更新面板安装。

- 版本信息来自 GitHub Releases。无法连接 GitHub 时会尝试读取上次验证的版本信息，并标注缓存状态。首次检查需要能访问 GitHub API。
- 自动下载源依次尝试 GitHub、gh-proxy.com 和 gh-proxy.org，也可指定单个来源，或输入自定义 HTTPS 镜像前缀。镜像需支持在前缀后直接拼接完整 GitHub 下载地址。可查看进度、速度和预计剩余时间，取消后可重新下载。
- 仅接受比当前版本新的正式版，按 GitHub 提供的大小与 SHA-256 校验。Windows 手动下载可选便携版或安装版，便携版请打开下载目录并退出旧版后手动替换。Android 还会核对包名、版本和签名，确认一致后才允许调用系统安装界面。若签名不同，请保留原应用，避免卸载造成数据丢失。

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

在「设置」打开 **网络与权限诊断**。报告可以复制或导出为 TXT，包含系统版本、网络状态、可见在线设备数量和权限状态，不包含热点名、密码、IP、MAC 或原始日志。

- **等待网页认证**　通过系统联网通知打开认证页。完成登录后，回到总览检查是否变为「外网已验证」。
- **外网未验证**　手机已连接网络，系统尚未确认能访问互联网。手动诊断会在当前默认网络上尝试解析 `www.msftconnecttest.com`。单个域名解析成功也不能证明可以上网。
- **外网已验证**　请留意显示的是 Wi-Fi、移动数据还是 VPN。结果只代表手机的默认网络，访客设备仍需单独验证。
- **只读模式**　仍可在「系统热点」管理开关。直接控制热点需要 Root 或已连接的 Shizuku 用户服务，部分系统会限制相关操作。限速、封禁等规则需要 Root，提交结果不代表规则已经生效。

**如何连接 Shizuku？** 先在 [Shizuku](https://github.com/RikkaApps/Shizuku) 中启动服务，再回到「权限与能力矩阵」点 **授权 / 重连**。kitewifi 使用 [Shizuku API](https://github.com/RikkaApps/Shizuku-API) 13.1.5，支持的服务端 API 从 11 起。这里显示的 API 编号和管理器应用的版本号可能不同。如果拒绝过授权，请在 Shizuku 的已授权应用列表中检查 kitewifi。用户服务断开后会自动尝试重连，连续失败后可手动重试。

## 校园网自动登录

仅 Windows 支持。可以同时启用多组配置，按列表顺序匹配。热点分享码不包含校园网账号或密码。

点击「浏览器登录」会用系统默认浏览器打开已确认的门户网址，不会附加已保存的账号和密码。停用自动登录的配置也可以手动打开。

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

### Windows 端（需 Windows、`zig 0.16.0` 与 Go 1.27.1 或更高版本）

将 Zig 与 Go 加入 PATH。构建脚本会把独立分享组件 `kwshare.exe` 嵌入便携版。两端共用 `android/netstack/share` 中的服务及访客网页。可在 `android/netstack` 运行 `go test ./...` 检查权限、文件范围及读写行为。

```powershell
powershell -ExecutionPolicy Bypass -File native\build.ps1
```

产物为仓库根目录下的便携单文件 `kitewifi.exe`（内嵌 Web UI、`ps\net.ps1`、`ps\tools.ps1`、`ps\health.ps1`、`ps\drivers.ps1`、`ps\DriverApi.cs`、`ttlfix.exe`、`WinDivert` 驱动与 `WebView2Loader.dll`）与安装程序 `kitewifi-setup.exe`，并归档到 `builds\`。

### Android 端

使用 JDK 17、Android SDK、NDK r28c 和 Go 1.27.1 或更高版本。将 Go 加入 PATH，NDK 安装在 SDK 的 `ndk/28.2.13676358` 或设置 `ANDROID_NDK_HOME`。Gradle 会为 ARM 和 x86 的 32 位、64 位架构编译本地 VPN 库。可在 `android/netstack` 运行 `go test ./...` 单独测试网络转发和带宽调度。

```powershell
powershell -ExecutionPolicy Bypass -File android\build.ps1
```

也可在 Linux 或 macOS 中执行以下命令。

```bash
cd android
./gradlew testReleaseUnitTest assembleRelease
```

Gradle 产物位于 `android/app/build/outputs/apk/release/app-release.apk`。PowerShell 构建脚本还会生成 `android/kitewifi-1.6.2.apk` 并归档到 `builds\`。Android 转发使用 gVisor netstack，详见[网络组件许可证](android/app/src/main/assets/network-licenses.txt)。

要让 Android 发布包可连续覆盖更新，在 GitHub Actions Secrets 配置同一密钥库的 `KWIFI_KEYSTORE_BASE64`、`KWIFI_KEYSTORE_PASSWORD`、`KWIFI_KEY_ALIAS` 和 `KWIFI_KEY_PASSWORD`。本地签名改用 `KWIFI_KEYSTORE_PATH` 指定文件，其他三项使用同名环境变量。未配置密钥库时仍使用调试签名，无法保证跨机器或跨构建覆盖安装。

## 许可与使用范围

项目采用 [MIT 许可证](LICENSE)。二维码编码使用 [Project Nayuki QR Code generator](https://github.com/nayuki/QR-Code-generator)，版本与构建方式见 [第三方组件说明](ui/vendor/README.md)。Windows 流量管理使用 [WinDivert](native/win/WinDivert-LICENSE.txt)。

仅在自己拥有或获授权的网络环境使用。不同系统、无线网卡和校园网门户的支持程度有所差异，网络特征调整不能保证兼容所有共享环境。
