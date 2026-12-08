#requires -Version 5.1
<#
.SYNOPSIS
    Protocol-level DBSrv path verification (repository-backed admin paths).

.DESCRIPTION
    Requires W2PP_PG_* (provided by tests/db/run_db_tests.ps1). It imports a
    fixture tree, starts DBSrv and drives the real protocols:

      - character create / duplicate / delete / arch create / transfer
      - capsule put-in, restart, capsule info and take-out through the
        database-backed item grant (no Common/ImportItem file)
      - NP admin login, account request/save/disable/enable and donation
        through AccountRepository
      - online item grant (character selected), offline cargo delivery and a
        full-cargo failure
      - ranking/status reads and a scan proving no legacy output files appear

    It also asserts that the NP account reply carries an empty password field
    and that no log or report line contains a fixture credential.

    Exit 0 on success, 77 when PostgreSQL is not configured.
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
$redirect = $null
$redirectPort = 18895
$fixtureRoot = Join-Path $env:TEMP "w2pp_paths_fixture_$PID"
$redirectLog = Join-Path $env:TEMP "w2pp_paths_redirect_$PID.log"
$redirectErr = Join-Path $env:TEMP "w2pp_paths_redirect_$PID.err"
$grantLog = Join-Path $env:TEMP "w2pp_paths_grant_$PID.log"
$grantErr = Join-Path $env:TEMP "w2pp_paths_grant_$PID.err"
$grantProcess = $null

$legacyPaths = @(
    (Join-Path $DataDir "ImportItem"),
    (Join-Path $DataDir "ImportDonate"),
    (Join-Path $DataDir "ImportUser"),
    (Join-Path $DataDir "ImportDonateError"),
    (Join-Path $DataDir "Error"),
    (Join-Path $DataDir "Ranking.txt"),
    (Join-Path $DataDir "data00.csv"),
    (Join-Path $DataDir "record0"),
    (Join-Path $DataDir "serv00\update"),
    (Join-Path $Root "Import\Item"),
    (Join-Path $Root "Import\User"),
    (Join-Path $Root "Import\Donate"),
    "C:\wamp\www\serv00.htm",
    "S:\export"
)

$legacyBefore = @{}
foreach ($path in $legacyPaths) {
    $legacyBefore[$path] = Test-Path $path
}

function Invoke-Tool([string]$Executable, [string[]]$Arguments) {
    $output = & $Executable @Arguments 2>&1
    return [pscustomobject]@{
        Code = $LASTEXITCODE
        Output = ($output -join "`n")
    }
}

function Assert-Exit($Result, [int]$Expected, [string]$Label) {
    if ($Result.Code -ne $Expected) {
        Write-Host $Result.Output
        throw "$Label expected exit $Expected but got $($Result.Code)"
    }

    Write-Host "ok: $Label"
}

function Assert-Contains([string]$Text, [string]$Needle, [string]$Label) {
    if ($Text -notmatch [regex]::Escape($Needle)) {
        Write-Host $Text
        throw "$Label did not contain '$Needle'"
    }

    Write-Host "ok: $Label"
}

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

    # Wait for the startup log line rather than opening a probe connection: an
    # early connect/close occupies the only game slot for a moment and makes the
    # first real probe look refused.
    $deadline = [DateTime]::UtcNow.AddSeconds(30)

    while ([DateTime]::UtcNow -lt $deadline) {
        if ($script:server.HasExited) {
            throw "dbsrv exited with code $($script:server.ExitCode)"
        }

        if ((Count-ListenLines) -gt $before) {
            Start-Sleep -Milliseconds 300
            return
        }

        Start-Sleep -Milliseconds 250
    }

    throw "DBSrv did not report 'db server listening'"
}

function Stop-DbServer {
    if ($script:server -ne $null -and -not $script:server.HasExited) {
        $script:server.Kill()
        $script:server.WaitForExit()
    }

    $script:server = $null
}

function Invoke-Probe([string]$Action, [string[]]$Arguments) {
    return Invoke-Tool (Join-Path $BinDir "db_path_probe.exe") (@($Action) + $Arguments)
}

function Wait-Login([string]$Account, [string]$Password, [int]$Seconds) {
    $deadline = [DateTime]::UtcNow.AddSeconds($Seconds)
    $last = $null

    while ([DateTime]::UtcNow -lt $deadline) {
        $last = Invoke-Probe "login" @("127.0.0.1", "7514", $Account, $Password)
        if ($last.Code -eq 0) { return $last }
        Start-Sleep -Milliseconds 500
    }

    return $last
}

function Get-PgContainer {
    if (-not $env:W2PP_PG_PORT) { throw "W2PP_PG_PORT is not set" }

    $id = (& docker ps -q --filter "publish=$env:W2PP_PG_PORT" | Select-Object -First 1)
    if (-not $id) { throw "cannot find the PostgreSQL container for port $env:W2PP_PG_PORT" }

    return $id.Trim()
}

function Invoke-Sql([string]$Sql) {
    $database = if ($env:W2PP_PG_DATABASE) { $env:W2PP_PG_DATABASE } else { "w2pp" }
    $user = if ($env:W2PP_PG_USER) { $env:W2PP_PG_USER } else { "w2pp" }

    $output = $Sql | & docker exec -i $script:pgContainer psql `
        -U $user -d $database -v ON_ERROR_STOP=1 -At -F "|" 2>&1

    if ($LASTEXITCODE -ne 0) {
        Write-Host ($output -join "`n")
        throw "psql failed for: $Sql"
    }

    return ($output -join "`n")
}

function Wait-Sql([string]$Sql, [scriptblock]$Predicate, [int]$Seconds, [string]$Label) {
    $deadline = [DateTime]::UtcNow.AddSeconds($Seconds)
    $last = ""

    while ([DateTime]::UtcNow -lt $deadline) {
        $last = Invoke-Sql $Sql
        if (& $Predicate $last) { return $last }
        Start-Sleep -Milliseconds 500
    }

    throw "$Label timed out (last value: '$last')"
}

try {
    # ---------------------------------------------------------------- setup
    $pgPort = if ($env:W2PP_PG_PORT) { $env:W2PP_PG_PORT } else { "5432" }
    $pgDatabase = if ($env:W2PP_PG_DATABASE) { $env:W2PP_PG_DATABASE } else { "w2pp" }
    $pgUser = if ($env:W2PP_PG_USER) { $env:W2PP_PG_USER } else { "w2pp" }
    $pgSslMode = if ($env:W2PP_PG_SSLMODE) { $env:W2PP_PG_SSLMODE } else { "prefer" }
    $script:pgContainer = Get-PgContainer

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
admin_ips = ["127.0.0.1"]

[dbsrv.redirect]
enabled = true
host = "127.0.0.1"
port = $redirectPort
client_id = "dbclient"

[tmsrv]
local_ip = "127.0.0.1"
"@

    $settingsPath = Join-Path $Root "settings.toml"
    Set-Content -Path $settingsPath -Value $settings -Encoding ascii
    $env:W2PP_REDIRECT_PASSWORD = "dbpass"

    $check = Start-Process -FilePath (Join-Path $BinDir "dbsrv.exe") `
        -ArgumentList @("--root", $Root, "--check-settings") -WorkingDirectory $Root `
        -PassThru -WindowStyle Hidden -Wait
    if ($check.ExitCode -ne 0) { throw "dbsrv --check-settings failed" }

    $logDir = $LogDir
    if (-not (Test-Path $logDir)) { New-Item -ItemType Directory -Force -Path $logDir | Out-Null }
    Remove-Item "$logDir\*" -Force -ErrorAction SilentlyContinue

    if (Test-Path $fixtureRoot) { Remove-Item $fixtureRoot -Recurse -Force }

    $fixture = Join-Path $BinDir "legacy_fixture.exe"
    $disPassword = "#discred"
    $blkPassword = "@blkcred"

    Assert-Exit (Invoke-Tool $fixture @($fixtureRoot, "PTH", "hunter2", "PTHCHAR", "20")) 0 "fixture PTH"
    Assert-Exit (Invoke-Tool $fixture @($fixtureRoot, "PTHADM", "hunter2", "PTHADMINCHAR", "1003")) 0 "fixture PTHADM"
    Assert-Exit (Invoke-Tool $fixture @($fixtureRoot, "PTHDEL", "_delcred", "PTHDELCHAR", "20")) 0 "fixture PTHDEL"
    Assert-Exit (Invoke-Tool $fixture @($fixtureRoot, "PTHDIS", $disPassword, "PTHDISCHAR", "20")) 0 "fixture PTHDIS"
    Assert-Exit (Invoke-Tool $fixture @($fixtureRoot, "PTHBLK", $blkPassword, "PTHBLKCHAR", "20")) 0 "fixture PTHBLK"
    Assert-Exit (Invoke-Tool $fixture @($fixtureRoot, "PTHBULK", "hunter2", "PTHBULKCHAR", "20")) 0 "fixture PTHBULK"
    Assert-Exit (Invoke-Tool $fixture @($fixtureRoot, "PTHFULL", "hunter2", "PTHFULLCHAR", "20")) 0 "fixture PTHFULL"

    $importReport = Join-Path $fixtureRoot "import.txt"
    Assert-Exit (Invoke-Tool (Join-Path $BinDir "dbimport.exe") @("--source", $fixtureRoot, "--settings", $settingsPath, "--report", $importReport)) 0 "dbimport"

    # The transfer path needs the redirect (admin-client) link, so stand it up
    # before DBSrv connects.
    $redirect = Start-Process -FilePath (Join-Path $BinDir "db_path_probe.exe") `
        -ArgumentList @("redirect", "$redirectPort") -PassThru -WindowStyle Hidden `
        -RedirectStandardOutput $redirectLog -RedirectStandardError $redirectErr

    if ($redirect.HasExited) { throw "redirect probe exited with code $($redirect.ExitCode)" }
    Start-Sleep -Milliseconds 500
    if ($redirect.HasExited) { throw "redirect probe exited with code $($redirect.ExitCode)" }

    Start-DbServer

    $login = @("127.0.0.1", "7514", "PTH", "hunter2")

    # Ranking and status are database reads, not file publishers.
    $ranked = Wait-Sql @"
SELECT count(*) FROM (
    SELECT c.character_id
    FROM w2pp.accounts a
    JOIN w2pp.characters c ON c.account_id = a.account_id
    JOIN w2pp.character_extras e ON e.character_id = c.character_id
    WHERE a.updated_at >= (CASE WHEN extract(month FROM now()) = 1
                                THEN date_trunc('year', now())
                                ELSE date_trunc('month', now()) - interval '1 month'
                           END)
      AND length(c.name) > 0 AND c.base_level < 1000
) ranked
"@ { param($value) [int]$value -gt 0 } 10 "ranking read"
    Write-Host "ok: ranking query returned $ranked rows"

    $sessions = Invoke-Sql "SELECT count(*) FROM pg_stat_activity WHERE datname = current_database()"
    if ([int]$sessions -lt 1) { throw "status query found no database sessions" }
    Write-Host "ok: status query reports $sessions database sessions"

    # ---------------------------------------------- character paths
    Assert-Exit (Invoke-Probe "create" ($login + @("1", "0", "PTHNEW"))) 0 "create character"
    Assert-Exit (Invoke-Probe "create" ($login + @("2", "0", "PTHNEW"))) 2 "duplicate character name refused"
    Assert-Exit (Invoke-Probe "delete" ($login + @("1", "PTHNEW", "hunter2"))) 0 "delete character"
    Assert-Exit (Invoke-Probe "create" ($login + @("1", "0", "PTHNEW"))) 0 "freed name can be reused"
    Assert-Exit (Invoke-Probe "delete" ($login + @("1", "PTHNEW", "hunter2"))) 0 "delete reused character"

    Assert-Exit (Invoke-Probe "arch" ($login + @("0", "PTHARCH", "1", "0"))) 0 "arch character create"
    Assert-Exit (Invoke-Probe "arch" ($login + @("0", "PTHCHAR", "1", "0"))) 2 "duplicate arch name refused"

    Assert-Exit (Invoke-Probe "transfer" ($login + @("1", "PTHARCH", "PTHTRANS"))) 0 "character transfer"
    Assert-Exit (Invoke-Probe "create" ($login + @("1", "0", "PTHARCH"))) 0 "transfer releases the old name"
    Assert-Exit (Invoke-Probe "delete" ($login + @("1", "PTHARCH", "hunter2"))) 0 "cleanup transferred slot"

    # ----------------------------------------------- capsule paths
    Assert-Exit (Invoke-Probe "putin" ($login + @("0"))) 0 "capsule put-in"

    $importItem = Join-Path $DataDir "ImportItem"
    if (-not $legacyBefore[$importItem] -and (Test-Path $importItem)) {
        throw "capsule put-in created Common/ImportItem"
    }

    $capsuleId = Wait-Sql @"
SELECT capsule_id FROM w2pp.characters
WHERE name_key = convert_to('PTHCHAR', 'UTF8') AND capsule_id IS NOT NULL
"@ { param($value) $value -match '^\d+$' } 10 "capsule row"
    Write-Host "capsule id from characters row: $capsuleId"

    $cargoCount = Wait-Sql @"
SELECT count(*) FROM w2pp.account_cargo c
JOIN w2pp.accounts a ON a.account_id = c.account_id
WHERE a.name_key = convert_to('PTH', 'UTF8') AND c.item_index = 3443
"@ { param($value) [int]$value -ge 1 } 15 "capsule grant cargo delivery"
    Write-Host "ok: capsule item delivered to cargo ($cargoCount row)"

    Stop-DbServer
    Start-DbServer

    $info = Invoke-Probe "info" @("127.0.0.1", "7514", "$capsuleId")
    Assert-Exit $info 0 "capsule survives restart"
    Assert-Contains $info.Output "capsule-info index=$capsuleId" "capsule info names the id"

    Assert-Exit (Invoke-Probe "out" ($login + @("1", "PTHCAP"))) 0 "capsule take-out restores the character"
    Assert-Exit (Invoke-Probe "info" @("127.0.0.1", "7514", "$capsuleId")) 2 "capsule row removed after take-out"

    $restored = Invoke-Probe "login" $login
    Assert-Exit $restored 0 "login after capsule take-out"
    Assert-Contains $restored.Output "name=PTHCAP" "restored character is in the account"

    # --------------------------------------------------- admin paths
    $admin = @("127.0.0.1", "8895", "PTHADM", "hunter2")

    $request = Invoke-Probe "admin-request" ($admin + @("PTH"))
    Assert-Exit $request 0 "admin account request"
    Assert-Contains $request.Output "state=0" "normal state reported"
    Assert-Contains $request.Output "passwordbytes=0" "admin reply has an empty password field"

    $deleted = Invoke-Probe "admin-request" ($admin + @("PTHDEL"))
    Assert-Contains $deleted.Output "state=2" "deleted state reported"

    $disabled = Invoke-Probe "admin-request" ($admin + @("PTHDIS"))
    Assert-Contains $disabled.Output "state=3" "disabled state reported"

    $blocked = Invoke-Probe "admin-request" ($admin + @("PTHBLK"))
    Assert-Contains $blocked.Output "state=1" "blocked state reported"

    Assert-Exit (Invoke-Probe "admin-save" ($admin + @("PTH", "4242"))) 0 "admin account save"
    $saved = Invoke-Probe "admin-request" ($admin + @("PTH"))
    Assert-Contains $saved.Output "coin=4242" "admin save persisted the coin"

    Assert-Exit (Invoke-Probe "admin-disable" ($admin + @("PTH", "0", "0"))) 0 "admin disable"
    $afterDisable = Invoke-Probe "admin-request" ($admin + @("PTH"))
    Assert-Contains $afterDisable.Output "state=1" "disabled state persisted"

    Assert-Exit (Invoke-Probe "admin-enable" ($admin + @("PTH"))) 0 "admin enable"
    $afterEnable = Invoke-Probe "admin-request" ($admin + @("PTH"))
    Assert-Contains $afterEnable.Output "state=0" "enable restores the normal state"

    Assert-Exit (Invoke-Probe "login" $login) 0 "password survives an admin save"

    # ------------------------------------------------------ donation
    $beforeDonate = Invoke-Probe "admin-request" ($admin + @("PTH"))
    Assert-Contains $beforeDonate.Output "donate=0" "fixture starts with no donation"

    $donated = Invoke-Probe "admin-donate" ($admin + @("PTH", "15"))
    Assert-Exit $donated 0 "admin donation"
    Assert-Contains $donated.Output "donate=15" "donation is committed"

    Stop-DbServer
    Start-DbServer

    $afterRestart = Invoke-Probe "admin-request" ($admin + @("PTH"))
    Assert-Contains $afterRestart.Output "donate=15" "donation survives a DBSrv restart"

    # --------------------------------------------------- online grant
    $grantProcess = Start-Process -FilePath (Join-Path $BinDir "db_path_probe.exe") `
        -ArgumentList @("hold-online", "127.0.0.1", "7514", "PTH", "hunter2", "0") `
        -PassThru -WindowStyle Hidden `
        -RedirectStandardOutput $grantLog -RedirectStandardError $grantErr

    $deadline = [DateTime]::UtcNow.AddSeconds(15)
    while ([DateTime]::UtcNow -lt $deadline) {
        if ($grantProcess.HasExited) { throw "online grant probe exited before character login" }
        if ((Test-Path $grantLog) -and ((Get-Content $grantLog -Raw) -match "online slot=0")) { break }
        Start-Sleep -Milliseconds 250
    }

    if (-not ((Get-Content $grantLog -Raw) -match "online slot=0")) {
        throw "online grant probe did not select a character"
    }

    $onlineGrant = Invoke-Sql @"
INSERT INTO w2pp.item_grants (account_id, item_index, note)
SELECT account_id, 500, 'integration online'
FROM w2pp.accounts WHERE name_key = convert_to('PTH', 'UTF8')
RETURNING grant_id
"@
    $onlineGrantId = ($onlineGrant -split "`n")[0].Trim()

    if (-not $grantProcess.WaitForExit(20000)) {
        Write-Host "grant row: $(Invoke-Sql "SELECT state, note FROM w2pp.item_grants WHERE grant_id = $onlineGrantId")"
        Write-Host "cargo 500: $(Invoke-Sql @"
SELECT count(*) FROM w2pp.account_cargo c
JOIN w2pp.accounts a ON a.account_id = c.account_id
WHERE a.name_key = convert_to('PTH', 'UTF8') AND c.item_index = 500
"@)"
        $grantProcess.Kill()
        $grantProcess.WaitForExit()
        throw "online grant probe did not receive the item"
    }

    if ($grantProcess.ExitCode -ne 0) {
        Get-Content $grantLog -ErrorAction SilentlyContinue | ForEach-Object { Write-Host $_ }
        Get-Content $grantErr -ErrorAction SilentlyContinue | ForEach-Object { Write-Host $_ }
        throw "online grant probe failed with exit code $($grantProcess.ExitCode)"
    }

    $grantText = Get-Content $grantLog -Raw
    Assert-Contains $grantText "online-item index=500" "online grant delivered through the item message"

    $onlineState = Wait-Sql "SELECT state FROM w2pp.item_grants WHERE grant_id = $onlineGrantId" `
        { param($value) "$value".Trim() -eq "1" } 10 "online grant applied state"
    Write-Host "ok: online grant $onlineGrantId state=$($onlineState.Trim())"

    $onlineCargo = Invoke-Sql @"
SELECT count(*) FROM w2pp.account_cargo c
JOIN w2pp.accounts a ON a.account_id = c.account_id
WHERE a.name_key = convert_to('PTH', 'UTF8') AND c.item_index = 500
"@
    if ([int]$onlineCargo -ne 0) { throw "online grant also wrote to cargo" }

    # -------------------------------------------------- offline grant
    $offlineGrant = Invoke-Sql @"
INSERT INTO w2pp.item_grants (account_id, item_index, note)
SELECT account_id, 500, 'integration offline'
FROM w2pp.accounts WHERE name_key = convert_to('PTHBULK', 'UTF8')
RETURNING grant_id
"@
    $offlineGrantId = ($offlineGrant -split "`n")[0].Trim()

    Wait-Sql "SELECT state FROM w2pp.item_grants WHERE grant_id = $offlineGrantId" `
        { param($value) "$value".Trim() -eq "1" } 15 "offline grant applied state" | Out-Null

    $offlineCargo = Invoke-Probe "cargo" @("127.0.0.1", "7514", "PTHBULK", "hunter2")
    Assert-Exit $offlineCargo 0 "offline grant cargo account login"
    Assert-Contains $offlineCargo.Output "index=500" "offline grant delivered to cargo"

    # ---------------------------------------------------- full cargo
    Invoke-Sql @"
INSERT INTO w2pp.account_cargo
    (account_id, position, item_index, effect0, effect1, effect2)
SELECT a.account_id, p, 401, 0, 0, 0
FROM w2pp.accounts a CROSS JOIN generate_series(0, 127) AS p
WHERE a.name_key = convert_to('PTHFULL', 'UTF8')
ON CONFLICT (account_id, position) DO NOTHING
"@ | Out-Null

    $fullGrant = Invoke-Sql @"
INSERT INTO w2pp.item_grants (account_id, item_index, note)
SELECT account_id, 600, 'integration full'
FROM w2pp.accounts WHERE name_key = convert_to('PTHFULL', 'UTF8')
RETURNING grant_id
"@
    $fullGrantId = ($fullGrant -split "`n")[0].Trim()

    Wait-Sql "SELECT state FROM w2pp.item_grants WHERE grant_id = $fullGrantId" `
        { param($value) "$value".Trim() -eq "2" } 15 "full-cargo failed state" | Out-Null

    $fullNote = Invoke-Sql "SELECT note FROM w2pp.item_grants WHERE grant_id = $fullGrantId"
    Assert-Contains $fullNote "no free account_cargo position" "full-cargo diagnostic recorded"

    $fullItem = Invoke-Sql @"
SELECT count(*) FROM w2pp.account_cargo c
JOIN w2pp.accounts a ON a.account_id = c.account_id
WHERE a.name_key = convert_to('PTHFULL', 'UTF8') AND c.item_index = 600
"@
    if ([int]$fullItem -ne 0) { throw "full-cargo grant wrote the item anyway" }

    # ---------------------------------------------- legacy path scan
    foreach ($path in $legacyPaths) {
        if (-not $legacyBefore[$path] -and (Test-Path $path)) {
            throw "legacy path was created during the session: $path"
        }
    }

    $logText = ""
    if (Test-Path $logDir) {
        $logText = (@(Get-ChildItem $logDir -Filter "*.log" -File) |
            ForEach-Object { Get-Content $_.FullName -Raw }) -join "`n"
    }

    Assert-Contains $logText "ranking entries" "ranking load is logged"
    Write-Host "ok: no retired output path was created"

    # ------------------------------------- credential non-disclosure scan
    $secretValues = @("hunter2", "delcred", "discred", "blkcred")
    $sources = @()

    if (Test-Path ($LogDir)) {
        $sources += @(Get-ChildItem ($LogDir) -File |
            Where-Object { $_.Extension -eq ".txt" })
    }

    if (Test-Path $importReport) {
        $sources += Get-Item $importReport
    }

    foreach ($source in $sources) {
        $text = Get-Content $source.FullName -Raw
        foreach ($secret in $secretValues) {
            if ($text -and $text.Contains($secret)) {
                throw "credential '$secret' was written to $($source.FullName)"
            }
        }
    }

    Write-Host "ok: no fixture credential appears in logs or reports"
} finally {
    Stop-DbServer

    if ($grantProcess -ne $null -and -not $grantProcess.HasExited) {
        $grantProcess.Kill()
        $grantProcess.WaitForExit()
    }

    if ($redirect -ne $null -and -not $redirect.HasExited) {
        $redirect.Kill()
        $redirect.WaitForExit()
    }

    if ($redirect -ne $null -and $redirect.HasExited) {
        Write-Host "redirect exit code: $($redirect.ExitCode)"
    }

    foreach ($file in @($redirectLog, $redirectErr, $grantLog, $grantErr)) {
        if (Test-Path $file) {
            Write-Host "--- $file"
            Get-Content $file -ErrorAction SilentlyContinue | ForEach-Object { Write-Host $_ }
            Remove-Item $file -Force -ErrorAction SilentlyContinue
        }
    }

    if (Test-Path $fixtureRoot) { Remove-Item $fixtureRoot -Recurse -Force }

    Remove-Item Env:\W2PP_REDIRECT_PASSWORD -ErrorAction SilentlyContinue
}

exit 0
