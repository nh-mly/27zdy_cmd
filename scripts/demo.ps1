param([ValidateRange(0, 300000)][int]$VerifyMs = 0,
      [ValidateSet('rmul3v3','rmul1v1')][string]$Competition = 'rmul3v3',
      [ValidateSet('normal','countdown','yellow','red','overheat','offline','respawn','prepare')][string]$Scenario = 'normal',
      [ValidateSet(1,3,7,101,103,107)][int]$RobotId = 3)
$ErrorActionPreference = 'Stop'
if ($Competition -eq 'rmul1v1' -and ($RobotId % 100) -ne 3) { throw 'Infantry duel requires RobotId 3 or 103.' }
$projectRoot = Split-Path -Parent $PSScriptRoot
$qtRoot = Join-Path $projectRoot '.deps\Qt\6.8.3\msvc2022_64'
$ffmpegRoot = Get-ChildItem -LiteralPath (Join-Path $projectRoot '.deps\ffmpeg') -Directory | Select-Object -First 1 -ExpandProperty FullName
$env:PATH = (Join-Path $qtRoot 'bin') + ';' + (Join-Path $ffmpegRoot 'bin') + ';' + $env:PATH
$env:QT_PLUGIN_PATH = Join-Path $qtRoot 'plugins'
$runtimeRoot = Join-Path $projectRoot 'dist\RMCustomTerminal'
if (!(Test-Path -LiteralPath (Join-Path $runtimeRoot 'rm_simulator.exe'))) { $runtimeRoot = Join-Path $projectRoot 'build\bin\Release' }
$simulator = Join-Path $runtimeRoot 'rm_simulator.exe'
$videoFile = Join-Path $projectRoot 'tools\simulator\test.hevc'
$terminal = Join-Path $runtimeRoot 'RMCustomTerminal.exe'
$mqttPort = 3333
$udpPort = 3334
if ($VerifyMs -gt 0) { $mqttPort = 15333; $udpPort = 15334 }
foreach ($required in @($simulator, $terminal, $videoFile)) {
    if (!(Test-Path -LiteralPath $required)) { throw "Required file missing: $required" }
}
# Fail clearly rather than accidentally connecting to an unrelated local service.
$probe = New-Object System.Net.Sockets.TcpClient
try {
    $connection = $probe.BeginConnect('127.0.0.1', $mqttPort, $null, $null)
    if ($connection.AsyncWaitHandle.WaitOne(200)) {
        try { $probe.EndConnect($connection) } catch { }
    }
    if ($probe.Connected) { throw "Port $mqttPort is already in use. Close the previous simulator before starting this demo." }
} finally { $probe.Close() }
$udpProbe = New-Object System.Net.Sockets.Socket([System.Net.Sockets.AddressFamily]::InterNetwork, [System.Net.Sockets.SocketType]::Dgram, [System.Net.Sockets.ProtocolType]::Udp)
try {
    $udpProbe.ExclusiveAddressUse = $true
    $endpoint = New-Object System.Net.IPEndPoint([System.Net.IPAddress]::Loopback, $udpPort)
    try { $udpProbe.Bind($endpoint) } catch { throw "UDP port $udpPort is already in use. Close the previous terminal window before starting this demo." }
} finally { $udpProbe.Close() }
$start = New-Object System.Diagnostics.ProcessStartInfo
$start.FileName = $simulator
$start.Arguments = '--port ' + $mqttPort + ' --udp-port ' + $udpPort + ' --competition ' + $Competition + ' --scenario ' + $Scenario + ' --video "' + $videoFile + '"'
$start.UseShellExecute = $false
$start.CreateNoWindow = $true
$process = New-Object System.Diagnostics.Process
$process.StartInfo = $start
$terminalProcess = $null
try {
    Write-Host '[1/3] Starting the local simulator...'
    if (!$process.Start()) { throw 'Simulator could not start.' }
    $ready = $false
    $deadline = [DateTime]::UtcNow.AddSeconds(5)
    while ([DateTime]::UtcNow -lt $deadline) {
        if ($process.HasExited) { throw "Simulator exited during startup (code $($process.ExitCode))." }
        $client = New-Object System.Net.Sockets.TcpClient
        try { $client.Connect('127.0.0.1', $mqttPort); $ready = $true } catch { } finally { $client.Close() }
        if ($ready) { break }
        Start-Sleep -Milliseconds 100
    }
    if (!$ready) { throw "Simulator did not open port $mqttPort within 5 seconds." }
    Write-Host "[2/3] Simulator ready at 127.0.0.1:$mqttPort. Opening the terminal..."
    $terminalStart = New-Object System.Diagnostics.ProcessStartInfo
    $terminalStart.FileName = $terminal
    $terminalStart.WorkingDirectory = $projectRoot
    $terminalStart.UseShellExecute = $false
    $terminalStart.CreateNoWindow = $true
    $demoConfig = Join-Path $projectRoot 'config\demo.json'
    @{ mode = 'local'; competition = $Competition; penalty_handling = 'local'; mqtt_host = '127.0.0.1'; mqtt_port = $mqttPort; udp_bind = '127.0.0.1'; udp_port = $udpPort; robot_id = $RobotId } | ConvertTo-Json | Set-Content -LiteralPath $demoConfig -Encoding UTF8
    $terminalStart.Arguments = '--local --connect --config "' + $demoConfig + '"'
    if ($VerifyMs -gt 0) {
        $artifacts = Join-Path $projectRoot 'artifacts'
        New-Item -ItemType Directory -Force -Path $artifacts | Out-Null
        $reportFile = Join-Path $artifacts 'demo-launch-report.json'
        $verifyConfig = Join-Path $artifacts 'demo-launch-config.json'
        @{ mode = 'local'; competition = $Competition; penalty_handling = 'local'; mqtt_host = '127.0.0.1'; mqtt_port = $mqttPort; udp_bind = '127.0.0.1'; udp_port = $udpPort; robot_id = $RobotId } | ConvertTo-Json | Set-Content -LiteralPath $verifyConfig -Encoding UTF8
        if (Test-Path -LiteralPath $reportFile) { Remove-Item -LiteralPath $reportFile }
        $terminalStart.Arguments = '--local --connect --hidden --quit-after-ms ' + $VerifyMs + ' --config "' + $verifyConfig + '" --report "' + $reportFile + '"'
    }
    $terminalProcess = New-Object System.Diagnostics.Process
    $terminalProcess.StartInfo = $terminalStart
    if (!$terminalProcess.Start()) { throw 'Terminal could not start.' }
    Write-Host '[3/3] Demo running. Keep this launcher open; close the terminal to finish.'
    # Windows PowerShell may return immediately when invoking a GUI exe with &.
    # Wait on the process explicitly so finally cannot kill the simulator early.
    $terminalProcess.WaitForExit()
    if ($terminalProcess.ExitCode -ne 0) { throw "Terminal exited with code $($terminalProcess.ExitCode)." }
    if ($VerifyMs -gt 0) {
        $report = Get-Content -LiteralPath $reportFile -Raw -Encoding UTF8 | ConvertFrom-Json
        if (!$report.mqtt_ready -or !$report.states.GameStatus.fresh -or $report.video.decoded -lt 1) {
            throw 'Demo verification failed: MQTT, telemetry or video was not ready.'
        }
        Write-Host "Verification passed: MQTT ready, telemetry fresh, $($report.video.decoded) decoded frames."
    }
} finally {
    if ($terminalProcess) { $terminalProcess.Dispose() }
    if (!$process.HasExited) { $process.Kill(); $process.WaitForExit() }
    $process.Dispose()
    Write-Host 'Local simulator stopped.'
}

