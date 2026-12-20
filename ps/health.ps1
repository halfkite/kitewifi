# Shared read-only adapter snapshot and assessment for the diagnostics page and driver transactions.
function Initialize-NetworkApi {
  if (-not ('Kwifi.DriverApi' -as [type])) { Add-Type -Path (Join-Path $PSScriptRoot 'DriverApi.cs') -ErrorAction Stop }
}

function Get-PhysicalTarget([string]$id) {
  $devices = @(Get-NetAdapter -Physical -ErrorAction Stop | Where-Object { $_.PnPDeviceID -match '^(PCI|USB)\\' })
  if ($id) {
    $selected = @($devices | Where-Object { $_.PnPDeviceID -eq $id })
    if ($selected.Count -ne 1) { throw '未找到指定的物理网卡，请重新检测设备。' }
    return $selected[0]
  }
  # Respect the route and interface metrics, not the order in which adapters are enumerated.
  $routes = @(Get-NetRoute -AddressFamily IPv4 -DestinationPrefix '0.0.0.0/0' -ErrorAction SilentlyContinue |
    Sort-Object @{ Expression = { [long]$_.RouteMetric + [long]$_.InterfaceMetric } })
  foreach ($route in $routes) {
    $match = $devices | Where-Object { $_.ifIndex -eq $route.ifIndex -and $_.Status -eq 'Up' } | Select-Object -First 1
    if ($match) { return $match }
  }
  return $devices | Sort-Object @{Expression={ $_.Status -eq 'Up' };Descending=$true} | Select-Object -First 1
}

function Get-DeviceState([string]$id) {
  if ($id -notmatch '^(PCI|USB)\\[A-Za-z0-9_&\\.\-]+$') { throw '设备标识无效。' }
  $where = "DeviceID='" + $id.Replace('\','\\') + "'"
  $entity = Get-CimInstance Win32_PnPEntity -Filter "$where AND PNPClass='Net'" -ErrorAction Stop
  $driver = Get-CimInstance Win32_PnPSignedDriver -Filter "$where AND DeviceClass='NET'" -ErrorAction Stop
  [pscustomobject]@{
    id=$id; present=[bool]($entity -and $entity.Present); hardware=[string[]]@($entity.HardwareID)
    version=[string]$driver.DriverVersion; inf=[string]$driver.InfName; provider=[string]$driver.DriverProviderName
    signed=$driver.IsSigned; code=$(if ($null -ne $entity.ConfigManagerErrorCode) {[int]$entity.ConfigManagerErrorCode} else {-1})
  }
}

function Get-LinkSnapshot($nic) {
  $index=$nic.ifIndex
  $ipif=Get-NetIPInterface -InterfaceIndex $index -AddressFamily IPv4 -ErrorAction Stop
  $addresses=@(Get-NetIPAddress -InterfaceIndex $index -AddressFamily IPv4 -ErrorAction SilentlyContinue)
  $addr=$addresses | Where-Object { $_.AddressState -eq 'Preferred' -and $_.IPAddress -notmatch '^(169\.254\.|0\.)' -and !$_.SkipAsSource } | Select-Object -First 1
  $route=Get-NetRoute -InterfaceIndex $index -DestinationPrefix '0.0.0.0/0' -ErrorAction SilentlyContinue |
    Sort-Object RouteMetric | Select-Object -First 1
  $wifi=$nic.NdisPhysicalMedium -eq 9 -or $nic.InterfaceDescription -match 'Wi-Fi|WLAN|Wireless|802\.11'
  $w=$null
  if ($wifi) { $w=[Kwifi.DriverApi]::Wireless([guid]$nic.InterfaceGuid) }
  $probe=$null
  if ($addr -and $nic.Status -eq 'Up') { $probe=[Kwifi.DriverApi]::ProbeNetwork($addr.IPAddress) }
  $dns=@((Get-DnsClientServerAddress -InterfaceIndex $index -AddressFamily IPv4 -ErrorAction Stop).ServerAddresses)
  $key='HKLM:\SYSTEM\CurrentControlSet\Services\Tcpip\Parameters\Interfaces\'+([guid]$nic.InterfaceGuid).ToString('B')
  $staticDns=(Get-ItemProperty -LiteralPath $key -Name NameServer -ErrorAction SilentlyContinue).NameServer
  [pscustomobject]@{
    id=[string]$nic.PnPDeviceID; name=[string]$nic.Name; guid=[string]$nic.InterfaceGuid
    up=($nic.Status -eq 'Up'); speed=[string]$nic.LinkSpeed; wifi=$wifi; wireless=$w
    dhcp=($ipif.Dhcp -eq 'Enabled'); ip=[string]$addr.IPAddress; prefix=[int]$addr.PrefixLength
    addressCount=$addresses.Count; apipa=[bool]($addresses.IPAddress -match '^169\.254\.')
    duplicate=[bool]($addresses.AddressState -contains 'Duplicate')
    gateway=[string]$route.NextHop; dns=$dns; staticDns=[bool]$staticDns
    probe=$probe; online=[bool]$probe.Internet; portal=[bool]$probe.Portal
  }
}

function Get-NetworkEvidence($nic) {
  $since=(Get-Date).AddDays(-7)
  $mac=([string]$nic.MacAddress) -replace '[-:]',''
  $id=[string]$nic.PnPDeviceID
  $guid=([guid]$nic.InterfaceGuid).ToString()
  $events = foreach ($query in @(
    @{LogName='Microsoft-Windows-Dhcp-Client/Admin'; Id=1001,1002,1003; StartTime=$since}
    @{LogName='Microsoft-Windows-Kernel-PnP/Configuration'; Id=400,410,411,420; StartTime=$since}
    @{LogName='Microsoft-Windows-WLAN-AutoConfig/Operational'; Id=8002,8003; StartTime=$since}
  )) {
    try {
      Get-WinEvent -FilterHashtable $query -MaxEvents 120 -ErrorAction Stop | ForEach-Object {
        $xml=$_.ToXml().Replace('&amp;','&')
        if ($xml -match [regex]::Escape($id) -or $xml -match [regex]::Escape($guid) -or ($mac -and $xml -match $mac)) {
          $label=switch ($_.Id) {
            400 {'已重新配置驱动'} 410 {'设备启动'} 411 {'设备启动异常'} 420 {'设备移除'}
            8002 {'无线连接失败'} 8003 {'无线连接中断'} 1003 {'DHCP 续租失败'} default {'DHCP 地址获取异常'}
          }
          [pscustomobject]@{ time=$_.TimeCreated; detail=('{0:MM-dd HH:mm}  {1} · {2}' -f $_.TimeCreated,$label,$_.Id) }
        }
      }
    } catch {
      if ($_.FullyQualifiedErrorId -notlike 'NoMatchingEventsFound*') { Add-Warning "事件日志不可读：$($query.LogName)" }
    }
  }
  @($events | Sort-Object time -Descending | Select-Object -First 6 -ExpandProperty detail)
}

function Get-NetworkVerdict($device,$link) {
  if (!$device.present) { return 'missing' }
  if ($device.code -ne 0) { return 'device' }
  if ($link.snapshotUnavailable) { return 'unverified' }
  if (!$link.up) { return 'link' }
  if (!$link.ip) {
    if ($link.duplicate) { return 'duplicate' }
    if ($link.dhcp) { return 'dhcp' }
    return 'address'
  }
  if ($link.online) { return 'online' }
  if (!$link.gateway) { return 'route' }
  if ($link.portal) { return 'portal' }
  if (!$link.probe.Dns -and $link.probe.Tcp) { return 'dns' }
  return 'unverified'
}

function Invoke-Diagnose {
  Initialize-NetworkApi
  $inputData=Read-InputJson
  $nic=Get-PhysicalTarget (Get-Field $inputData 'pnpDeviceId' '')
  if (!$nic) {
    return @{ok=$true;data=@{level='fail';score=0;verdict='missing';timestamp=(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')
      checks=@(@{id='hardware';status='fail';metric='未发现';details=@('未找到可用物理网卡，请查看设备管理器及驱动备份。')})}}
  }
  $d=Get-DeviceState $nic.PnPDeviceID
  try { $s=Get-LinkSnapshot $nic }
  catch {
    Add-Warning "无法读取完整接口状态：$($_.Exception.Message)"
    $s=[pscustomobject]@{name=$nic.Name;up=$false;wifi=$false;speed=$nic.LinkSpeed;dhcp=$null;snapshotUnavailable=$true}
  }
  $v=Get-NetworkVerdict $d $s
  $evidence=@(Get-NetworkEvidence $nic)
  $checks=New-Object System.Collections.ArrayList
  function Add-Check($id,$status,$metric,$details,$fix='') {
    [void]$checks.Add(@{id=$id;status=$status;metric=$metric;details=@($details);fix=$fix})
  }
  $hw=if (!$d.present -or $d.code -ne 0) {'fail'} else {'ok'}
  Add-Check 'hardware' $hw "PnP $($d.code)" @($nic.InterfaceDescription,"$($s.name) · $($nic.Status)")
  $drv=if (!$d.version) {'fail'} elseif (!$d.signed) {'warn'} else {'ok'}
  $sign=if ($d.signed) {'系统报告已签名'} else {'签名状态未验证'}
  Add-Check 'driver' $drv $d.version @("$($d.provider) · $($d.inf)",$sign)
  $radio=@($s.speed)
  if ($s.wifi) {
    $w=$s.wireless
    if (!$w.Error) {
      $radio+=@("信号 $($w.Signal)% · 信道 $($w.Channel)","收 / 发 $([int]($w.Receive/1000)) / $([int]($w.Transmit/1000)) Mbps")
    } elseif ($w.Error -eq 5) { $radio+='请检查 Windows 位置权限' }
    else { $radio+="无线详细信息不可用 · $($w.Error)" }
  }
  Add-Check 'link' $(if($s.snapshotUnavailable){'skip'}elseif($s.up){'ok'}else{'fail'}) $(if($s.snapshotUnavailable){'未读取'}elseif($s.wifi){'Wi-Fi'}else{'有线'}) $radio
  $lease=if ($s.dhcp) {
    $cfg=Get-CimInstance Win32_NetworkAdapterConfiguration -Filter "InterfaceIndex=$($nic.ifIndex)" -ErrorAction SilentlyContinue
    if ($cfg.DHCPLeaseExpires) { "租约到期 $($cfg.DHCPLeaseExpires.ToString('MM-dd HH:mm'))" } else {'未获取到租期信息'}
  } else { if ($null -eq $s.dhcp) {'未取得 IP 接口信息'} else {'静态配置，不执行 DHCP 续租'} }
  Add-Check 'dhcp' $(if($v -eq 'dhcp'){'fail'}elseif(!$s.dhcp -or !$s.up){'skip'}else{'ok'}) $(if($null -eq $s.dhcp){'未知'}elseif($s.dhcp){'自动'}else{'静态'}) $lease $(if($v -eq 'dhcp'){'renew_dhcp'})
  $ipInfo=if($s.duplicate){'检测到地址冲突'}elseif($s.apipa){'检测到自动私有地址 169.254.x.x'}elseif($s.ip){"$($s.ip)/$($s.prefix)"}else{'没有可用的 IPv4 地址'}
  Add-Check 'address' $(if(!$s.up){'skip'}elseif(!$s.ip){'fail'}elseif($s.duplicate){'warn'}else{'ok'}) 'IPv4' $ipInfo
  $routes=@(Get-NetRoute -DestinationPrefix '0.0.0.0/0' -ErrorAction SilentlyContinue | Sort-Object @{Expression={[long]$_.RouteMetric+[long]$_.InterfaceMetric}})
  $routeInfo=@("默认路由 $($routes.Count) 条")
  if ($routes.Count -and $routes[0].ifIndex -ne $nic.ifIndex) { $routeInfo+='系统首选路由在其他接口，公网检测绑定所选网卡' }
  if ($s.gateway) {
    $ping=Test-PingHost $s.gateway 1 800
    $routeInfo+=$(if($ping.ok){"网关响应 $($ping.avgMs) ms"}else{'网关未响应 Ping，可能限制 ICMP'})
  }
  Add-Check 'gateway' $(if(!$s.ip){'skip'}elseif(!$s.gateway){'warn'}else{'ok'}) $s.gateway $routeInfo
  $probe=$s.probe
  Add-Check 'dns' $(if(!$probe){'skip'}elseif($probe.Dns){'ok'}elseif($v -eq 'dns'){'fail'}else{'warn'}) '系统解析' $(if($s.dns.Count){$s.dns -join ' · '}else{'未配置 IPv4 DNS'})
  $details=@()
  if ($probe) {
    $details+="HTTPS 响应校验：$(if($s.online){'通过'}else{'未通过'}) · TCP：$(if($probe.Tcp){'可达'}else{'未确认'})"
    $details+="并行探测耗时 $($probe.Ms) ms"
  } else { $details+='等待网卡连接并获得 IP 地址' }
  Add-Check 'internet' $(if(!$probe){'skip'}elseif($s.online){'ok'}elseif($s.portal){'warn'}else{'fail'}) $(if($s.online){'公网可用'}else{'未验证'}) $details
  Add-Check 'portal' $(if(!$probe){'skip'}elseif($s.portal){'warn'}else{'ok'}) $probe.Http $(if($s.portal){'检测到登录页或重定向，请先完成认证'}else{'未发现强制登录证据'}) $(if($s.portal){'campus'})
  $proxy=Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Internet Settings' -ErrorAction SilentlyContinue
  $tunnels=@(Get-NetAdapter -ErrorAction SilentlyContinue | Where-Object {$_.Status -eq 'Up' -and $_.InterfaceDescription -match 'VPN|TUN|TAP|WireGuard'})
  Add-Check 'proxy' 'ok' $(if($proxy.ProxyEnable){'代理开启'}else{'代理关闭'}) @("活动隧道接口 $($tunnels.Count) 个","自动配置脚本：$(if($proxy.AutoConfigURL){'开启'}else{'关闭'})")
  $svc=@(Get-Service WlanSvc,icssvc,SharedAccess -ErrorAction SilentlyContinue)
  $stack=@($svc | ForEach-Object { "$($_.Name) · $($_.Status)" })
  $stack+="WinDivert · $(if(Test-Path (Join-Path $DataDir 'WinDivert64.sys')){'已部署'}else{'未发现'})"
  Add-Check 'hotspot_stack' $(if($svc.Count -lt 3){'warn'}else{'ok'}) 'ICS' $stack
  Add-Check 'events' 'info' '近 7 天' $(if($evidence.Count){$evidence}else{'未读取到相关设备事件'})
  $score=@{online=100;missing=0;device=10;link=20;dhcp=35;address=35;duplicate=35;route=45;dns=65;portal=75;unverified=55}[$v]
  $level=if($v -eq 'online'){'ok'}elseif($v -in 'portal','unverified'){'warn'}else{'fail'}
  $data=[ordered]@{verdict=$v;score=$score;level=$level;timestamp=(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')
    name=$s.name;pnpDeviceId=$d.id;wifi=$s.wifi;dhcp=$s.dhcp;checks=@($checks)}
  $data.targets=@(Get-NetAdapter -Physical | Where-Object { $_.PnPDeviceID -match '^(PCI|USB)\\' } |
    ForEach-Object { @{id=$_.PnPDeviceID;name=$_.Name;description=$_.InterfaceDescription} })
  return @{ok=$true;action='diagnose';data=$data;warnings=@($script:Warnings)}
}

function Invoke-CheckedCommand($program,[string[]]$arguments) {
  $text=(& (Join-Path "$env:SystemRoot\System32" $program) @arguments 2>&1 | Out-String).Trim()
  if ($LASTEXITCODE -ne 0) { throw "$program 失败 ($LASTEXITCODE) $text" }
  return $text
}

function Renew-Adapter($nic) {
  $ip=Get-NetIPInterface -InterfaceIndex $nic.ifIndex -AddressFamily IPv4 -ErrorAction Stop
  if ($ip.Dhcp -ne 'Enabled') { throw '静态地址不能续租。' }
  $cfg=Get-CimInstance Win32_NetworkAdapterConfiguration -Filter "InterfaceIndex=$($nic.ifIndex)" -ErrorAction Stop
  if (!$cfg.DHCPEnabled -or [guid]$cfg.SettingID -ne [guid]$nic.InterfaceGuid) { throw 'DHCP 目标已变化。' }
  $r=Invoke-CimMethod -InputObject $cfg -MethodName RenewDHCPLease -ErrorAction Stop
  if ($r.ReturnValue -ne 0) { throw "DHCP 续租失败 ($($r.ReturnValue))" }
}

function Connect-SavedWifi($nic,$profile) {
  if (!$profile -or $profile -match '["\r\n]' -or $nic.Name -match '["\r\n]') { throw '未能读取安全的 Wi-Fi 配置名称。' }
  [void](Invoke-CheckedCommand 'netsh.exe' @('wlan','connect',"name=$profile","interface=$($nic.Name)"))
}

function Restore-SavedNetwork($nic,$saved) {
  if ($saved.id -ne $nic.PnPDeviceID -or !$saved.guid -or [guid]$saved.guid -ne [guid]$nic.InterfaceGuid) { throw '备份中的网卡与当前接口不一致。' }
  $index=$nic.ifIndex
  $current=Get-LinkSnapshot $nic
  if ($saved.dhcp) {
    if (!$current.dhcp) { Set-NetIPInterface -InterfaceIndex $index -AddressFamily IPv4 -Dhcp Enabled -ErrorAction Stop }
  } elseif ($saved.ip -and $saved.addressCount -eq 1) {
    if ($current.ip -and $current.ip -ne $saved.ip) { throw '检测到不同的有效 IP，为防止覆盖，请在系统设置中手动核对。' }
    if (!$current.ip) {
      $options=@{InterfaceIndex=$index;IPAddress=$saved.ip;PrefixLength=$saved.prefix}
      if ($saved.gateway) { $options.DefaultGateway=$saved.gateway }
      New-NetIPAddress @options -ErrorAction Stop | Out-Null
    }
  } else { throw '备份包含多个地址或缺少静态地址，不自动覆盖。' }
  $dns=Get-DnsClientServerAddress -InterfaceIndex $index -AddressFamily IPv4
  if ($saved.staticDns -and $saved.dns.Count) { $dns | Set-DnsClientServerAddress -ServerAddresses $saved.dns -ErrorAction Stop }
  else { $dns | Set-DnsClientServerAddress -ResetServerAddresses -ErrorAction Stop }
  if (!$current.up -and $saved.wireless.Profile) { Connect-SavedWifi $nic $saved.wireless.Profile }
  elseif ($saved.dhcp -and $current.up) { Renew-Adapter $nic }
}

function Invoke-DiagnoseFix {
  $req=Read-InputJson
  if ($req.confirmed -isnot [bool] -or !$req.confirmed -or !$req.pnpDeviceId) { throw '请重新确认操作及目标网卡。' }
  $nic=Get-PhysicalTarget $req.pnpDeviceId
  $action=[string]$req.fixAction
  $text='命令执行完毕，联网情况以复检结果为准。'
  $reboot=$false
  if ($action -notin 'disable_proxy','reconnect_wifi' -and !(Test-Admin)) { throw '需要管理员权限。' }
  switch ($action) {
    'flush_dns' { $text=Invoke-CheckedCommand 'ipconfig.exe' @('/flushdns') }
    'renew_dhcp' { Renew-Adapter $nic }
    'restart_nic' { Restart-NetAdapter -InputObject $nic -Confirm:$false -ErrorAction Stop }
    'reconnect_wifi' {
      Initialize-NetworkApi
      $profile=[Kwifi.DriverApi]::Wireless([guid]$nic.InterfaceGuid).Profile
      Connect-SavedWifi $nic $profile
    }
    'restore_network' {
      Initialize-NetworkApi
      $dir=Get-BackupPath $req.backupId
      $meta=Read-Record (Join-Path $dir 'meta.json')
      if (!$meta.link -or $meta.pnpDeviceId -ne $nic.PnPDeviceID) { throw '此备份没有匹配的网络快照。' }
      Restore-SavedNetwork $nic $meta.link
    }
    'disable_proxy' {
      Set-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Internet Settings' -Name ProxyEnable -Value 0 -ErrorAction Stop
    }
    'restart_hotspot_svc' {
      foreach ($name in 'WlanSvc','SharedAccess','icssvc') {
        $svc=Get-Service -Name $name -ErrorAction Stop
        if ($svc.Status -eq 'Running') { Restart-Service -InputObject $svc -ErrorAction Stop }
        else { Start-Service -InputObject $svc -ErrorAction Stop }
      }
    }
    'reset_winsock' {
      $text=Invoke-CheckedCommand 'netsh.exe' @('winsock','reset')
      $reboot=$true
    }
    default { throw '未知修复操作。' }
  }
  return @{ok=$true;data=@{fixAction=$action;output=$text;needsReboot=$reboot}}
}
