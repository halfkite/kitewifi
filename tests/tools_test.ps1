# Windows PowerShell 5.1. All device access and changes are stubbed.
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$folder=Join-Path $root ('builds\tools-test-'+[guid]::NewGuid().ToString('N'))
$null = . (Join-Path $root 'ps\tools.ps1') -Action driver-backups -DataDir $folder
function Assert-Equal($actual,$expected,$label) {
  if ($actual -ne $expected) { throw "$label expected $expected, got $actual" }
}
function Assert-Rejected($operation,$label) {
  $failed=$false
  try { & $operation | Out-Null } catch { $failed=$true }
  if (!$failed) { throw "expected rejection: $label" }
}
$device=@{id='PCI\MOCK';hardware=@('mock');present=$true;code=0;version='1.0.0.0';inf='oem1.inf'}
$target=@{id='PCI\MOCK';hardware=@('mock');present=$true;code=0;version='2.0.0.0';inf='oem2.inf'}
$link=@{up=$true;dhcp=$true;ip='';name='test';online=$false}
Assert-Equal (Get-NetworkVerdict $device $link) dhcp 'lease missing'
$link.duplicate=$true
Assert-Equal (Get-NetworkVerdict $device $link) duplicate 'address conflict'
$link.ip='192.0.2.2'; $link.duplicate=$false
Assert-Equal (Get-NetworkVerdict $device $link) route 'no gateway'
$link.gateway='192.0.2.1'; $link.probe=@{Tcp=$true;Dns=$false}
Assert-Equal (Get-NetworkVerdict $device $link) dns 'system DNS'
$link.portal=$true
Assert-Equal (Get-NetworkVerdict $device $link) portal 'redirect'
$link.online=$true
Assert-Equal (Get-NetworkVerdict $device $link) online 'positive TLS result'
foreach($code in 0,10,22,28,31,37,39,43,45) {
  $target.code=$code
  Assert-Equal (Test-DriverFault $device $target $target.version) ($code -in 10,31,37,39,43) "PnP $code"
}
$target.code=10
Assert-Equal (Test-DriverFault $device $target '3.0.0.0') $false 'different version'
$target.id='PCI\OTHER'
Assert-Equal (Test-DriverFault $device $target $target.version) $false 'different adapter'
$target.id=$device.id; $target.code=0
$req=@{pnpDeviceId=$device.id;currentVersion=$device.version;infName=$device.inf;version=$target.version;timeout=90;autoRollback=$true;confirmed=$true}
function Initialize-NetworkApi {}
function Test-Admin { $true }
function Read-InputJson { $script:req }
function Get-PhysicalTarget { @{PnPDeviceID=$script:device.id} }
function Get-NetAdapter([switch]$Physical) { Get-PhysicalTarget }
function Start-Sleep { }
function Renew-Adapter { throw 'unexpected lease renewal' }
function Connect-SavedWifi { throw 'unexpected WLAN change' }
function Get-DeviceState { if ($script:calls -eq 1) { $script:target } else { $script:device } }
function Get-LinkSnapshot { $script:link }
function Save-DriverBackup {
  if ($script:mode -eq 'backup-fail') { throw 'no backup' }
  if ($script:mode -eq 'changed') { $script:device.inf='oem9.inf' }
  return @{id='backup'}
}
function Get-PreparedPackage { @{Version=$script:target.version;Inf=$script:target.inf} }
function Get-BackupPackage { @{Version=$script:device.version;Inf=$script:device.inf} }
function Invoke-Binding($device,$pkg) {
  $script:calls++
  if ($script:mode -eq 'apply-fail') { throw 'apply failed' }
  $pkg.Reboot=($script:mode -eq 'reboot')
  return $pkg
}
$calls=1
$pkg=Get-PreparedPackage
$verified=Wait-DriverRecovery $device $link $pkg 0
Assert-Equal $verified.online $true 'verified state'
$target.inf='other.inf'
Assert-Equal (Wait-DriverRecovery $device $link $pkg 0).verified $false 'wrong bound INF'
$target.inf=$pkg.Inf; $target.code=10
Assert-Equal (Wait-DriverRecovery $device $link $pkg 0).fault $false 'single transient PnP failure'
$target.code=0; $calls=0
function Wait-DriverRecovery($before,$link,$pkg,$seconds) {
  $fault=$script:mode -eq 'fault' -and $script:calls -eq 1
  if ($fault) { $script:target.code=10 }
  $net=if ($fault) {'device'} elseif ($script:mode -in 'portal','dns','dhcp') {$script:mode} else {'online'}
  @{state=(Get-DeviceState);fault=$fault;verified=(!$fault);online=($net -eq 'online');network=$net}
}
$mode='backup-fail'
Assert-Rejected { Invoke-DriverTransaction $false } 'backup failure'
Assert-Equal $calls 0 'no binding after backup failure'
$mode='changed'
Assert-Rejected { Invoke-DriverTransaction $false } 'device changed'
Assert-Equal $calls 0 'no binding after change'
$device.inf=$req.infName
$mode='ok'; $req.confirmed=$false
Assert-Rejected { Invoke-DriverTransaction $false } 'confirmation missing'
Assert-Rejected { Invoke-DiagnoseFix } 'repair confirmation missing'
$req.confirmed=$true
foreach ($case in @(
  @('ok','online',1),@('portal','offline',1),@('dns','offline',1),@('dhcp','offline',1),
  @('apply-fail','failed',1),@('reboot','reboot',1),@('fault','restored',2),@('fault','failed',1)
)) {
  $mode=$case[0]; $calls=0; $target.code=0
  $req.autoRollback=($case[2] -eq 2 -or $mode -ne 'fault')
  $r=Invoke-DriverTransaction $false
  Assert-Equal $r.data.status $case[1] $mode
  Assert-Equal $calls $case[2] "bindings for $mode"
  Assert-Equal $r.ok ($case[1] -ne 'failed') 'success flag'
}
$records=@(Get-DriverHistory)
Assert-Equal $records.Count 8 'history'
Assert-Equal @($records | Where-Object status -eq 'applying').Count 0 'atomic completion'
Write-Output 'PASS: diagnosis, staged identity, confirmation, backup, recovery, rollback, reboot and history'
