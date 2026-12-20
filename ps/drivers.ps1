# Read-only preparation and a separate, explicitly confirmed transaction.
function Write-Record($file,$data) {
  $tmp="$file.$([guid]::NewGuid().ToString('N')).tmp"
  [IO.File]::WriteAllText($tmp,($data | ConvertTo-Json -Depth 10 -Compress),[Text.UTF8Encoding]::new($false))
  if ([IO.File]::Exists($file)) { [IO.File]::Replace($tmp,$file,"$file.previous") }
  else { [IO.File]::Move($tmp,$file) }
}

function Read-Record($file) {
  return [IO.File]::ReadAllText($file,[Text.Encoding]::UTF8) | ConvertFrom-Json
}

function New-PrivateFolder($parent) {
  $path=Join-Path (Join-Path $DataDir $parent) ([guid]::NewGuid().ToString('N'))
  [void](New-Item -ItemType Directory -Path $path -Force -ErrorAction Stop)
  return $path
}

function Get-BackupPath([string]$id) {
  if ($id -notmatch '^(?:[0-9a-f]{32}|\d{8}-\d{6}_[A-Za-z0-9_-]+_[0-9.]+)$') { throw '无效的备份编号。' }
  $path=Join-Path (Join-Path $DataDir 'driver-backups') $id
  $item=Get-Item -LiteralPath $path -ErrorAction Stop
  if (!$item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw '备份目录异常。' }
  return $path
}

function Get-MatchingPackage($folder,$device,[string]$version) {
  if ($version -notmatch '^\d+\.\d+\.\d+\.\d+$') { throw '缺少有效驱动版本。' }
  $files=@(Get-ChildItem -LiteralPath $folder -Recurse -Force)
  if ($files | Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint }) { throw '驱动包包含异常链接。' }
  $infs=@($files | Where-Object Extension -eq '.inf')
  if (!$infs.Count -or $infs.Count -gt 100) { throw '未找到有效驱动包或包内 INF 过多。' }
  $candidates=@(foreach ($inf in $infs) {
    $candidate=[Kwifi.DriverApi]::Probe($device.id,$inf.FullName,$version,$device.hardware)
    if ($candidate) {
      [Kwifi.DriverApi]::Verify($inf.FullName)
      $candidate
    }
  })
  if ($candidates.Count -ne 1) { throw "匹配到 $($candidates.Count) 个可用 INF，无法唯一确定目标驱动，已停止。" }
  return $candidates[0]
}

function Get-Manifest($folder) {
  $entries=@(Get-ChildItem -LiteralPath $folder -File -Recurse -Force | Where-Object { $_.FullName -ne (Join-Path $folder 'meta.json') } | Sort-Object FullName |
    ForEach-Object { $_.FullName.Substring($folder.Length) + ':' + (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash })
  return $entries -join '|'
}

function Save-DriverBackup($device,$link) {
  if ($device.inf -notmatch '^oem\d+\.inf$' -or !$device.version) { throw '当前驱动无法导出，已阻止切换。' }
  $dir=New-PrivateFolder 'driver-backups'
  $id=Split-Path $dir -Leaf
  $out=& "$env:SystemRoot\System32\pnputil.exe" /export-driver $device.inf $dir 2>&1
  if ($LASTEXITCODE -ne 0) { throw "驱动备份失败，未更改设备。$out" }
  $pkg=Get-MatchingPackage $dir $device $device.version
  if (!(Get-ChildItem -LiteralPath $dir -Recurse -Filter '*.sys' -File)) { throw '备份缺少驱动文件。' }
  $meta=[ordered]@{
    id=$id; nicName=$link.name; pnpDeviceId=$device.id; driverVersion=$device.version; infName=$device.inf
    hardware=$pkg.Hardware; rank=$pkg.Rank; createdAt=(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')
    manifest=(Get-Manifest $dir); link=$link
  }
  Write-Record (Join-Path $dir 'meta.json') $meta
  return $meta
}

function Get-BackupPackage($id,$device) {
  $dir=Get-BackupPath $id
  $meta=Read-Record (Join-Path $dir 'meta.json')
  if ($meta.id -ne $id -or !$device.id -or $meta.pnpDeviceId -ne $device.id) { throw '备份不属于选中的设备。' }
  $pkg=Get-MatchingPackage $dir $device $meta.driverVersion
  if ($meta.manifest -and (Get-Manifest $dir) -cne $meta.manifest) { throw '备份内容发生变化，禁止还原。' }
  return $pkg
}

function Assert-Target($device,$req) {
  if (!$device.present -or !$device.hardware.Count) { throw '设备已移除或硬件标识不可用。' }
  if (!$req.pnpDeviceId -or $device.id -ne $req.pnpDeviceId -or $device.version -ne $req.currentVersion -or $device.inf -ne $req.infName) {
    throw '设备或当前驱动已更改，请重新检测。'
  }
}

function Invoke-DriverPrepare {
  Initialize-NetworkApi
  $req=Read-InputJson
  $nic=Get-PhysicalTarget $req.pnpDeviceId
  $d=Get-DeviceState $nic.PnPDeviceID
  Assert-Target $d $req
  if ($d.code -ne 0) { throw '网卡存在设备错误，请先诊断或使用已验证的本机备份。' }
  $uri=[string]$req.directUrl
  if ($req.sourceType -notin 'official','mirror') { throw '未知的驱动来源。' }
  if ($req.sourceType -ne 'mirror' -or !$uri) {
    if ($req.updateId -notmatch '^[0-9a-f-]{36}$') { throw '无效更新编号。' }
    $base='https://www.catalog.update.microsoft.com'
    if ($req.sourceType -eq 'mirror') {
      if ($req.mirrorUrl -notmatch '^https://' -or ([uri]$req.mirrorUrl).UserInfo) { throw '镜像必须使用 HTTPS。' }
      $base=$req.mirrorUrl
    }
    $uri=Resolve-CatalogDownloadUrl $req.updateId $base
    if (!$uri) { throw '未找到可用的驱动下载地址。' }
    if ($uri -match '^http://([a-z0-9-]+\.)*download\.windowsupdate\.com/') { $uri=$uri.Replace('http://','https://') }
  }
  if ($uri -notmatch '^https://[^/]+/.*\.(cab|zip)(\?.*)?$' -or ([uri]$uri).UserInfo) { throw '只允许通过 HTTPS 下载 CAB 或 ZIP 驱动包。' }
  if ($req.sourceType -ne 'mirror' -and ([uri]$uri).Host -notmatch '\.(windowsupdate\.com|microsoft\.com)$') { throw '非官方驱动地址。' }
  $ext=[IO.Path]::GetExtension(([uri]$uri).AbsolutePath)
  $work=New-PrivateFolder 'driver-cache'
  $pkg=Join-Path $work "package$ext"
  $dir=Join-Path $work 'contents'
  [void](New-Item -ItemType Directory -Path $dir)
  $ProgressPreference='SilentlyContinue'
  Invoke-WebRequest -UseBasicParsing -Uri $uri -OutFile $pkg -TimeoutSec 90 -MaximumRedirection 0 -ErrorAction Stop
  if ($ext -eq '.cab') {
    $out=& "$env:SystemRoot\System32\expand.exe" -F:* $pkg $dir 2>&1
    if ($LASTEXITCODE -ne 0) { throw "解压失败：$out" }
  } else { Expand-Archive -LiteralPath $pkg -DestinationPath $dir -ErrorAction Stop }
  $candidate=Get-MatchingPackage $dir $d $req.version
  $old=[Kwifi.DriverApi]::Probe($d.id,(Join-Path "$env:windir\INF" $d.inf),$d.version,$d.hardware)
  $recommended=$old -and $candidate.Rank -le $old.Rank -and ([version]$candidate.Version -gt [version]$d.version)
  $ticket=Split-Path $work -Leaf
  Write-Record (Join-Path $work 'check.json') @{
    pnpDeviceId=$d.id;currentVersion=$d.version;infName=$d.inf;version=$candidate.Version
    manifest=(Get-Manifest $dir); expires=[datetime]::UtcNow.AddMinutes(30).Ticks
  }
  $link=Get-LinkSnapshot $nic
  return @{ok=$true;data=@{ticket=$ticket;inf=(Split-Path $candidate.Inf -Leaf);provider=$candidate.Provider;
    hardware=$candidate.Hardware;rank=$candidate.Rank;recommended=[bool]$recommended;up=$link.up;online=$link.online;size=(Get-Item $pkg).Length}}
}

function Get-PreparedPackage($req,$device) {
  if (!$req.ticket -or $req.ticket -notmatch '^[0-9a-f]{32}$') { throw '请先完成安装前检查。' }
  $work=Join-Path (Join-Path $DataDir 'driver-cache') $req.ticket
  $check=Read-Record (Join-Path $work 'check.json')
  Assert-Target $device $check
  if ([long]$check.expires -lt [datetime]::UtcNow.Ticks -or $check.version -ne $req.version) { throw '预检已过期，请重新检查。' }
  $dir=Join-Path $work 'contents'
  $candidate=Get-MatchingPackage $dir $device $check.version
  if ((Get-Manifest $dir) -cne $check.manifest) { throw '预检后文件已变化，未安装。' }
  return $candidate
}

function Test-DriverFault($before,$after,$version) {
  return ($before.code -eq 0 -and $after.present -and $after.id -eq $before.id -and
    $after.version -eq $version -and $after.code -in 10,31,37,39,43)
}

function Invoke-Binding($device,$pkg) {
  return [Kwifi.DriverApi]::Apply($device.id,$pkg.Inf,$pkg.Version,$device.hardware)
}

function Wait-DriverRecovery($before,$link,$pkg,[int]$seconds) {
  $clock=[Diagnostics.Stopwatch]::StartNew()
  $stateError=$false; $snapshotError=$false; $faults=0; $renewed=$false; $reconnected=$false; $s=$null
  do {
    Start-Sleep -Seconds 2
    $s=$null
    try { $after=Get-DeviceState $before.id }
    catch {
      if (!$stateError) { Add-Warning "等待设备重新枚举：$($_.Exception.Message)" }
      $stateError=$true; $after=$null; $faults=0
      continue
    }
    $matchesInf=$after.inf -eq (Split-Path $pkg.Inf -Leaf)
    if ($matchesInf -and (Test-DriverFault $before $after $pkg.Version)) { $faults++ } else { $faults=0 }
    if ($matchesInf -and $after.present -and $after.code -eq 0 -and $after.version -eq $pkg.Version) {
      $nic=Get-NetAdapter -Physical -ErrorAction SilentlyContinue | Where-Object PnPDeviceID -eq $before.id | Select-Object -First 1
      if ($nic) {
        try { $s=Get-LinkSnapshot $nic }
        catch {
          # The adapter can reappear before its TCP/IP interface is ready.
          if (!$snapshotError) { Add-Warning "等待网卡重新初始化：$($_.Exception.Message)" }
          $snapshotError=$true
          continue
        }
        if (!$link.up -or $s.online -or $s.portal -or (!$link.online -and $s.up -and $s.ip)) { break }
        if (!$s.up -and $link.wireless.Profile -and !$reconnected -and $clock.Elapsed.TotalSeconds -ge 6) {
          $reconnected=$true
          try { Connect-SavedWifi $nic $link.wireless.Profile } catch { Add-Warning $_.Exception.Message }
        }
        if ($s.up -and !$s.ip -and $s.dhcp -and $link.dhcp -and !$renewed -and $clock.Elapsed.TotalSeconds -ge 12) {
          $renewed=$true
          try { Renew-Adapter $nic } catch { Add-Warning $_.Exception.Message }
        }
      }
    }
  } while ($clock.Elapsed.TotalSeconds -lt $seconds)
  $result=if (!$s) {'unverified'} else {Get-NetworkVerdict $after $s}
  return @{verified=[bool]$s;fault=($faults -ge 2);state=$after;network=$result;online=[bool]$s.online}
}

function Invoke-DriverTransaction([bool]$rollback) {
  if (!(Test-Admin)) { throw '需要管理员权限。' }
  Initialize-NetworkApi
  $req=Read-InputJson
  $nic=Get-PhysicalTarget $req.pnpDeviceId
  if ($req.confirmed -isnot [bool] -or !$req.confirmed) { throw '需要确认设备及目标版本。' }
  $d=Get-DeviceState $nic.PnPDeviceID
  Assert-Target $d $req
  if (!$rollback -and $d.code -ne 0) { throw '预检后网卡出现故障，请先诊断。' }
  if ($rollback) { $pkg=Get-BackupPackage $req.backupId $d }
  else { $pkg=Get-PreparedPackage $req $d }
  $seconds=[int](Get-Field $req 'timeout' 90)
  if ($seconds -lt 30 -or $seconds -gt 300) { throw '恢复等待时间必须在 30–300 秒之间。' }
  $link=Get-LinkSnapshot $nic
  if ($link.up -and $link.wifi -and !$link.wireless.Profile) {
    Add-Warning '无法获取原 Wi-Fi 配置名，若 Windows 未自动重连，请手动连接。'
  }
  $backup=Save-DriverBackup $d $link
  $fresh=Get-DeviceState $d.id
  Assert-Target $fresh $req
  if ($fresh.code -ne $d.code) { throw '备份期间设备状态已变化，已取消切换。' }
  $record=[ordered]@{name=$link.name;device=$d.id;oldVersion=$d.version;targetVersion=$pkg.Version;
    backupId=$backup.id;when=(Get-Date -Format 'yyyy-MM-dd HH:mm:ss');status='applying';network='unknown';
    operation=$(if($rollback){'rollback'}else{'install'});onlineBefore=$link.online}
  $file=Join-Path (New-PrivateFolder 'driver-history') 'result.json'
  Write-Record $file $record
  try {
    $bound=Invoke-Binding $fresh $pkg
    if ($bound.Reboot) {
      $record.status='reboot'
    } else {
      $r=Wait-DriverRecovery $fresh $link $bound $seconds
      $record.network=$r.network
      $record.installedVersion=$r.state.version
      if (!$rollback -and $r.fault -and $req.autoRollback -is [bool] -and $req.autoRollback) {
        $now=Get-DeviceState $d.id
        if (!(Test-DriverFault $fresh $now $pkg.Version) -or $now.inf -ne (Split-Path $bound.Inf -Leaf)) { throw '网卡状态已变化，取消自动回滚。' }
        $restore=Get-BackupPackage $backup.id $now
        $restored=Invoke-Binding $now $restore
        $record.status='rollback_reboot'
        if (!$restored.Reboot) {
          $check=Wait-DriverRecovery $now $link $restored $seconds
          if (!$check.verified) { throw '自动回滚未通过复检，请查看设备管理器。' }
          $record.installedVersion=$check.state.version
          $record.network=$check.network
          $record.status='restored'
        }
      } elseif (!$r.verified) { throw "驱动复检失败，版本 $($r.state.version)，设备代码 $($r.state.code)。" }
      elseif ($r.online) { $record.status='online' }
      else { $record.status='offline' }
    }
    return @{ok=$true;data=$record;warnings=@($script:Warnings)}
  } catch {
    $record.status='failed'; $record.error=$_.Exception.Message
    return @{ok=$false;error=$record.error;data=$record;warnings=@($script:Warnings)}
  } finally { Write-Record $file $record }
}

function Get-DriverHistory {
  $root=Join-Path $DataDir 'driver-history'
  if (!(Test-Path -LiteralPath $root)) { return }
  Get-ChildItem -LiteralPath $root -Directory | Sort-Object LastWriteTime -Descending | Select-Object -First 30 | ForEach-Object {
    $file=Join-Path $_.FullName 'result.json'
    if (Test-Path -LiteralPath $file) {
      try { Read-Record $file } catch { Add-Warning '有历史记录无法读取。' }
    }
  }
}
