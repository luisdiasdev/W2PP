param(
    [string]$BinDir = "",
    [string]$Root = ""
)

# Headless TMSrv smoke test.
#
# 1. A missing or invalid settings.toml exits non-zero with a diagnostic.
# 2. --check-settings accepts the sample document.
# 3. With a fixture runtime tree the server connects to the DB port, listens on
#    the game port, accepts a loopback client with the init handshake and
#    answers the console status/quit commands.
# 4. readgameconfig reloads an edited settings document and status reflects it.

$ErrorActionPreference = "Stop"

if ($BinDir -eq "") { $BinDir = Join-Path $PSScriptRoot "..\..\build\windows-x64-debug\Debug" }

$BinDir = (Resolve-Path $BinDir).Path
if ($Root -eq "") { $Root = Join-Path $PSScriptRoot "..\..\build\testroot" }
if (-not (Test-Path $Root)) { New-Item -ItemType Directory -Path $Root -Force | Out-Null }
$Root = [System.IO.Path]::GetFullPath($Root)
$DataDir = Join-Path $Root "data"
$LogDir = Join-Path $Root "logs"
New-Item -ItemType Directory -Path $DataDir -Force | Out-Null
New-Item -ItemType Directory -Path $LogDir -Force | Out-Null

$exe = Join-Path $BinDir "tmsrv.exe"
if (-not (Test-Path $exe)) { throw "tmsrv.exe not found at $exe" }

$settingsPath = Join-Path $Root "settings.toml"
$results = @()

function New-FixtureTree {
    New-Item -ItemType Directory -Force -Path $LogDir | Out-Null

        
    # Generate the content pack from the shared fixture. The legacy files the
    # pack replaces are deliberately absent from the runtime tree.
    $packRoot = $DataDir
    Remove-Item $packRoot -Recurse -Force -ErrorAction SilentlyContinue
    # content-pack migrate needs the legacy map sidecars to emit the maps pack
    # the game server requires. The repository does not keep the 16 MiB and
    # 1 MiB files, so the helper generates them into a throwaway source tree.
    $tempRoot = [System.IO.Path]::GetTempPath()
    $migrateSource = Join-Path $tempRoot ("w2pp-content-" + [guid]::NewGuid().ToString("N"))
    try {
        $preparer = Join-Path $PSScriptRoot "..\fixtures\content\prepare_legacy_source.ps1"
        & $preparer -Destination $migrateSource | Out-Null
        $packer = Join-Path $BinDir "content-pack.exe"
        & $packer migrate --source $migrateSource --output $packRoot | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "content-pack migrate failed" }
    }
    finally {
        Remove-Item $migrateSource -Recurse -Force -ErrorAction SilentlyContinue
    }

    & (Join-Path $BinDir "content-pack.exe") build --client `
        --content $packRoot --output (Join-Path $DataDir "client") | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "content-pack build --client failed" }
}

function Write-Settings([int]$PartyBonus = 100, [string]$LocalIp = "127.0.0.1", [bool]$IncludeLocalIp = $true) {
    $localIpLine = if ($IncludeLocalIp) { "local_ip = `"$LocalIp`"" } else { "" }

    $text = @"
config_version = 1

[[server_list.groups]]
address = "127.0.0.1"
game_servers = ["127.0.0.1"]

[dbsrv]
host = "127.0.0.1"

[tmsrv]
$localIpLine

[tmsrv.game]
party_bonus = $PartyBonus
potion_delay = 500
"@

    Set-Content -Path $settingsPath -Value $text -Encoding ascii
}

function Start-Captured($arguments, $stdout, $stderr) {
    # Every server start resolves the same runtime root the checks above used.
    $effective = @("--root", $Root)
    if ($null -ne $arguments) { $effective += $arguments }

    return Start-Process -FilePath $exe -ArgumentList $effective `
        -WorkingDirectory $Root -PassThru -WindowStyle Hidden `
        -RedirectStandardOutput $stdout -RedirectStandardError $stderr
}

function Connect-Loopback([int]$Port, [int]$TimeoutMs = 8000) {
    $deadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMs)
    while ([DateTime]::UtcNow -lt $deadline) {
        try {
            $client = [System.Net.Sockets.TcpClient]::new()
            $task = $client.ConnectAsync("127.0.0.1", $Port)
            if ($task.Wait(300) -and $client.Connected) { return $client }
            $client.Close()
        } catch { }
        Start-Sleep -Milliseconds 100
    }
    return $null
}

function Wait-ForPort([int]$Port, [int]$TimeoutMs = 10000) {
    $deadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMs)
    while ([DateTime]::UtcNow -lt $deadline) {
        try {
            $client = [System.Net.Sockets.TcpClient]::new()
            $task = $client.ConnectAsync("127.0.0.1", $Port)
            if ($task.Wait(200) -and $client.Connected) { $client.Close(); return $true }
            $client.Close()
        } catch { }
        Start-Sleep -Milliseconds 100
    }
    return $false
}

New-FixtureTree
Remove-Item (Join-Path $Root "tmsrv.runtime.toml") -Force -ErrorAction SilentlyContinue
Write-Settings

# --- 1. Missing / invalid configuration fails the boot ---------------------

Remove-Item $settingsPath -Force
$missingOut = Join-Path $BinDir "missing.out"
$missingErr = Join-Path $BinDir "missing.err"
$process = Start-Captured $null $missingOut $missingErr
$process.WaitForExit(15000) | Out-Null
if (-not $process.HasExited) { $process.Kill() }
$text = if (Test-Path $missingErr) { Get-Content $missingErr -Raw } else { "" }
$ok = ($process.ExitCode -ne 0) -and ($text -match "settings.toml")
$results += [pscustomobject]@{ Test = "missing settings.toml fails boot"; Passed = $ok; Detail = "exit=$($process.ExitCode)" }

Write-Settings -IncludeLocalIp $false
$process = Start-Captured $null $missingOut $missingErr
$process.WaitForExit(15000) | Out-Null
if (-not $process.HasExited) { $process.Kill() }
$text = if (Test-Path $missingErr) { Get-Content $missingErr -Raw } else { "" }
$ok = ($process.ExitCode -ne 0) -and ($text -match "local_ip")
$results += [pscustomobject]@{ Test = "missing local_ip fails boot"; Passed = $ok; Detail = "exit=$($process.ExitCode)" }

Write-Settings -LocalIp "10.9.9.9"
$process = Start-Captured $null $missingOut $missingErr
$process.WaitForExit(15000) | Out-Null
if (-not $process.HasExited) { $process.Kill() }
$text = if (Test-Path $missingErr) { Get-Content $missingErr -Raw } else { "" }
$ok = ($process.ExitCode -ne 0) -and ($text -match "server_list")
$results += [pscustomobject]@{ Test = "unmatched local address fails boot"; Passed = $ok; Detail = "exit=$($process.ExitCode)" }

Write-Settings
$check = Start-Process -FilePath $exe -ArgumentList @("--root", $Root, "--check-settings") `
    -WorkingDirectory $Root -PassThru -WindowStyle Hidden -Wait
$results += [pscustomobject]@{ Test = "check-settings"; Passed = ($check.ExitCode -eq 0);
    Detail = "exit=$($check.ExitCode)" }

$checkContent = Start-Process -FilePath $exe -ArgumentList @("--root", $Root, "--check-content") `
    -WorkingDirectory $Root -PassThru -WindowStyle Hidden -Wait
$results += [pscustomobject]@{ Test = "check-content"; Passed = ($checkContent.ExitCode -eq 0);
    Detail = "exit=$($checkContent.ExitCode)" }

$manifest = Join-Path $DataDir "manifest.toml"
$hiddenManifest = "$manifest.hidden"
Move-Item $manifest $hiddenManifest -Force
$invalidOut = Join-Path $BinDir "content-invalid.out"
$invalidErr = Join-Path $BinDir "content-invalid.err"
$invalid = Start-Process -FilePath $exe -ArgumentList @("--root", $Root, "--check-content") `
    -WorkingDirectory $Root -PassThru -WindowStyle Hidden `
    -RedirectStandardOutput $invalidOut -RedirectStandardError $invalidErr -Wait
$invalidText = if (Test-Path $invalidErr) { Get-Content $invalidErr -Raw } else { "" }
$invalidOk = ($invalid.ExitCode -ne 0) -and ($invalidText -match "manifest")
$results += [pscustomobject]@{ Test = "check-content rejects a missing manifest"; Passed = $invalidOk;
    Detail = "exit=$($invalid.ExitCode)" }
Move-Item $hiddenManifest $manifest -Force
$noRuntime = -not (Test-Path (Join-Path $Root "tmsrv.runtime.toml"))
$results += [pscustomobject]@{ Test = "check-content writes no runtime file"; Passed = $noRuntime;
    Detail = "tmsrv.runtime.toml absent=$noRuntime" }

# --- 2. Headless run with a stub DB link ----------------------------------

$dbListener = $null
$bindDeadline = [DateTime]::UtcNow.AddSeconds(10)

while ($dbListener -eq $null -and [DateTime]::UtcNow -lt $bindDeadline) {
    try {
        $dbListener = [System.Net.Sockets.TcpListener]::new([System.Net.IPAddress]::Loopback, 7514)
        $dbListener.Start()
    } catch {
        $dbListener = $null
        Start-Sleep -Milliseconds 300
    }
}

if ($dbListener -eq $null) {
    $results += [pscustomobject]@{ Test = "db link handshake"; Passed = $false; Detail = "port 7514 unavailable" }
}

$dbAccept = $null
if ($dbListener -ne $null) { $dbAccept = $dbListener.AcceptTcpClientAsync() }

$runOut = Join-Path $BinDir "smoke.out"
$runErr = Join-Path $BinDir "smoke.err"
$server = Start-Captured $null $runOut $runErr

try {
    if ($dbAccept -ne $null) {
        $dbLinked = $dbAccept.Wait(10000)
        $dbInitOk = $false

        if ($dbLinked) {
            $dbClient = $dbAccept.Result
            $dbClient.ReceiveTimeout = 3000
            $buffer = New-Object byte[] 4
            try {
                $read = $dbClient.GetStream().Read($buffer, 0, 4)
                $dbInitOk = ($read -eq 4 -and $buffer[0] -eq 0x11 -and $buffer[1] -eq 0xF3 -and
                             $buffer[2] -eq 0x11 -and $buffer[3] -eq 0x1F)
            } catch { }

            $results += [pscustomobject]@{ Test = "db link handshake"; Passed = $dbInitOk;
                Detail = ("init bytes: " + (($buffer | ForEach-Object { $_.ToString('X2') }) -join ' ')) }

            $game = Connect-Loopback 8281
            if ($game -eq $null) {
                $results += [pscustomobject]@{ Test = "game accept"; Passed = $false; Detail = "port 8281 did not accept" }
            } else {
                $game.GetStream().Write([byte[]](0x11, 0xF3, 0x11, 0x1F), 0, 4)
                Start-Sleep -Milliseconds 300
                $stillOpen = $game.Connected
                $game.Client.Poll(0, [System.Net.Sockets.SelectMode]::SelectRead) | Out-Null
                $results += [pscustomobject]@{ Test = "game accept + init handshake"; Passed = $stillOpen; Detail = "connected=$stillOpen" }
                $game.Close()
            }

            $dbClient.Close()
        } else {
            $results += [pscustomobject]@{ Test = "db link handshake"; Passed = $false; Detail = "no DB connection" }
        }
    }

    if (-not $server.HasExited) { $server.Kill(); $server.WaitForExit() }
    Start-Sleep -Milliseconds 500

    # --- 3. Console commands and readgameconfig reload ----------------------

    if ($dbListener -ne $null -and $dbListener.Server.IsBound) { $dbListener.Stop() }
    Start-Sleep -Milliseconds 300

    $dbListener = $null
    $bindDeadline = [DateTime]::UtcNow.AddSeconds(10)
    while ($dbListener -eq $null -and [DateTime]::UtcNow -lt $bindDeadline) {
        try {
            $dbListener = [System.Net.Sockets.TcpListener]::new([System.Net.IPAddress]::Loopback, 7514)
            $dbListener.Start()
        } catch {
            $dbListener = $null
            Start-Sleep -Milliseconds 300
        }
    }

    if ($dbListener -eq $null) { throw "cannot rebind the DB stub for the console test" }

    # The stub only needs to accept the TCP connection into its backlog; TMSrv
    # starts the game listener as soon as the link connects.
    Write-Settings -PartyBonus 100

    $psi = [System.Diagnostics.ProcessStartInfo]::new()
    $psi.FileName = $exe
    $psi.Arguments = "--root `"$Root`""
    $psi.WorkingDirectory = $Root
    $psi.UseShellExecute = $false
    $psi.RedirectStandardInput = $true
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.EnvironmentVariables["W2PP_FORCE_CONSOLE"] = "1"

    $console = [System.Diagnostics.Process]::new()
    $console.StartInfo = $psi
    [void]$console.Start()

    $stdoutTask = $console.StandardOutput.ReadToEndAsync()
    $stderrTask = $console.StandardError.ReadToEndAsync()

    if (-not (Wait-ForPort 8281 15000)) {
        $results += [pscustomobject]@{ Test = "console status/saveall/quit"; Passed = $false; Detail = "port 8281 did not accept" }
    } else {
        # Operator edits the document after boot; readgameconfig reloads it.
        Write-Settings -PartyBonus 140

        $hashBefore = (Get-FileHash $settingsPath -Algorithm SHA256).Hash

        $console.StandardInput.WriteLine("saveall")
        $console.StandardInput.WriteLine("readgameconfig")
        $console.StandardInput.WriteLine("status")
        $console.StandardInput.WriteLine("quit")
        $console.StandardInput.Close()

        $exited = $console.WaitForExit(30000)
        if (-not $exited) { $console.Kill() }

        $consoleOutput = $stdoutTask.Result
        $consoleError = $stderrTask.Result
        $hashAfter = (Get-FileHash $settingsPath -Algorithm SHA256).Hash

        $statusOk = $consoleOutput -match "server group 0 index 0"
        $reloadOk = $consoleOutput -match "partybonus 140"
        $settingsStable = $hashBefore -eq $hashAfter
        $consoleOk = $exited -and ($console.ExitCode -eq 0) -and $statusOk -and $reloadOk -and $settingsStable
        $results += [pscustomobject]@{ Test = "console status/saveall/quit"; Passed = $consoleOk;
            Detail = "exit=$($console.ExitCode) status=$statusOk reload=$reloadOk settingsStable=$settingsStable" }

        if (-not $consoleOk) {
            Write-Host "--- console output"
            Write-Host $consoleOutput
            Write-Host "--- console error"
            Write-Host $consoleError
        }
    }
}
finally {
    if (-not $server.HasExited) { $server.Kill(); $server.WaitForExit() }
    if ($dbListener -ne $null -and $dbListener.Server.IsBound) { $dbListener.Stop() }
    Remove-Item Env:\W2PP_FORCE_CONSOLE -ErrorAction SilentlyContinue
}

# --- 4. MAC block list: blocked and allowed logins --------------------------

function Wait-ProcessExit($Process, [int]$TimeoutMs) {
    $deadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMs)
    while (-not $Process.HasExited -and [DateTime]::UtcNow -lt $deadline) {
        Start-Sleep -Milliseconds 100
    }
    return $Process.HasExited
}

function Write-SettingsWithMac([string]$MacAddress) {
    $text = @"
config_version = 1

[[server_list.groups]]
address = "127.0.0.1"
game_servers = ["127.0.0.1"]

[dbsrv]
host = "127.0.0.1"

[tmsrv]
local_ip = "127.0.0.1"

[tmsrv.game]
bill_mode = 0

[[tmsrv.security.mac_block]]
address = $MacAddress
"@

    Set-Content -Path $settingsPath -Value $text -Encoding ascii
}

function Test-MacLogin([string]$MacAddress, [int]$A, [int]$B, [int]$C, [int]$D, [string]$Expect) {
    Write-SettingsWithMac $MacAddress
    Remove-Item (Join-Path $Root "tmsrv.runtime.toml") -Force -ErrorAction SilentlyContinue

    $probeOut = Join-Path $BinDir "mac-$Expect.out"
    $probeErr = Join-Path $BinDir "mac-$Expect.err"

    # The probe owns the DB stub, so it must bind port 7514 before TMSrv boots.
    $probe = Start-Process -FilePath (Join-Path $BinDir "mac_block_probe.exe") `
        -ArgumentList @("$A", "$B", "$C", "$D", "PROBE", $Expect) `
        -WorkingDirectory $Root -PassThru -WindowStyle Hidden `
        -RedirectStandardOutput $probeOut -RedirectStandardError $probeErr

    Start-Sleep -Milliseconds 400

    $serverOut = Join-Path $BinDir "mac-server-$Expect.out"
    $serverErr = Join-Path $BinDir "mac-server-$Expect.err"
    $server = Start-Captured $null $serverOut $serverErr

    if (-not (Wait-ProcessExit $probe 30000)) { $probe.Kill(); $probe.WaitForExit() }
    if (-not $server.HasExited) { $server.Kill(); $server.WaitForExit() }

    $probeText = if (Test-Path $probeOut) { [string](Get-Content $probeOut -Raw) } else { "" }
    $probeError = if (Test-Path $probeErr) { [string](Get-Content $probeErr -Raw) } else { "" }

    return [pscustomobject]@{
        Passed = ($probe.ExitCode -eq 0)
        Detail = ("exit=$($probe.ExitCode) $probeText $probeError").Trim()
    }
}

$blocked = Test-MacLogin "[9, 9, 9, 9]" 9 9 9 9 "blocked"
$results += [pscustomobject]@{ Test = "blocked MAC login is rejected"; Passed = $blocked.Passed; Detail = $blocked.Detail }

$allowed = Test-MacLogin "[9, 9, 9, 9]" 8 8 8 8 "allowed"
$results += [pscustomobject]@{ Test = "unlisted MAC login proceeds"; Passed = $allowed.Passed; Detail = $allowed.Detail }

# --- 5. reloadsecurity swaps the list without gameplay changes --------------

function Write-ReloadSettings([string]$MacEntry, [int]$PartyBonus) {
    $security = if ($MacEntry -ne "") { "`n[[tmsrv.security.mac_block]]`naddress = $MacEntry`n" } else { "" }

    $text = @"
config_version = 1

[[server_list.groups]]
address = "127.0.0.1"
game_servers = ["127.0.0.1"]

[dbsrv]
host = "127.0.0.1"

[tmsrv]
local_ip = "127.0.0.1"

[tmsrv.game]
bill_mode = 0
party_bonus = $PartyBonus
$security
"@

    Set-Content -Path $settingsPath -Value $text -Encoding ascii
}

$readyPath = Join-Path $BinDir "mac-ready.flag"
$triggerPath = Join-Path $BinDir "mac-trigger.flag"
Remove-Item $readyPath, $triggerPath -Force -ErrorAction SilentlyContinue

Write-ReloadSettings "" 100
Remove-Item (Join-Path $Root "tmsrv.runtime.toml") -Force -ErrorAction SilentlyContinue

$probeOut = Join-Path $BinDir "mac-reload.out"
$probeErr = Join-Path $BinDir "mac-reload.err"
$probe = Start-Process -FilePath (Join-Path $BinDir "mac_block_probe.exe") `
    -ArgumentList @("8", "8", "8", "8", "PROBE", "reload-blocked", $readyPath, $triggerPath) `
    -WorkingDirectory $Root -PassThru -WindowStyle Hidden `
    -RedirectStandardOutput $probeOut -RedirectStandardError $probeErr

$reloadPsi = [System.Diagnostics.ProcessStartInfo]::new()
$reloadPsi.FileName = $exe
$reloadPsi.Arguments = "--root `"$Root`""
$reloadPsi.WorkingDirectory = $Root
$reloadPsi.UseShellExecute = $false
$reloadPsi.RedirectStandardInput = $true
$reloadPsi.RedirectStandardOutput = $true
$reloadPsi.RedirectStandardError = $true
$reloadPsi.EnvironmentVariables["W2PP_FORCE_CONSOLE"] = "1"

$reloadServer = [System.Diagnostics.Process]::new()
$reloadServer.StartInfo = $reloadPsi
[void]$reloadServer.Start()

$reloadOutTask = $reloadServer.StandardOutput.ReadToEndAsync()
$reloadErrTask = $reloadServer.StandardError.ReadToEndAsync()

$readyDeadline = [DateTime]::UtcNow.AddSeconds(15)
while (-not (Test-Path $readyPath) -and [DateTime]::UtcNow -lt $readyDeadline -and -not $probe.HasExited) {
    Start-Sleep -Milliseconds 100
}

$reloadOk = $false
$gameplayStable = $false

if (-not (Test-Path $readyPath)) {
    $results += [pscustomobject]@{ Test = "reloadsecurity applies a new MAC list"; Passed = $false; Detail = "first login did not complete" }
} else {
    # Operator edits the document and reloads only the security section.
    Write-ReloadSettings "[8, 8, 8, 8]" 140
    $reloadHash = (Get-FileHash $settingsPath -Algorithm SHA256).Hash

    $reloadServer.StandardInput.WriteLine("reloadsecurity")
    $reloadServer.StandardInput.Flush()
    Start-Sleep -Milliseconds 1000

    # Snapshot the live gameplay values while the DB stub is still connected:
    # the probe exits after the second login and TMSrv then shuts down once the
    # stub is gone.
    $reloadServer.StandardInput.WriteLine("status")
    $reloadServer.StandardInput.Flush()
    Start-Sleep -Milliseconds 300

    Set-Content -Path $triggerPath -Value "go" -Encoding ascii

    if (-not (Wait-ProcessExit $probe 30000)) { $probe.Kill(); $probe.WaitForExit() }

    try {
        $reloadServer.StandardInput.WriteLine("quit")
        $reloadServer.StandardInput.Close()
    } catch {
        # The server may already be shutting down after the stub closed.
    }

    $exited = $reloadServer.WaitForExit(15000)
    if (-not $exited) { $reloadServer.Kill() }

    $reloadOutput = $reloadOutTask.Result
    $reloadError = $reloadErrTask.Result
    $probeText = if (Test-Path $probeOut) { [string](Get-Content $probeOut -Raw) } else { "" }
    $probeError = if (Test-Path $probeErr) { [string](Get-Content $probeErr -Raw) } else { "" }
    $hashAfterReload = (Get-FileHash $settingsPath -Algorithm SHA256).Hash

    $reloadOk = ($probe.ExitCode -eq 0) -and ($reloadOutput -match "security settings reloaded")
    # The edited gameplay value must not be applied by reloadsecurity.
    $gameplayStable = ($reloadOutput -match "partybonus 100") -and ($reloadHash -eq $hashAfterReload)

    $results += [pscustomobject]@{ Test = "reloadsecurity applies a new MAC list"; Passed = $reloadOk
        Detail = ("exit=$($probe.ExitCode) " + $probeText + " " + $probeError).Trim() }
    $results += [pscustomobject]@{ Test = "reloadsecurity leaves gameplay and files alone"; Passed = $gameplayStable
        Detail = "settingsStable=$($reloadHash -eq $hashAfterReload)" }

    if (-not ($reloadOk -and $gameplayStable)) {
        Write-Host "--- reload console output"
        Write-Host $reloadOutput
        Write-Host "--- reload console error"
        Write-Host $reloadError
    }
}

if (-not $reloadServer.HasExited) { $reloadServer.Kill(); $reloadServer.WaitForExit() }
Remove-Item Env:\W2PP_FORCE_CONSOLE -ErrorAction SilentlyContinue

$results | Format-Table -AutoSize
$failed = @($results | Where-Object { -not $_.Passed })
if ($failed.Count -gt 0) { exit 1 }
exit 0
