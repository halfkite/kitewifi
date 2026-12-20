<#
  kitewifi tools - NIC detection, official/mirror driver management, and network diagnostics.
  Windows PowerShell 5.1. Prints exactly one JSON object on stdout.
#>
[CmdletBinding()]
param(
  [Parameter(Mandatory = $true)]
  [ValidateSet('nics','driver-search','driver-prepare','driver-install','driver-backups','driver-rollback','diagnose','diagnose-fix')]
  [string]$Action,

  [string]$InputFile = '',
  [string]$DataDir = ''
)

$ErrorActionPreference = 'Stop'
try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch { }
try { [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12 } catch { }

if (-not $DataDir) {
  $localApp = $env:LOCALAPPDATA
  if (-not $localApp) { $localApp = Join-Path $env:USERPROFILE 'AppData\Local' }
  $DataDir = Join-Path $localApp 'Kwifi\data'
}

$script:Warnings = New-Object System.Collections.ArrayList
function Add-Warning([string]$m) { [void]$script:Warnings.Add($m) }

function Test-Admin {
  $id = [Security.Principal.WindowsIdentity]::GetCurrent()
  (New-Object Security.Principal.WindowsPrincipal($id)).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

function Read-InputJson {
  if (-not $InputFile -or -not (Test-Path $InputFile)) { return @{} }
  $raw = [System.IO.File]::ReadAllText($InputFile, [System.Text.Encoding]::UTF8)
  if (-not $raw -or -not $raw.Trim()) { return @{} }
  try {
    $obj = $raw | ConvertFrom-Json
    return $obj
  } catch {
    throw "invalid JSON input: $($_.Exception.Message)"
  }
}

function Get-Field($obj, [string]$name, $default = $null) {
  if ($null -eq $obj) { return $default }
  if ($obj -is [hashtable]) {
    if ($obj.ContainsKey($name) -and $null -ne $obj[$name]) { return $obj[$name] }
    return $default
  }
  $p = $obj.PSObject.Properties[$name]
  if ($null -ne $p -and $null -ne $p.Value) { return $p.Value }
  return $default
}

function Get-OsInfo {
  $cv = Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion' -ErrorAction SilentlyContinue
  $build = 0
  try { $build = [int]$cv.CurrentBuildNumber } catch { }
  $isWin11 = ($build -ge 22000)
  $disp = ''
  if ($cv -and $cv.DisplayVersion) { $disp = [string]$cv.DisplayVersion }
  elseif ($cv -and $cv.ReleaseId) { $disp = [string]$cv.ReleaseId }
  $arch = [string]$env:PROCESSOR_ARCHITECTURE
  if (-not $arch) { $arch = 'AMD64' }
  [ordered]@{
    isWin11        = $isWin11
    osLabel        = $(if ($isWin11) { "Windows 11 $disp".Trim() } else { "Windows 10 $disp".Trim() })
    build          = $build
    displayVersion = $disp
    arch           = $arch
  }
}

function Resolve-VendorInfo([string]$hwid, [string]$desc, [string]$provider) {
  $vid = ''
  if ($hwid -match 'VEN_([0-9A-Fa-f]{4})') { $vid = $Matches[1].ToUpperInvariant() }
  elseif ($hwid -match 'VID_([0-9A-Fa-f]{4})') { $vid = $Matches[1].ToUpperInvariant() }

  $map = @{
    '8086' = @{ name = 'Intel';    url = 'https://www.intel.com/content/www/us/en/download-center/home.html' }
    '8087' = @{ name = 'Intel';    url = 'https://www.intel.com/content/www/us/en/download-center/home.html' }
    '10EC' = @{ name = 'Realtek';  url = 'https://www.realtek.com/Download/List?cate_id=584' }
    '0BDA' = @{ name = 'Realtek';  url = 'https://www.realtek.com/Download/List?cate_id=585' }
    '14C3' = @{ name = 'MediaTek'; url = 'https://www.mediatek.com/products/broadband-wifi' }
    '0E8D' = @{ name = 'MediaTek'; url = 'https://www.mediatek.com/products/broadband-wifi' }
    '17CB' = @{ name = 'Qualcomm'; url = 'https://www.qualcomm.com/support' }
    '168C' = @{ name = 'Qualcomm'; url = 'https://www.qualcomm.com/support' }
    '0CF3' = @{ name = 'Qualcomm'; url = 'https://www.qualcomm.com/support' }
    '14E4' = @{ name = 'Broadcom'; url = 'https://www.broadcom.com/support/download-search' }
    '1D6A' = @{ name = 'Marvell';  url = 'https://www.marvell.com/support/downloads.html' }
    '1B4B' = @{ name = 'Marvell';  url = 'https://www.marvell.com/support/downloads.html' }
    '1969' = @{ name = 'Qualcomm Atheros'; url = 'https://www.qualcomm.com/support' }
  }

  $name = ''
  $url = 'https://www.catalog.update.microsoft.com/'
  if ($vid -and $map.ContainsKey($vid)) {
    $name = $map[$vid].name
    $url = $map[$vid].url
  } elseif ($desc -match 'Intel|AX\d+|AC-\d+|BE\d+') {
    $name = 'Intel'
    $url = $map['8086'].url
  } elseif ($desc -match 'Realtek|RTL\d+') {
    $name = 'Realtek'
    $url = $map['10EC'].url
  } elseif ($desc -match 'MediaTek|MT\d+|RZ6') {
    $name = 'MediaTek'
    $url = $map['14C3'].url
  } elseif ($desc -match 'Qualcomm|Atheros|FastConnect|QCA') {
    $name = 'Qualcomm'
    $url = $map['17CB'].url
  } elseif ($desc -match 'Broadcom|BCM') {
    $name = 'Broadcom'
    $url = $map['14E4'].url
  } elseif ($provider) {
    $name = $provider
  } else {
    $name = 'Unknown'
  }

  @{ vendorId = $vid; vendorName = $name; vendorSupportUrl = $url }
}

function Convert-SizeToBytes([string]$sizeText) {
  if (-not $sizeText) { return 0 }
  $tokens = $sizeText.Trim() -split '\s+'
  if ($tokens.Count -gt 0) {
    $last = $tokens[$tokens.Count - 1]
    if ($last -match '^\d+$') { return [int64]$last }
  }
  if ($sizeText -match '([\d\.]+)\s*(KB|MB|GB)') {
    $n = [double]$Matches[1]
    switch ($Matches[2]) {
      'KB' { return [int64]($n * 1024) }
      'MB' { return [int64]($n * 1048576) }
      'GB' { return [int64]($n * 1073741824) }
    }
  }
  return 0
}

function Format-DriverSize([string]$sizeText) {
  if (-not $sizeText) { return '' }
  if ($sizeText -match '^([\d\.]+\s*(?:B|KB|MB|GB))') { return $Matches[1] }
  return $sizeText
}

function Parse-VersionSafe([string]$v) {
  if (-not $v) { return [version]'0.0.0.0' }
  if ($v -match '(\d+\.\d+\.\d+\.\d+)') {
    try { return [version]$Matches[1] } catch { }
  }
  if ($v -match '(\d+\.\d+\.\d+)') {
    try { return [version]"$($Matches[1]).0" } catch { }
  }
  return [version]'0.0.0.0'
}

function Compare-DriverVer([string]$a, [string]$b) {
  $va = Parse-VersionSafe $a
  $vb = Parse-VersionSafe $b
  return $va.CompareTo($vb)
}

function Get-WifiDriverMap {
  $map = @{}
  try {
    $raw = & netsh.exe wlan show drivers 2>&1 | Out-String
    $blocks = $raw -split '(?m)^\s*(?:Interface name|接口名称)\s*[:：]'
    foreach ($blk in $blocks) {
      if (-not $blk.Trim()) { continue }
      $lines = $blk -split "`r?`n"
      $iface = $lines[0].Trim()
      $radio = ''
      $ver = ''
      foreach ($ln in $lines) {
        if ($ln -match '(?:Radio types supported|支持的无线电类型)\s*[:：]\s*(.+)$') { $radio = ($Matches[1].Trim() -replace '\s+', ' ') }
        elseif ($ln -match 'Version\s*:\s*(.+)$') { $ver = $Matches[1].Trim() }
      }
      if ($iface) {
        $map[$iface] = @{ radio = $radio; version = $ver }
      }
    }
  } catch { }
  return $map
}

function Invoke-Nics {
  $os = Get-OsInfo
  $adapters = @(Get-NetAdapter -ErrorAction SilentlyContinue)
  $signed = @(Get-CimInstance Win32_PnPSignedDriver -Filter "DeviceClass='NET'" -Property DeviceID,InfName,DriverVersion,DriverDate,DriverProviderName -ErrorAction SilentlyContinue)
  $entities = @(Get-CimInstance Win32_PnPEntity -Filter "PNPClass='Net'" -Property DeviceID,Name,HardwareID,ConfigManagerErrorCode -ErrorAction SilentlyContinue)
  $netIfaces = @([System.Net.NetworkInformation.NetworkInterface]::GetAllNetworkInterfaces())
  $wifiMap = Get-WifiDriverMap

  $signedById = @{}
  foreach ($s in $signed) {
    if ($s.DeviceID) { $signedById[$s.DeviceID.ToUpperInvariant()] = $s }
  }
  $entityById = @{}
  foreach ($e in $entities) {
    if ($e.DeviceID) { $entityById[$e.DeviceID.ToUpperInvariant()] = $e }
  }
  $ipByGuid = @{}
  foreach ($ni in $netIfaces) {
    if ($ni.Id) { $ipByGuid[$ni.Id.Trim('{}').ToUpperInvariant()] = $ni }
  }

  $list = New-Object System.Collections.ArrayList
  foreach ($a in $adapters) {
    $pnp = [string]$a.PnPDeviceID
    $key = $pnp.ToUpperInvariant()
    $drv = if ($signedById.ContainsKey($key)) { $signedById[$key] } else { $null }
    $ent = if ($entityById.ContainsKey($key)) { $entityById[$key] } else { $null }
    $guidKey = ([string]$a.InterfaceGuid).Trim('{}').ToUpperInvariant()
    $ni = if ($guidKey -and $ipByGuid.ContainsKey($guidKey)) { $ipByGuid[$guidKey] } else { $null }

    $hwIds = @()
    if ($ent -and $ent.HardwareID) { $hwIds = @($ent.HardwareID) }
    if ($hwIds.Count -eq 0 -and $pnp) { $hwIds = @($pnp) }

    $primaryHwid = ''
    foreach ($h in $hwIds) {
      if ($h -match '^(PCI\\VEN_[0-9A-Fa-f]{4}&DEV_[0-9A-Fa-f]{4})') {
        $primaryHwid = $Matches[1].ToUpperInvariant()
        break
      }
      if ($h -match '^(USB\\VID_[0-9A-Fa-f]{4}&PID_[0-9A-Fa-f]{4})') {
        $primaryHwid = $Matches[1].ToUpperInvariant()
        break
      }
    }
    if (-not $primaryHwid -and $hwIds.Count -gt 0) { $primaryHwid = [string]$hwIds[0] }

    $drvDate = ''
    if ($drv -and $drv.DriverDate) {
      try {
        if ($drv.DriverDate -is [datetime]) { $drvDate = $drv.DriverDate.ToString('yyyy-MM-dd') }
        else { $drvDate = [string]$drv.DriverDate }
      } catch { }
    } elseif ($a.DriverDate) {
      $drvDate = [string]$a.DriverDate
    }

    $drvVer = if ($drv -and $drv.DriverVersion) { [string]$drv.DriverVersion } elseif ($a.DriverVersion) { [string]$a.DriverVersion } else { '' }
    $drvProv = if ($drv -and $drv.DriverProviderName) { [string]$drv.DriverProviderName } elseif ($a.DriverProvider) { [string]$a.DriverProvider } else { '' }
    $infName = if ($drv -and $drv.InfName) { [string]$drv.InfName } else { '' }
    $errCode = if ($ent -and $null -ne $ent.ConfigManagerErrorCode) { [int]$ent.ConfigManagerErrorCode } else { 0 }

    $desc = [string]$a.InterfaceDescription
    $media = 'other'
    if ($a.NdisPhysicalMedium -eq 9 -or $a.Name -match 'Wi-Fi|WLAN|Wireless' -or $desc -match 'Wi-Fi|Wireless|WLAN|802\.11') {
      $media = 'wifi'
    } elseif ($a.NdisPhysicalMedium -eq 14 -or $desc -match 'Ethernet|GbE|LAN|PCIe.*Controller|I225|I219|RTL81') {
      $media = 'ethernet'
    }

    $isPhysical = [bool]$a.HardwareInterface -or ($pnp -match '^(PCI|USB)\\')
    if (-not $isPhysical -and ($desc -match 'Virtual|Loopback|TAP|TUN|Hyper-V|VMware|VirtualBox|WAN Miniport|Kernel Debug|Wi-Fi Direct Virtual')) {
      $isPhysical = $false
    }

    $ipv4 = @()
    $gw = @()
    $dns = @()
    if ($ni) {
      try {
        $props = $ni.GetIPProperties()
        $ipv4 = @($props.UnicastAddresses | Where-Object { $_.Address.AddressFamily -eq 'InterNetwork' } | ForEach-Object { $_.Address.ToString() })
        $gw = @($props.GatewayAddresses | Where-Object { $_.Address.AddressFamily -eq 'InterNetwork' } | ForEach-Object { $_.Address.ToString() })
        $dns = @($props.DnsAddresses | Where-Object { $_.AddressFamily -eq 'InterNetwork' } | ForEach-Object { $_.ToString() } | Select-Object -Unique)
      } catch { }
    }

    $vinfo = Resolve-VendorInfo -hwid $primaryHwid -desc $desc -provider $drvProv
    $wifiStd = if ($wifiMap.ContainsKey($a.Name)) { $wifiMap[$a.Name].radio } else { '' }

    $speedMbps = 0
    if ($a.LinkSpeed) {
      if ($a.LinkSpeed -match '([\d\.]+)\s*Gbps') { $speedMbps = [int]([double]$Matches[1] * 1000) }
      elseif ($a.LinkSpeed -match '([\d\.]+)\s*Mbps') { $speedMbps = [int][double]$Matches[1] }
    }

    [void]$list.Add([ordered]@{
      name             = [string]$a.Name
      description      = $desc
      status           = [string]$a.Status
      isPhysical       = [bool]$isPhysical
      mediaType        = $media
      speedMbps        = $speedMbps
      linkSpeed        = [string]$a.LinkSpeed
      mac              = [string]$a.MacAddress
      ipv4             = $ipv4
      gateway          = $gw
      dns              = $dns
      pnpDeviceId      = $pnp
      hardwareIds      = $hwIds
      primaryHwid      = $primaryHwid
      vendorId         = $vinfo.vendorId
      vendorName       = $vinfo.vendorName
      vendorSupportUrl = $vinfo.vendorSupportUrl
      driverVersion    = $drvVer
      driverDate       = $drvDate
      driverProvider   = $drvProv
      infName          = $infName
      errorCode        = $errCode
      wifiStandards    = $wifiStd
    })
  }

  $sorted = @($list | Sort-Object -Property @{ Expression = { if ($_.isPhysical) { 0 } else { 1 } } }, @{ Expression = { if ($_.status -eq 'Up') { 0 } else { 1 } } }, name)

  [ordered]@{
    ok       = $true
    action   = 'nics'
    data     = [ordered]@{
      admin  = (Test-Admin)
      osInfo = $os
      nics   = $sorted
    }
    warnings = @($script:Warnings)
    error    = $null
  }
}

function Search-CatalogBase([string]$baseUrl, [string]$searchTerm, [string]$sourceType, [bool]$isWin11) {
  $baseUrl = $baseUrl.TrimEnd('/')
  $url = "$baseUrl/Search.aspx?q=" + [Uri]::EscapeDataString($searchTerm)
  $resp = Invoke-WebRequest -Uri $url -UseBasicParsing -TimeoutSec 18
  $html = [string]$resp.Content
  $rows = [regex]::Matches($html, '<tr id="([0-9a-fA-F-]{36})_R(\d+)"[^>]*>(.*?)</tr>', [System.Text.RegularExpressions.RegexOptions]::Singleline)
  $items = New-Object System.Collections.ArrayList
  foreach ($r in $rows) {
    $uid = $r.Groups[1].Value
    $cells = @([regex]::Matches($r.Groups[3].Value, '<td[^>]*>(.*?)</td>', [System.Text.RegularExpressions.RegexOptions]::Singleline) |
      ForEach-Object { ([regex]::Replace($_.Groups[1].Value, '<[^>]+>', '') -replace '\s+', ' ').Trim() })
    if ($cells.Count -lt 7) { continue }
    $title = [System.Net.WebUtility]::HtmlDecode($cells[1])
    $products = [System.Net.WebUtility]::HtmlDecode($cells[2])
    $cls = [System.Net.WebUtility]::HtmlDecode($cells[3])
    $dateRaw = $cells[4]
    $ver = $cells[5]
    if (-not $ver -or $ver -eq 'n/a') {
      if ($title -match '(\d+\.\d+\.\d+\.\d+)') { $ver = $Matches[1] }
      else { $ver = '' }
    }
    if (-not $ver) { continue }
    # skip mismatched ARM64 packages on x64 hosts unless explicitly needed
    if ($env:PROCESSOR_ARCHITECTURE -ne 'ARM64' -and $title -match '\bARM64\b' -and $title -notmatch '\b(x64|AMD64)\b') {
      continue
    }
    $sizeHuman = Format-DriverSize $cells[6]
    $sizeBytes = Convert-SizeToBytes $cells[6]

    $osMatchScore = 0
    if ($isWin11 -and $products -match 'Windows 11') { $osMatchScore += 2 }
    elseif (-not $isWin11 -and $products -match 'Windows 10') { $osMatchScore += 2 }
    if ($products -match '24H2|25H2') { $osMatchScore += 1 }

    [void]$items.Add([ordered]@{
      updateId     = $uid
      title        = $title
      products     = $products
      classification = $cls
      date         = $dateRaw
      version      = $ver
      size         = $sizeHuman
      sizeBytes    = $sizeBytes
      directUrl    = ''
      sourceType   = $sourceType
      sourceLabel  = $(if ($sourceType -eq 'mirror') { 'Catalog Mirror' } else { 'Microsoft Update Catalog' })
      osMatchScore = $osMatchScore
    })
  }
  return ,$items
}

function Search-JsonMirror([string]$mirrorUrl, [string]$hwid, [string]$query) {
  $resp = Invoke-WebRequest -Uri $mirrorUrl -UseBasicParsing -TimeoutSec 15
  $parsed = $resp.Content | ConvertFrom-Json
  $rawList = @()
  if ($parsed -is [System.Array]) { $rawList = $parsed }
  elseif ($parsed -and $parsed.PSObject.Properties['drivers']) { $rawList = @($parsed.drivers) }
  elseif ($parsed -and $parsed.PSObject.Properties['data']) { $rawList = @($parsed.data) }

  $items = New-Object System.Collections.ArrayList
  foreach ($d in $rawList) {
    $dhw = [string](Get-Field $d 'hwid' '')
    if ($dhw -and $hwid -and ($hwid -notlike "*$dhw*") -and ($dhw -notlike "*$hwid*")) { continue }
    $ver = [string](Get-Field $d 'version' '')
    $url = [string](Get-Field $d 'url' '')
    if (-not $ver -or -not $url) { continue }
    [void]$items.Add([ordered]@{
      updateId       = [string](Get-Field $d 'id' "mirror-$ver")
      title          = [string](Get-Field $d 'title' "$query ($ver)")
      products       = [string](Get-Field $d 'os' 'Windows 10 / 11')
      classification = 'Mirror Driver'
      date           = [string](Get-Field $d 'date' '')
      version        = $ver
      size           = [string](Get-Field $d 'size' '')
      sizeBytes      = [int64](Get-Field $d 'sizeBytes' 0)
      directUrl      = $url
      sourceType     = 'mirror'
      sourceLabel    = 'Custom Mirror'
      osMatchScore   = 3
    })
  }
  return ,$items
}

function Invoke-DriverSearch {
  $in = Read-InputJson
  $hwid = [string](Get-Field $in 'hwid' '')
  $query = [string](Get-Field $in 'query' '')
  $currentVer = [string](Get-Field $in 'currentVersion' '')
  $source = [string](Get-Field $in 'source' 'both')
  $mirrorUrl = [string](Get-Field $in 'mirrorUrl' '')
  $customVer = [string](Get-Field $in 'customVersion' '')

  if (-not $hwid -and -not $query) { throw 'hwid or query is required' }
  $os = Get-OsInfo
  if ($mirrorUrl -and $source -ne 'official' -and ($mirrorUrl -notmatch '^https://' -or ([uri]$mirrorUrl).UserInfo)) {
    throw '镜像源必须为不含凭据的 HTTPS 地址。'
  }
  $byVer = @{}

  $mergeItems = {
    param($list)
    foreach ($it in $list) {
      $k = "$($it.sourceType)|$($it.version)|$($it.updateId)"
      if (-not $byVer.ContainsKey($k)) {
        $byVer[$k] = $it
      } else {
        if ($it.osMatchScore -gt $byVer[$k].osMatchScore) {
          $byVer[$k] = $it
        }
      }
    }
  }

  $queries = New-Object System.Collections.ArrayList
  if ($customVer -and $hwid) {
    [void]$queries.Add("$hwid $customVer")
  }
  if ($hwid) {
    if ($os.isWin11) {
      if ($os.displayVersion) { [void]$queries.Add("$hwid Windows 11 $($os.displayVersion)") }
      [void]$queries.Add("$hwid Windows 11 24H2")
      [void]$queries.Add("$hwid Windows 11 22H2")
      [void]$queries.Add("$hwid Windows 10")
      [void]$queries.Add("$hwid")
    } else {
      [void]$queries.Add("$hwid Windows 10")
      [void]$queries.Add("$hwid")
    }
  }
  $uniqueQueries = @($queries | Select-Object -Unique | Select-Object -First 5)

  if ($source -eq 'official' -or $source -eq 'both') {
    $foundAny = $false
    foreach ($q in $uniqueQueries) {
      try {
        $res = Search-CatalogBase -baseUrl 'https://www.catalog.update.microsoft.com' -searchTerm $q -sourceType 'official' -isWin11 $os.isWin11
        if ($res.Count -gt 0) {
          $foundAny = $true
          & $mergeItems $res
        }
      } catch {
        Add-Warning "official catalog query '$q' failed: $($_.Exception.Message)"
      }
    }
    if (-not $foundAny -and $query) {
      try {
        $res = Search-CatalogBase -baseUrl 'https://www.catalog.update.microsoft.com' -searchTerm $query -sourceType 'official' -isWin11 $os.isWin11
        & $mergeItems $res
      } catch {
        Add-Warning "official fallback query failed: $($_.Exception.Message)"
      }
    }
  }

  if ($mirrorUrl -and ($source -eq 'mirror' -or $source -eq 'both')) {
    try {
      if ($mirrorUrl -match '\.json(\?|$)') {
        $mres = Search-JsonMirror -mirrorUrl $mirrorUrl -hwid $hwid -query $query
        & $mergeItems $mres
      } else {
        $probe = $mirrorUrl.TrimEnd('/')
        $q0 = if ($uniqueQueries.Count -gt 0) { $uniqueQueries[0] } else { $query }
        $mres = Search-CatalogBase -baseUrl $probe -searchTerm $q0 -sourceType 'mirror' -isWin11 $os.isWin11
        & $mergeItems $mres
      }
    } catch {
      Add-Warning "mirror query failed: $($_.Exception.Message)"
    }
  }

  $sorted = @($byVer.Values | Sort-Object -Property @{ Expression = { Parse-VersionSafe $_.version }; Descending = $true })
  $topVer = if ($sorted.Count -gt 0) { $sorted[0].version } else { '' }

  $outList = New-Object System.Collections.ArrayList
  foreach ($d in $sorted) {
    $rel = 'other'
    if ($currentVer) {
      $cmp = Compare-DriverVer $d.version $currentVer
      if ($cmp -gt 0) { $rel = 'newer' }
      elseif ($cmp -eq 0) { $rel = 'current' }
      else { $rel = 'older' }
    }
    $d['isLatest'] = ($d.version -eq $topVer)
    $d['isCurrent'] = ($currentVer -and ($d.version -eq $currentVer))
    $d['relation'] = $rel
    [void]$outList.Add($d)
  }

  [ordered]@{
    ok       = $true
    action   = 'driver-search'
    data     = [ordered]@{
      osInfo           = $os
      hwid             = $hwid
      currentVersion   = $currentVer
      total            = $outList.Count
      mirrorConfigured = [bool]$mirrorUrl
      drivers          = $outList
    }
    warnings = @($script:Warnings)
    error    = $null
  }
}

function Resolve-CatalogDownloadUrl([string]$updateId, [string]$baseUrl = 'https://www.catalog.update.microsoft.com') {
  $baseUrl = $baseUrl.TrimEnd('/')
  $jsonArr = "[{`"size`":0,`"languages`":`"`",`"uidInfo`":`"$updateId`",`"updateID`":`"$updateId`"}]"
  $body = 'updateIDs=' + [Uri]::EscapeDataString($jsonArr) +
          '&updateIDsBlockedForImport=&wsusApiPresent=&contentImport=&sku=&serverName=&ssl=&portNumber=&version='
  $dl = Invoke-WebRequest -Uri "$baseUrl/DownloadDialog.aspx" -Method Post -Body $body -ContentType 'application/x-www-form-urlencoded' -UseBasicParsing -TimeoutSec 20
  $urls = @([regex]::Matches([string]$dl.Content, 'https?://[^\s''"]+\.(cab|zip|msu|exe)', [System.Text.RegularExpressions.RegexOptions]::IgnoreCase) |
    ForEach-Object { $_.Value } | Select-Object -Unique)
  if ($urls.Count -eq 0) { return '' }
  $cab = $urls | Where-Object { $_ -match '\.cab$' } | Select-Object -First 1
  if ($cab) { return $cab }
  return $urls[0]
}

. (Join-Path $PSScriptRoot 'health.ps1')
. (Join-Path $PSScriptRoot 'drivers.ps1')

function Invoke-DriverBackups {
  $backupRoot = Join-Path $DataDir 'driver-backups'
  $list = New-Object System.Collections.ArrayList
  if (Test-Path $backupRoot) {
    $dirs = Get-ChildItem -Path $backupRoot -Directory -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending
    foreach ($d in $dirs) {
      $metaFile = Join-Path $d.FullName 'meta.json'
      $infs = @(Get-ChildItem -Path $d.FullName -Filter '*.inf' -Recurse -File -ErrorAction SilentlyContinue)
      if ($infs.Count -eq 0) { continue }
      $meta = $null
      if (Test-Path $metaFile) {
        try { $meta = [System.IO.File]::ReadAllText($metaFile, [System.Text.Encoding]::UTF8) | ConvertFrom-Json } catch { }
      }
      if (!$meta -or !$meta.pnpDeviceId -or $meta.id -ne $d.Name) { continue }
      $bytes = 0
      Get-ChildItem -Path $d.FullName -Recurse -File -ErrorAction SilentlyContinue | ForEach-Object { $bytes += $_.Length }
      [void]$list.Add([ordered]@{
        id            = $d.Name
        hasNetwork    = [bool](Get-Field $meta 'link' $null)
        nicName       = [string](Get-Field $meta 'nicName' '')
        pnpDeviceId   = [string](Get-Field $meta 'pnpDeviceId' '')
        infName       = [string](Get-Field $meta 'infName' '')
        driverVersion = [string](Get-Field $meta 'driverVersion' '')
        createdAt     = [string](Get-Field $meta 'createdAt' $d.CreationTime.ToString('yyyy-MM-dd HH:mm:ss'))
        infCount      = $infs.Count
        sizeKB        = [int][Math]::Round($bytes / 1024.0)
      })
    }
  }
  [ordered]@{
    ok       = $true
    action   = 'driver-backups'
    data     = [ordered]@{ backups = $list; history = @(Get-DriverHistory) }
    warnings = @($script:Warnings)
    error    = $null
  }
}


function Test-PingHost([string]$target, [int]$count = 3, [int]$timeoutMs = 1000) {
  $ping = New-Object System.Net.NetworkInformation.Ping
  $ok = 0
  $rtts = New-Object System.Collections.ArrayList
  for ($i = 0; $i -lt $count; $i++) {
    try {
      $r = $ping.Send($target, $timeoutMs)
      if ($r.Status -eq [System.Net.NetworkInformation.IPStatus]::Success) {
        $ok++
        [void]$rtts.Add([int]$r.RoundtripTime)
      }
    } catch { }
  }
  $avg = -1
  if ($rtts.Count -gt 0) {
    $sum = 0
    foreach ($x in $rtts) { $sum += $x }
    $avg = [int][Math]::Round($sum / $rtts.Count)
  }
  @{ ok = ($ok -gt 0); sent = $count; recv = $ok; avgMs = $avg }
}


$payload = $null
$lock=$null
try {
  if ($Action -in 'driver-install','driver-rollback','diagnose-fix') {
    $lock=[IO.File]::Open((Join-Path $DataDir 'network-operation.lock'),[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
  }
  switch ($Action) {
    'nics'            { $payload = Invoke-Nics }
    'driver-search'   { $payload = Invoke-DriverSearch }
    'driver-prepare'  { $payload = Invoke-DriverPrepare }
    'driver-install'  { $payload = Invoke-DriverTransaction $false }
    'driver-backups'  { $payload = Invoke-DriverBackups }
    'driver-rollback' { $payload = Invoke-DriverTransaction $true }
    'diagnose'        { $payload = Invoke-Diagnose }
    'diagnose-fix'    { $payload = Invoke-DiagnoseFix }
  }
} catch {
  $payload = [ordered]@{ ok = $false; action = $Action; data = $null; warnings = @($script:Warnings); error = $_.Exception.Message }
} finally { if ($lock) { $lock.Dispose() } }

$payload | ConvertTo-Json -Compress -Depth 10
