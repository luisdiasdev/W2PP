param(
    [string]$BinDir = "",
    [string]$Root = ""
)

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

# DBSrv now needs PostgreSQL and a completed import. CTest skips this test when
# no database is provisioned; run it through tests/db/run_db_tests.ps1 locally.
if (-not $env:W2PP_PG_HOST) {
    Write-Host "skip: PostgreSQL is not configured (run through tests/db/run_db_tests.ps1)"
    exit 77
}

$exe = Join-Path $BinDir "dbsrv.exe"
if (-not (Test-Path $exe)) { throw "dbsrv.exe not found at $exe" }

New-Item -ItemType Directory -Force -Path `
    ($LogDir), `
    $DataDir | Out-Null

$pgPort = if ($env:W2PP_PG_PORT) { $env:W2PP_PG_PORT } else { "5432" }
$pgDatabase = if ($env:W2PP_PG_DATABASE) { $env:W2PP_PG_DATABASE } else { "w2pp" }
$pgUser = if ($env:W2PP_PG_USER) { $env:W2PP_PG_USER } else { "w2pp" }
$pgSslMode = if ($env:W2PP_PG_SSLMODE) { $env:W2PP_PG_SSLMODE } else { "prefer" }

function Write-DbSettings([string]$AdminLine = "") {
    $text = @"
config_version = 1

[[server_list.groups]]
address = "127.0.0.1"
game_servers = ["127.0.0.1"]

[dbsrv]
host = "$($env:W2PP_PG_HOST)"
port = $pgPort
database = "$pgDatabase"
user = "$pgUser"
sslmode = "$pgSslMode"
$AdminLine

[dbsrv.redirect]
enabled = true
host = "127.0.0.1"
port = $redirectPort
client_id = "test"

[tmsrv]
local_ip = "127.0.0.1"
"@

    Set-Content -Path (Join-Path $Root "settings.toml") -Value $text -Encoding ascii
}

$redirectListener = [System.Net.Sockets.TcpListener]::new([System.Net.IPAddress]::Loopback, 0)
$redirectListener.Start()
$redirectPort = $redirectListener.LocalEndpoint.Port
$redirectAccept = $redirectListener.AcceptTcpClientAsync()

Write-DbSettings 'admin_ips = ["127.0.0.1"]'
$env:W2PP_REDIRECT_PASSWORD = "test"

$check = Start-Process -FilePath $exe -ArgumentList @("--root", $Root, "--check-settings") `
    -WorkingDirectory $Root -PassThru -WindowStyle Hidden -Wait
$results = @()
$results += [pscustomobject]@{ Test = "check-settings"; Passed = ($check.ExitCode -eq 0);
    Detail = "exit=$($check.ExitCode)" }
if ($check.ExitCode -ne 0) { throw "dbsrv --check-settings failed" }

$dbimport = Join-Path $BinDir "dbimport.exe"
if (-not (Test-Path $dbimport)) { throw "dbimport.exe not found at $dbimport" }

& $dbimport --empty --settings (Join-Path $Root "settings.toml") | Out-Null
if ($LASTEXITCODE -ne 0) { throw "dbimport --empty failed with exit code $LASTEXITCODE" }

$packRoot = $DataDir
Remove-Item $packRoot -Recurse -Force -ErrorAction SilentlyContinue
# content-pack migrate needs the legacy map sidecars to emit the maps pack the
# game server requires. The repository does not keep the 16 MiB and 1 MiB
# files, so the helper generates them into a throwaway source tree.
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


function Count-ListenLines {
    $count = 0
    $logs = @(Get-ChildItem ($LogDir) -Filter "*.log" -File -ErrorAction SilentlyContinue)
    foreach ($log in $logs) {
        $text = Get-Content $log.FullName -Raw -ErrorAction SilentlyContinue
        if ($text) { $count += ([regex]::Matches($text, "db server listening")).Count }
    }
    return $count
}

$listenBefore = Count-ListenLines
$server = Start-Process -FilePath $exe -ArgumentList @("--root", $Root) -WorkingDirectory $Root -PassThru -WindowStyle Hidden

$deadline = [DateTime]::UtcNow.AddSeconds(20)
while ([DateTime]::UtcNow -lt $deadline) {
    if ($server.HasExited) { throw "dbsrv exited with code $($server.ExitCode)" }
    if ((Count-ListenLines) -gt $listenBefore) { break }
    Start-Sleep -Milliseconds 250
}

if ((Count-ListenLines) -le $listenBefore) { throw "DBSrv did not report 'db server listening'" }
Start-Sleep -Milliseconds 300

$results = @()
$consoleServer = $null

function Connect-Loopback([int]$Port, [int]$TimeoutMs = 3000) {
    $deadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMs)
    while ([DateTime]::UtcNow -lt $deadline) {
        try {
            $client = [System.Net.Sockets.TcpClient]::new()
            $task = $client.ConnectAsync("127.0.0.1", $Port)
            if ($task.Wait(500) -and $client.Connected) { return $client }
            $client.Close()
        } catch { }
        Start-Sleep -Milliseconds 100
    }
    return $null
}

function Send-InitCode([System.Net.Sockets.TcpClient]$Client) {
    $bytes = [byte[]](0x11, 0xF3, 0x11, 0x1F)
    $Client.GetStream().Write($bytes, 0, $bytes.Length)
}

function Read-WithTimeout([System.Net.Sockets.TcpClient]$Client, [int]$TimeoutMs = 1500) {
    $Client.ReceiveTimeout = $TimeoutMs
    $buffer = New-Object byte[] 4096
    try { return $Client.GetStream().Read($buffer, 0, $buffer.Length) } catch { return 0 }
}

try {
    $game = Connect-Loopback 7514
    if ($game -eq $null) { throw "DB port 7514 did not accept a loopback connection" }
    Start-Sleep -Milliseconds 500
    Send-InitCode $game
    Start-Sleep -Milliseconds 800
    $gameRead = Read-WithTimeout $game
    $results += [pscustomobject]@{ Test = "game accept"; Passed = ($gameRead -gt 0); Detail = "$gameRead bytes" }
    $game.Close()

    $admin = Connect-Loopback 8895
    if ($admin -eq $null) { throw "admin port 8895 did not accept a loopback connection" }
    Start-Sleep -Milliseconds 500
    Send-InitCode $admin
    Start-Sleep -Milliseconds 800
    $adminRead = Read-WithTimeout $admin
    $results += [pscustomobject]@{ Test = "admin accept"; Passed = ($adminRead -gt 0); Detail = "$adminRead bytes" }
    $admin.Close()

    if ($redirectAccept.Wait(5000)) {
        $redirectClient = $redirectAccept.Result
        $stream = $redirectClient.GetStream()
        $stream.ReadTimeout = 2000
        $buffer = New-Object byte[] 4
        $read = $stream.Read($buffer, 0, 4)
        $ok = ($read -eq 4 -and $buffer[0] -eq 0x11 -and $buffer[1] -eq 0xF3 -and $buffer[2] -eq 0x11 -and $buffer[3] -eq 0x1F)
        $results += [pscustomobject]@{ Test = "redirect connect"; Passed = $ok; Detail = ("init bytes: " + (($buffer | ForEach-Object { $_.ToString('X2') }) -join ' ')) }
        $redirectClient.Close()
    } else {
        $results += [pscustomobject]@{ Test = "redirect connect"; Passed = $false; Detail = "no connection" }
    }

    $lan = [System.Net.Dns]::GetHostAddresses([System.Net.Dns]::GetHostName()) |
        Where-Object { $_.AddressFamily -eq "InterNetwork" -and $_.ToString() -ne "127.0.0.1" } |
        Select-Object -First 1
    if ($lan -ne $null) {
        $outer = $null
        try {
            $outer = [System.Net.Sockets.TcpClient]::new()
            $outer.Connect($lan.ToString(), 7514)
            Send-InitCode $outer
            Start-Sleep -Milliseconds 300
            $outerRead = Read-WithTimeout $outer 1000
            $results += [pscustomobject]@{ Test = "unknown IP rejection"; Passed = ($outerRead -eq 0); Detail = "$outerRead bytes from $($lan.ToString())" }
        } catch {
            $results += [pscustomobject]@{ Test = "unknown IP rejection"; Passed = $true; Detail = "connection refused" }
        } finally {
            if ($outer -ne $null) { $outer.Close() }
        }
    } else {
        $results += [pscustomobject]@{ Test = "unknown IP rejection"; Passed = $true; Detail = "skipped (no non-loopback IPv4)" }
    }

    if ($lan -ne $null) {
        $adminOuter = $null
        try {
            $adminOuter = [System.Net.Sockets.TcpClient]::new()
            $adminOuter.Connect($lan.ToString(), 8895)
            Start-Sleep -Milliseconds 300
            $adminOuterRead = Read-WithTimeout $adminOuter 1000
            $results += [pscustomobject]@{ Test = "unlisted admin rejection"; Passed = ($adminOuterRead -eq 0); Detail = "$adminOuterRead bytes from $($lan.ToString())" }
        } catch {
            $results += [pscustomobject]@{ Test = "unlisted admin rejection"; Passed = $true; Detail = "connection refused" }
        } finally {
            if ($adminOuter -ne $null) { $adminOuter.Close() }
        }
    } else {
        $results += [pscustomobject]@{ Test = "unlisted admin rejection"; Passed = $true; Detail = "skipped (no non-loopback IPv4)" }
    }

    if (-not $server.HasExited) { $server.Kill(); $server.WaitForExit() }
    Start-Sleep -Milliseconds 500

    # Empty allowlist: nothing is admitted until reloadsecurity adds loopback;
    # an invalid document keeps the old list active.
    Write-DbSettings ""

    $psi = [System.Diagnostics.ProcessStartInfo]::new()
    $psi.FileName = $exe
    $psi.Arguments = "--root `"$Root`""
    $psi.WorkingDirectory = $Root
    $psi.UseShellExecute = $false
    $psi.RedirectStandardInput = $true
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.EnvironmentVariables["W2PP_FORCE_CONSOLE"] = "1"

    $consoleServer = [System.Diagnostics.Process]::new()
    $consoleServer.StartInfo = $psi
    [void]$consoleServer.Start()

    $consoleOutTask = $consoleServer.StandardOutput.ReadToEndAsync()
    $consoleErrTask = $consoleServer.StandardError.ReadToEndAsync()

    $probe = Connect-Loopback 8895 15000
    if ($probe -eq $null) {
        $results += [pscustomobject]@{ Test = "empty admin allowlist"; Passed = $false; Detail = "admin port did not accept" }
    } else {
        $probe.Close()
        Start-Sleep -Milliseconds 300

        $emptyClient = Connect-Loopback 8895
        $emptyRead = if ($emptyClient -ne $null) { Read-WithTimeout $emptyClient 1500 } else { -1 }
        if ($emptyClient -ne $null) { $emptyClient.Close() }
        $results += [pscustomobject]@{ Test = "empty admin allowlist rejects loopback"; Passed = ($emptyRead -eq 0); Detail = "$emptyRead bytes" }

        Write-DbSettings 'admin_ips = ["127.0.0.1"]'
        $consoleServer.StandardInput.WriteLine("reloadsecurity")
        $consoleServer.StandardInput.Flush()
        Start-Sleep -Milliseconds 800

        $added = Connect-Loopback 8895
        $addedRead = 0
        if ($added -ne $null) {
            Send-InitCode $added
            Start-Sleep -Milliseconds 300
            $addedRead = Read-WithTimeout $added 1500
            $added.Close()
        }
        $results += [pscustomobject]@{ Test = "reloadsecurity adds an address"; Passed = ($addedRead -gt 0); Detail = "$addedRead bytes" }

        Write-DbSettings 'admin_ips = ["127.0.0.256"]'
        $invalidBefore = (Get-FileHash (Join-Path $Root "settings.toml") -Algorithm SHA256).Hash
        $consoleServer.StandardInput.WriteLine("reloadsecurity")
        $consoleServer.StandardInput.Flush()
        Start-Sleep -Milliseconds 800

        $kept = Connect-Loopback 8895
        $keptRead = 0
        if ($kept -ne $null) {
            Send-InitCode $kept
            Start-Sleep -Milliseconds 300
            $keptRead = Read-WithTimeout $kept 1500
            $kept.Close()
        }
        $invalidAfter = (Get-FileHash (Join-Path $Root "settings.toml") -Algorithm SHA256).Hash
        $results += [pscustomobject]@{ Test = "invalid reload keeps the old list"; Passed = ($keptRead -gt 0); Detail = "$keptRead bytes" }
        $results += [pscustomobject]@{ Test = "reloadsecurity does not rewrite settings"; Passed = ($invalidBefore -eq $invalidAfter); Detail = "settingsStable=$($invalidBefore -eq $invalidAfter)" }

        $consoleServer.StandardInput.WriteLine("quit")
        $consoleServer.StandardInput.Close()

        $exited = $consoleServer.WaitForExit(15000)
        if (-not $exited) { $consoleServer.Kill() }

        $consoleOutput = $consoleOutTask.Result
        $logOk = $consoleOutput -match "security settings reloaded" -and
            $consoleOutput -match "dbsrv\.admin_ips\[0\]"
        $results += [pscustomobject]@{ Test = "reloadsecurity logs success and diagnostic"; Passed = $logOk; Detail = "exit=$($consoleServer.ExitCode) success=$($consoleOutput -match 'security settings reloaded') diagnostic=$($consoleOutput -match 'dbsrv\.admin_ips\[0\]')" }

        if (-not $logOk) {
            Write-Host "--- reload console output"
            Write-Host $consoleOutput
            Write-Host "--- reload console error"
            Write-Host $consoleErrTask.Result
        }
    }
}
finally {
    if (-not $server.HasExited) { $server.Kill() }
    if ($consoleServer -ne $null -and -not $consoleServer.HasExited) { $consoleServer.Kill() }
    $redirectListener.Stop()
    Remove-Item Env:\W2PP_FORCE_CONSOLE -ErrorAction SilentlyContinue
    Remove-Item Env:\W2PP_REDIRECT_PASSWORD -ErrorAction SilentlyContinue
}

$results | Format-Table -AutoSize
$failed = @($results | Where-Object { -not $_.Passed })
if ($failed.Count -gt 0) {
    foreach ($r in $results) {
        Write-Host ("{0}: {1} ({2})" -f $r.Test, $r.Passed, $r.Detail)
    }
    exit 1
}
exit 0
