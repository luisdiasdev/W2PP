#requires -Version 5.1
<#
.SYNOPSIS
    Guild-state persistence and startup-sync integration test.

.DESCRIPTION
    Requires W2PP_PG_* (provided by tests/db/run_db_tests.ps1):
      1. starts DBSrv against a throwaway database,
      2. drives a guild counter, castle charge, challenge bid, tax, fame and
         name through the game/DB protocol,
      3. restarts DBSrv and verifies the snapshot still carries every value,
      4. starts TMSrv against that DBSrv and waits for the applied snapshot,
      5. verifies no legacy Guild_*/Chall_*/GuildInfo/Trans.txt file appears.
#>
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

if (-not $env:W2PP_PG_HOST) {
    Write-Host "skip: PostgreSQL is not configured (run through tests/db/run_db_tests.ps1)"
    exit 77
}

function Wait-ForPort([int]$Port, [int]$TimeoutMs = 20000) {
    $deadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMs)
    while ([DateTime]::UtcNow -lt $deadline) {
        try {
            $client = [System.Net.Sockets.TcpClient]::new()
            $task = $client.ConnectAsync("127.0.0.1", $Port)
            if ($task.Wait(300) -and $client.Connected) { $client.Close(); return $true }
            $client.Close()
        } catch { }
        Start-Sleep -Milliseconds 150
    }
    return $false
}

function Wait-ForDbLog([string]$Pattern, [int]$TimeoutMs = 20000, [DateTime]$Since = [DateTime]::MinValue) {
    $deadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMs)
    $logDir = $LogDir

    while ([DateTime]::UtcNow -lt $deadline) {
        $log = Get-ChildItem $logDir -Filter "dbsrv-*.log" -ErrorAction SilentlyContinue |
            Where-Object { $_.LastWriteTime -ge $Since } |
            Sort-Object LastWriteTime -Descending | Select-Object -First 1

        if ($log -ne $null -and (Select-String -Path $log.FullName -Pattern $Pattern -Quiet)) {
            return $true
        }

        Start-Sleep -Milliseconds 150
    }

    return $false
}

function Stop-Server($process) {
    if ($process -eq $null) { return }
    if (-not $process.HasExited) {
        $process.Kill()
        $process.WaitForExit(10000) | Out-Null
    }
}

$packRoot = $DataDir
$manifest = Join-Path $packRoot "manifest.toml"

# The game server requires the maps pack, so a cached manifest that predates it
# (for example one written by an older harness run) is rebuilt instead of
# reused.
$needsMigrate = -not (Test-Path $manifest)
if (-not $needsMigrate) {
    $needsMigrate = -not (Select-String -Path $manifest -Pattern 'id = "maps"' -Quiet)
}
if ($needsMigrate) {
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
}

& (Join-Path $BinDir "content-pack.exe") build --client `
    --content $packRoot --output (Join-Path $DataDir "client") | Out-Null
if ($LASTEXITCODE -ne 0) { throw "content-pack build --client failed" }

$pgPort = if ($env:W2PP_PG_PORT) { $env:W2PP_PG_PORT } else { "5432" }
$pgDatabase = if ($env:W2PP_PG_DATABASE) { $env:W2PP_PG_DATABASE } else { "w2pp" }
$pgUser = if ($env:W2PP_PG_USER) { $env:W2PP_PG_USER } else { "w2pp" }
$pgSslMode = if ($env:W2PP_PG_SSLMODE) { $env:W2PP_PG_SSLMODE } else { "prefer" }

$settings = @"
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

[tmsrv]
local_ip = "127.0.0.1"
"@

$settingsPath = Join-Path $Root "settings.toml"
Set-Content -Path $settingsPath -Value $settings -Encoding ascii

New-Item -ItemType Directory -Force -Path $LogDir | Out-Null


# Legacy guild files must not be created by either server.
$legacyFiles = @(
    (Join-Path $DataDir "Guild_00_00.txt"),
    (Join-Path $DataDir "Chall_00_00.txt"),
    (Join-Path $DataDir "GuildInfo"),
    (Join-Path $DataDir "Trans.txt")
)

foreach ($file in $legacyFiles) {
    if (Test-Path $file) { Remove-Item $file -Force }
}

$dbimport = Start-Process -FilePath (Join-Path $BinDir "dbimport.exe") `
    -ArgumentList @("--empty", "--settings", $settingsPath) `
    -WorkingDirectory $Root -PassThru -WindowStyle Hidden -Wait
if ($dbimport.ExitCode -ne 0) { throw "dbimport --empty failed" }

$guildFixture = Join-Path $env:TEMP "w2pp_guild_fixture_$PID"
Remove-Item $guildFixture -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force -Path $guildFixture | Out-Null
Set-Content -Path (Join-Path $guildFixture "Guild_00_00.txt") `
    -Value "7 1 0 0 0 0 0 0 0 0 0 10 10 10 10 10 0 0 0 0 0 0 0 0 0 0" `
    -Encoding ascii
Set-Content -Path (Join-Path $guildFixture "Chall_00_00.txt") `
    -Value "0 0 0 0 0" -Encoding ascii

$dryReport = Join-Path $guildFixture "dry.txt"
$dry = Start-Process -FilePath (Join-Path $BinDir "dbimport.exe") `
    -ArgumentList @("--guild-state", $guildFixture, "--settings", $settingsPath,
        "--dry-run", "--report", $dryReport) `
    -WorkingDirectory $Root -PassThru -WindowStyle Hidden -Wait
if ($dry.ExitCode -ne 0) {
    if (Test-Path $dryReport) { Get-Content $dryReport | ForEach-Object { Write-Host "guild import: $_" } }
    throw "dbimport --guild-state --dry-run failed"
}
if (-not (Select-String -Path $dryReport -Pattern "dry-run group 0" -Quiet)) {
    throw "guild import dry-run did not report group 0"
}
Remove-Item $guildFixture -Recurse -Force -ErrorAction SilentlyContinue

$dbsrv = $null
$tmsrv = $null

try {
    $dbsrv = Start-Process -FilePath (Join-Path $BinDir "dbsrv.exe") `
        -ArgumentList @("--root", $Root) -WorkingDirectory $Root -PassThru -WindowStyle Hidden

    if (-not (Wait-ForDbLog "db server listening")) { throw "DBSrv did not start" }

    & (Join-Path $BinDir "guild_probe.exe") set 127.0.0.1 7514 0 42 1234 7
    if ($LASTEXITCODE -ne 0) { throw "guild_probe set failed with $LASTEXITCODE" }

    Stop-Server $dbsrv
    Start-Sleep -Milliseconds 500
    $restartTime = Get-Date
    $dbsrv = Start-Process -FilePath (Join-Path $BinDir "dbsrv.exe") `
        -ArgumentList @("--root", $Root) -WorkingDirectory $Root -PassThru -WindowStyle Hidden

    if (-not (Wait-ForDbLog "db server listening" 20000 $restartTime)) {
        throw "DBSrv did not start after restart"
    }

    & (Join-Path $BinDir "guild_probe.exe") get 127.0.0.1 7514 0 42 1234 7
    if ($LASTEXITCODE -ne 0) { throw "guild_probe get failed with $LASTEXITCODE" }

    $tmsrv = Start-Process -FilePath (Join-Path $BinDir "tmsrv.exe") `
        -ArgumentList @("--root", $Root) -WorkingDirectory $Root -PassThru -WindowStyle Hidden

    $deadline = [DateTime]::UtcNow.AddSeconds(20)
    $applied = $false

    while ([DateTime]::UtcNow -lt $deadline) {
        if ($tmsrv.HasExited) { throw "tmsrv exited with code $($tmsrv.ExitCode)" }

        foreach ($log in Get-ChildItem ($LogDir) -Filter "tmsrv-*.log" -ErrorAction SilentlyContinue) {
            if (Select-String -Path $log.FullName -Pattern "guild state applied group 0 server 0" -Quiet) {
                $applied = $true
                break
            }
        }

        if ($applied) { break }
        Start-Sleep -Milliseconds 250
    }

    if (-not $applied) { throw "TMSrv did not apply the guild snapshot" }

    foreach ($file in $legacyFiles) {
        if (Test-Path $file) { throw "legacy guild file was created: $file" }
    }

    Write-Host "guild state restart and TMSrv snapshot sync passed"
}
finally {
    Stop-Server $tmsrv
    Stop-Server $dbsrv
}

exit 0
