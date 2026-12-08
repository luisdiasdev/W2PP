#requires -Version 5.1
<#
.SYNOPSIS
    Live DBSrv + PostgreSQL login smoke test.

.DESCRIPTION
    Requires W2PP_PG_* (provided by tests/db/run_db_tests.ps1):
      1. writes settings.toml for the compose database,
      2. generates a known legacy account tree and imports it with dbimport,
      3. starts DBSrv and waits for the DB port,
      4. runs db_login_probe for a valid login, a wrong password and a missing
         account,
      5. stops DBSrv and removes the fixture.

    Exit 0 when the admitted/wrong/missing signals are the expected ones.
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

if (-not $env:W2PP_PG_HOST) {
    Write-Host "skip: PostgreSQL is not configured (run through tests/db/run_db_tests.ps1)"
    exit 77
}

$server = $null
$fixtureRoot = Join-Path $env:TEMP "w2pp_e2e_fixture_$PID"

function Count-ListenLines {
    $count = 0

    $logs = @(Get-ChildItem ($LogDir) -Filter "*.log" -File -ErrorAction SilentlyContinue)

    foreach ($log in $logs) {
        $text = Get-Content $log.FullName -Raw -ErrorAction SilentlyContinue
        if ($text) { $count += ([regex]::Matches($text, "db server listening")).Count }
    }

    return $count
}

function Start-DbServer {
    $before = Count-ListenLines

    $script:server = Start-Process -FilePath (Join-Path $BinDir "dbsrv.exe") `
        -ArgumentList @("--root", $Root) -WorkingDirectory $Root -PassThru -WindowStyle Hidden

    $deadline = [DateTime]::UtcNow.AddSeconds(20)

    while ([DateTime]::UtcNow -lt $deadline) {
        if ($script:server.HasExited) { throw "dbsrv exited with code $($script:server.ExitCode)" }
        if ((Count-ListenLines) -gt $before) { Start-Sleep -Milliseconds 300; return }
        Start-Sleep -Milliseconds 250
    }

    throw "DBSrv did not listen on 7514"
}

try {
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

    $check = Start-Process -FilePath (Join-Path $BinDir "dbsrv.exe") `
        -ArgumentList @("--root", $Root, "--check-settings") -WorkingDirectory $Root `
        -PassThru -WindowStyle Hidden -Wait
    if ($check.ExitCode -ne 0) { throw "dbsrv --check-settings failed" }

    if (Test-Path $fixtureRoot) { Remove-Item $fixtureRoot -Recurse -Force }

    & (Join-Path $BinDir "legacy_fixture.exe") $fixtureRoot E2E hunter2 E2ECHAR | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "legacy_fixture failed" }

    & (Join-Path $BinDir "dbimport.exe") --source $fixtureRoot --settings $settingsPath --report (Join-Path $fixtureRoot "import.txt") | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "dbimport failed" }
    Get-Content (Join-Path $fixtureRoot "import.txt") | ForEach-Object { Write-Host "import: $_" }

    Start-DbServer

    & (Join-Path $BinDir "db_login_probe.exe") 127.0.0.1 7514 MISSING hunter2
    $missing = $LASTEXITCODE

    & (Join-Path $BinDir "db_login_probe.exe") 127.0.0.1 7514 E2E wrong
    $wrong = $LASTEXITCODE

    & (Join-Path $BinDir "db_login_probe.exe") 127.0.0.1 7514 E2E hunter2
    $admitted = $LASTEXITCODE

    Write-Host "probe results: admitted=$admitted wrong=$wrong missing=$missing"

    if ($admitted -ne 0) {
        if (Test-Path ($LogDir)) {
            Get-ChildItem ($LogDir) -File | ForEach-Object {
                Write-Host "log $($_.Name):"
                Get-Content $_.FullName -Tail 20 | ForEach-Object { Write-Host "  $_" }
            }
        }
        throw "valid login was not admitted"
    }
    if ($wrong -ne 2) { throw "wrong password did not report the failure signal" }
    if ($missing -ne 2) { throw "missing account did not report the failure signal" }
} finally {
    if ($server -ne $null -and -not $server.HasExited) {
        $server.Kill()
        $server.WaitForExit()
    }
    if (Test-Path $fixtureRoot) { Remove-Item $fixtureRoot -Recurse -Force }
}

exit 0
