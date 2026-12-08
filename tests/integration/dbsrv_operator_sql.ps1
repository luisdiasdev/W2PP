#requires -Version 5.1
<#
.SYNOPSIS
    Runs the raw-SQL operator examples from docs/operations.md against the
    throwaway PostgreSQL stack.

.DESCRIPTION
    Requires W2PP_PG_* (provided by tests/db/run_db_tests.ps1). It creates a
    scratch store with `dbimport --empty`, seeds one account, character and
    extras row, then runs the documented donation, cargo/inventory, item-grant,
    ranking, status, COPY and pg_dump examples and verifies the resulting rows.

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

if (-not $env:W2PP_PG_HOST) {
    Write-Host "skip: PostgreSQL is not configured (run through tests/db/run_db_tests.ps1)"
    exit 77
}

function Get-PgContainer {
    if (-not $env:W2PP_PG_PORT) { throw "W2PP_PG_PORT is not set" }

    $id = (& docker ps -q --filter "publish=$env:W2PP_PG_PORT" | Select-Object -First 1)
    if (-not $id) { throw "cannot find the PostgreSQL container for port $env:W2PP_PG_PORT" }

    return $id.Trim()
}

function Invoke-Sql([string]$Sql) {
    $output = $Sql | & docker exec -i $script:pgContainer psql `
        -U $script:pgUser -d $script:pgDatabase -v ON_ERROR_STOP=1 -qAt -F "|" 2>&1

    if ($LASTEXITCODE -ne 0) {
        Write-Host ($output -join "`n")
        throw "psql failed for: $Sql"
    }

    return ($output -join "`n")
}

function Invoke-SqlRows([string]$Sql) {
    $output = $Sql | & docker exec -i $script:pgContainer psql `
        -U $script:pgUser -d $script:pgDatabase -v ON_ERROR_STOP=1 -q 2>&1

    if ($LASTEXITCODE -ne 0) {
        Write-Host ($output -join "`n")
        throw "psql failed for: $Sql"
    }

    return ($output -join "`n")
}

function Assert-Scalar([string]$Sql, [string]$Expected, [string]$Label) {
    $value = (Invoke-Sql $Sql).Trim()

    if ($value -ne $Expected) {
        throw "$Label expected '$Expected' but got '$value'"
    }

    Write-Host "ok: $Label"
}

try {
    $script:pgContainer = Get-PgContainer
    $script:pgDatabase = if ($env:W2PP_PG_DATABASE) { $env:W2PP_PG_DATABASE } else { "w2pp" }
    $script:pgUser = if ($env:W2PP_PG_USER) { $env:W2PP_PG_USER } else { "w2pp" }

    $pgPort = if ($env:W2PP_PG_PORT) { $env:W2PP_PG_PORT } else { "5432" }
    $pgSslMode = if ($env:W2PP_PG_SSLMODE) { $env:W2PP_PG_SSLMODE } else { "prefer" }

    $settings = @"
config_version = 1

[[server_list.groups]]
address = "127.0.0.1"
game_servers = ["127.0.0.1"]

[dbsrv]
host = "$($env:W2PP_PG_HOST)"
port = $pgPort
database = "$($script:pgDatabase)"
user = "$($script:pgUser)"
sslmode = "$pgSslMode"
admin_ips = ["127.0.0.1"]

[tmsrv]
local_ip = "127.0.0.1"
"@

    $settingsPath = Join-Path $Root "settings-operator-sql.toml"
    Set-Content -Path $settingsPath -Value $settings -Encoding ascii

    $dbimport = Join-Path $BinDir "dbimport.exe"
    if (-not (Test-Path $dbimport)) { throw "dbimport.exe not found at $dbimport" }

    & $dbimport --empty --settings $settingsPath | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "dbimport --empty failed with exit code $LASTEXITCODE" }

    $accountSql = @"
INSERT INTO w2pp.accounts (name, name_key, password_hash, temp_key, short_skill)
VALUES (convert_to('SQLACC', 'UTF8'), convert_to(upper('SQLACC'), 'UTF8'),
        '`$2b`$10`$0123456789012345678901234567890123456789012345678901234567890',
        decode(repeat('00', 52), 'hex'), decode(repeat('00', 64), 'hex'))
RETURNING account_id;
"@
    $accountId = (Invoke-Sql $accountSql).Trim()

    $characterSql = @"
INSERT INTO w2pp.characters
    (account_id, slot, name, name_key, base_level, current_level, exp, "class", skill_bar)
VALUES ($accountId, 0, convert_to('SQLCHAR', 'UTF8'), convert_to('SQLCHAR', 'UTF8'),
        50, 50, 4242, 0, decode('00000000', 'hex'))
RETURNING character_id;
"@
    $characterId = (Invoke-Sql $characterSql).Trim()

    Invoke-Sql "INSERT INTO w2pp.character_extras (character_id) VALUES ($characterId)" | Out-Null

    # Donation example.
    Invoke-Sql @"
UPDATE w2pp.accounts
SET donate = donate + 100, updated_at = now()
WHERE name_key = convert_to(upper('SQLACC'), 'UTF8');
"@ | Out-Null
    Assert-Scalar "SELECT donate FROM w2pp.accounts WHERE account_id = $accountId" 100 "donation SQL"

    # Cargo free-position example.
    Invoke-Sql @"
INSERT INTO w2pp.account_cargo
    (account_id, position, item_index, effect0, effect1, effect2)
SELECT a.account_id, free.position, 5338, 0, 0, 0
FROM w2pp.accounts a
CROSS JOIN LATERAL (
    SELECT p AS position FROM generate_series(0, 127) AS p
    WHERE NOT EXISTS (
        SELECT 1 FROM w2pp.account_cargo c
        WHERE c.account_id = a.account_id AND c.position = p)
    ORDER BY p
    LIMIT 1
) AS free
WHERE a.name_key = convert_to(upper('SQLACC'), 'UTF8');
"@ | Out-Null
    Assert-Scalar "SELECT item_index FROM w2pp.account_cargo WHERE account_id = $accountId AND position = 0" 5338 "cargo free-position insert"

    # Explicit cargo upsert example (keeps the documented item).
    Invoke-Sql @"
INSERT INTO w2pp.account_cargo
    (account_id, position, item_index, effect0, effect1, effect2)
VALUES ((SELECT account_id FROM w2pp.accounts
         WHERE name_key = convert_to(upper('SQLACC'), 'UTF8')),
        0, 5338, 0, 0, 0)
ON CONFLICT (account_id, position) DO UPDATE
SET item_index = EXCLUDED.item_index,
    effect0 = EXCLUDED.effect0,
    effect1 = EXCLUDED.effect1,
    effect2 = EXCLUDED.effect2;
"@ | Out-Null
    Assert-Scalar "SELECT count(*) FROM w2pp.account_cargo WHERE account_id = $accountId" 1 "cargo upsert does not duplicate"

    # Character inventory upsert example.
    Invoke-Sql @"
INSERT INTO w2pp.character_inventory
    (character_id, position, item_index, effect0, effect1, effect2)
VALUES ((SELECT character_id FROM w2pp.characters
         WHERE name_key = convert_to(upper('SQLCHAR'), 'UTF8')),
        0, 5338, 0, 0, 0)
ON CONFLICT (character_id, position) DO UPDATE
SET item_index = EXCLUDED.item_index,
    effect0 = EXCLUDED.effect0,
    effect1 = EXCLUDED.effect1,
    effect2 = EXCLUDED.effect2;
"@ | Out-Null
    Assert-Scalar "SELECT item_index FROM w2pp.character_inventory WHERE character_id = $characterId AND position = 0" 5338 "inventory upsert"

    # Item-grant queue example.
    Invoke-Sql @"
INSERT INTO w2pp.item_grants (account_id, item_index, note)
SELECT account_id, 5338, 'operator grant'
FROM w2pp.accounts
WHERE name_key = convert_to(upper('SQLACC'), 'UTF8');
"@ | Out-Null
    Assert-Scalar "SELECT count(*) FROM w2pp.item_grants WHERE account_id = $accountId AND state = 0" 1 "item-grant queue insert"

    # Ranking example.
    $ranking = Invoke-Sql @"
SELECT c.exp FROM w2pp.accounts a
JOIN w2pp.characters c ON c.account_id = a.account_id
JOIN w2pp.character_extras e ON e.character_id = c.character_id
WHERE a.updated_at >= (CASE WHEN extract(month FROM now()) = 1
                            THEN date_trunc('year', now())
                            ELSE date_trunc('month', now()) - interval '1 month'
                       END)
  AND length(c.name) > 0
  AND c.base_level < 1000
ORDER BY c.exp DESC
LIMIT 500;
"@
    if (($ranking -split "`n")[0].Trim() -ne "4242") {
        throw "ranking query returned '$ranking'"
    }
    Write-Host "ok: ranking SQL"

    # Status examples.
    $accounts = [int](Invoke-Sql "SELECT count(*) AS accounts FROM w2pp.accounts")
    $characters = [int](Invoke-Sql "SELECT count(*) AS live_characters FROM w2pp.characters WHERE account_id IS NOT NULL")
    $sessions = [int](Invoke-Sql "SELECT count(*) AS sessions FROM pg_stat_activity WHERE datname = current_database()")

    if ($accounts -lt 1 -or $characters -lt 1 -or $sessions -lt 1) {
        throw "status SQL returned accounts=$accounts characters=$characters sessions=$sessions"
    }
    Write-Host "ok: status SQL"

    # COPY export example (client-side stdout).
    $copy = Invoke-SqlRows @"
COPY (SELECT account_id, convert_from(name, 'EUC_KR') AS name,
             convert_from(real_name, 'EUC_KR') AS real_name,
             coin, donate, state, created_at, updated_at
      FROM w2pp.accounts ORDER BY account_id)
TO STDOUT WITH (FORMAT csv, HEADER true);
"@
    if ($copy -notmatch "account_id" -or $copy -notmatch "SQLACC") {
        throw "COPY export did not contain the seeded account: $copy"
    }
    Write-Host "ok: COPY export"

    # pg_dump export path.
    $dump = & docker exec $script:pgContainer pg_dump -U $script:pgUser `
        -d $script:pgDatabase --schema=w2pp 2>&1

    if ($LASTEXITCODE -ne 0) {
        Write-Host ($dump -join "`n")
        throw "pg_dump failed"
    }

    if (($dump -join "`n") -notmatch "CREATE TABLE w2pp.item_grants") {
        throw "pg_dump output does not contain the item_grants table"
    }
    Write-Host "ok: pg_dump export"

    Remove-Item $settingsPath -Force -ErrorAction SilentlyContinue
} finally {
    Remove-Item (Join-Path $Root "settings-operator-sql.toml") -Force -ErrorAction SilentlyContinue
}

exit 0
