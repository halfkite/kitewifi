# Exercise the real WebView2 host with isolated data and a temporary instance mutex.
param([string]$Executable = "$PSScriptRoot\..\kitewifi.exe")
$ErrorActionPreference = 'Stop'
$exe = (Resolve-Path $Executable).Path
function Test-KitewifiHandoff([bool]$BlockProfile) {
    $root = Join-Path "$PSScriptRoot\..\builds" ("handoff-"+[guid]::NewGuid())
    $data = (New-Item -ItemType Directory -Path (Join-Path $root 'data')).FullName
    if ($BlockProfile) { [IO.File]::WriteAllText("$data\webview", 'not a directory') }
    $listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback,0)
    $listener.Start()
    $port = $listener.LocalEndpoint.Port
    $listener.Stop()
    $name = "Local\KitewifiReady-$PID"
    $signal = [Threading.EventWaitHandle]::new($false,[Threading.EventResetMode]::ManualReset,$name)
    $mutex = [Threading.Mutex]::new($true,"Local\KwifiShell-$port")
    $owned = $true
    $psi = [Diagnostics.ProcessStartInfo]::new($exe,"--takeover --handoff $PID")
    $psi.UseShellExecute = $false
    $psi.WorkingDirectory = Split-Path $exe
    $psi.EnvironmentVariables['KWIFI_DATA'] = $data
    $psi.EnvironmentVariables['KWIFI_PORT'] = "$port"
    $app = $null
    try {
        $app = [Diagnostics.Process]::Start($psi)
        if ($BlockProfile) {
            if (!$app.WaitForExit(10000) -or $app.ExitCode -ne 5 -or $signal.WaitOne(0)) {
                throw 'A blocked profile must not trigger handoff'
            }
            Write-Host 'PASS: blocked profile refused before handoff'
            return
        }
        for ($i=0;$i -lt 100 -and !$app.HasExited;$i++) {
            if ($signal.WaitOne(100)) { break }
        }
        if (!$signal.WaitOne(0) -or $app.HasExited) { throw "No handoff signal, exit $($app.ExitCode)" }
        $mutex.ReleaseMutex()
        $mutex.Dispose()
        $owned = $false
        $log = "$data\kwifi.log"
        for ($n=0;$n -lt 120;$n++) {
            if ($app.HasExited) { throw "Unexpected exit $($app.ExitCode)" }
            if ((Test-Path $log) -and (Select-String -Path $log -SimpleMatch 'webview: controller ready' -Quiet)) { break }
            Start-Sleep -Milliseconds 200
        }
        if ($n -ge 120) { throw 'WebView2 controller did not become ready' }
        $health = Invoke-RestMethod "http://127.0.0.1:$port/api/health" -TimeoutSec 3
        if ($health.pid -ne $app.Id) { throw 'Wrong console owner' }
        $connected = $false
        for ($n=0;$n -lt 20;$n++) {
            $connections = Get-NetTCPConnection -RemotePort $port -State Established -ErrorAction SilentlyContinue
            if ($connections | Where-Object { (Get-Process -Id $_.OwningProcess -ErrorAction SilentlyContinue).Name -eq 'msedgewebview2' }) {
                $connected = $true
                break
            }
            Start-Sleep -Milliseconds 250
        }
        if (!$connected) { throw 'WebView2 did not connect to the console' }
        Get-Content $log -Tail 8
        Write-Host 'PASS: native WebView2 connected after handoff'
    } finally {
        if ($owned) { $mutex.ReleaseMutex(); $mutex.Dispose() }
        $signal.Dispose()
        if ($app -and !$app.HasExited) {
            [IO.File]::WriteAllText("$data\.quit",'')
            if (!$app.WaitForExit(8000)) { throw 'Isolated test instance did not exit' }
        }
    }
}
Test-KitewifiHandoff $true
Test-KitewifiHandoff $false
