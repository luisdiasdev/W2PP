#requires -Version 5.1
<#
.SYNOPSIS
    Protocol-level DBSrv path verification (tasks 6.4 - 6.7).

.DESCRIPTION
    Requires W2PP_PG_* (provided by tests/db/run_db_tests.ps1). It imports a
    fixture tree, starts DBSrv and drives the real protocols:

      6.4  character create / duplicate / delete / arch create / transfer
      6.5  capsule put-in, restart, capsule info, take-out through the item
           3443 import line
      6.6  NP admin login, account request/save, disable/enable and state 0-3
      6.7  CReadFiles user import, password update, donate and item fixtures

    It also asserts that the NP account reply carries an empty password field
    and that no log or report line contains a fixture credential.

    Exit 0 on success, 77 when PostgreSQL is not configured.
#>
param(
    [string]$ExeDir = "",
    [string]$CommonDir = ""
)

$ErrorActionPreference = "Stop"

if ($ExeDir -eq "") { $ExeDir = Join-Path $PSScriptRoot "..\..\build\x86-debug\Debug" }
if ($CommonDir -eq "") { $CommonDir = Join-Path $PSScriptRoot "..\..\build\Common" }

$ExeDir = (Resolve-Path $ExeDir).Path
$CommonDir = [System.IO.Path]::GetFullPath($CommonDir)

$packRoot = Join-Path $CommonDir "content"
if (-not (Test-Path (Join-Path $packRoot "manifest.toml"))) {
    & (Join-Path $ExeDir "content-pack.exe") migrate `
        --source (Join-Path $PSScriptRoot "..\fixtures\content\legacy") `
        --output $packRoot | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "content-pack migrate failed" }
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

$importUserDir = Join-Path $CommonDir "ImportUser"
$importDonateDir = Join-Path $CommonDir "ImportDonate"
$importItemDir = Join-Path $CommonDir "ImportItem"
$updateUserDir = Join-Path $CommonDir "serv00\update"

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

    $logs = @(Get-ChildItem (Join-Path $ExeDir "Log") -Filter "*.txt" -File -ErrorAction SilentlyContinue)

    foreach ($log in $logs) {
        $text = Get-Content $log.FullName -Raw -ErrorAction SilentlyContinue
        if ($text) { $count += ([regex]::Matches($text, "db server listening")).Count }
    }

    return $count
}

function Start-DbServer {
    $before = Count-ListenLines

    $script:server = Start-Process -FilePath (Join-Path $ExeDir "dbsrv.exe") `
        -WorkingDirectory $ExeDir -PassThru -WindowStyle Hidden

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
    return Invoke-Tool (Join-Path $ExeDir "db_path_probe.exe") (@($Action) + $Arguments)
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

try {
    # ---------------------------------------------------------------- setup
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

[dbsrv.redirect]
enabled = true
host = "127.0.0.1"
port = $redirectPort
client_id = "dbclient"

[tmsrv]
local_ip = "127.0.0.1"
"@

    $settingsPath = Join-Path $ExeDir "settings.toml"
    Set-Content -Path $settingsPath -Value $settings -Encoding ascii
    $env:W2PP_REDIRECT_PASSWORD = "dbpass"
    Set-Content -Path (Join-Path $ExeDir "Admin.txt") -Value "0 127 0 0 1" -Encoding ascii

    $check = Start-Process -FilePath (Join-Path $ExeDir "dbsrv.exe") `
        -ArgumentList "--check-settings" -WorkingDirectory $ExeDir `
        -PassThru -WindowStyle Hidden -Wait
    if ($check.ExitCode -ne 0) { throw "dbsrv --check-settings failed" }

    foreach ($directory in @($importUserDir, $importDonateDir, $importItemDir, $updateUserDir)) {
        if (Test-Path $directory) { Remove-Item "$directory\*" -Force -ErrorAction SilentlyContinue }
        New-Item -ItemType Directory -Force -Path $directory | Out-Null
    }

    $logDir = Join-Path $ExeDir "Log"
    if (-not (Test-Path $logDir)) { New-Item -ItemType Directory -Force -Path $logDir | Out-Null }
    Remove-Item "$logDir\*" -Force -ErrorAction SilentlyContinue

    if (Test-Path $fixtureRoot) { Remove-Item $fixtureRoot -Recurse -Force }

    $fixture = Join-Path $ExeDir "legacy_fixture.exe"
    $disPassword = "#discred"
    $blkPassword = "@blkcred"

    Assert-Exit (Invoke-Tool $fixture @($fixtureRoot, "PTH", "hunter2", "PTHCHAR", "20")) 0 "fixture PTH"
    Assert-Exit (Invoke-Tool $fixture @($fixtureRoot, "PTHADM", "hunter2", "PTHADMINCHAR", "1003")) 0 "fixture PTHADM"
    Assert-Exit (Invoke-Tool $fixture @($fixtureRoot, "PTHDEL", "_delcred", "PTHDELCHAR", "20")) 0 "fixture PTHDEL"
    Assert-Exit (Invoke-Tool $fixture @($fixtureRoot, "PTHDIS", $disPassword, "PTHDISCHAR", "20")) 0 "fixture PTHDIS"
    Assert-Exit (Invoke-Tool $fixture @($fixtureRoot, "PTHBLK", $blkPassword, "PTHBLKCHAR", "20")) 0 "fixture PTHBLK"

    $importReport = Join-Path $fixtureRoot "import.txt"
    Assert-Exit (Invoke-Tool (Join-Path $ExeDir "dbimport.exe") @("--source", $fixtureRoot, "--settings", $settingsPath, "--report", $importReport)) 0 "dbimport"

    # The transfer path needs the redirect (admin-client) link, so stand it up
    # before DBSrv connects.
    $redirect = Start-Process -FilePath (Join-Path $ExeDir "db_path_probe.exe") `
        -ArgumentList @("redirect", "$redirectPort") -PassThru -WindowStyle Hidden `
        -RedirectStandardOutput $redirectLog -RedirectStandardError $redirectErr

    if ($redirect.HasExited) { throw "redirect probe exited with code $($redirect.ExitCode)" }
    Start-Sleep -Milliseconds 500
    if ($redirect.HasExited) { throw "redirect probe exited with code $($redirect.ExitCode)" }

    Start-DbServer

    $login = @("127.0.0.1", "7514", "PTH", "hunter2")

    # ---------------------------------------------- 6.4 character paths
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

    # ----------------------------------------------- 6.5 capsule paths
    Assert-Exit (Invoke-Probe "putin" ($login + @("0"))) 0 "capsule put-in"

    $itemFiles = @(Get-ChildItem $importItemDir -File -ErrorAction SilentlyContinue)
    if ($itemFiles.Count -ne 1) {
        throw "expected exactly one ImportItem file after capsule put-in, found $($itemFiles.Count)"
    }

    $itemFields = ((Get-Content $itemFiles[0].FullName -Raw).Trim() -split '\s+')
    if ($itemFields.Count -lt 6 -or $itemFields[1] -ne "3443") {
        throw "unexpected ImportItem capsule line: $($itemFields -join ' ')"
    }

    $capsuleId = [int]$itemFields[3] * 256 + [int]$itemFields[5]
    Write-Host "capsule id from item 3443 line: $capsuleId"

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

    # --------------------------------------------------- 6.6 admin paths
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

    # ------------------------------------------------ 6.7 CReadFiles paths
    $importUserFile = Join-Path $importUserDir "bulk1.txt"
    @(
        "PTHBULK",
        "bulkpass1",
        "Bulk User",
        "111",
        "222",
        "bulk@example.test",
        "555-0101",
        "1 Bulk Street",
        "0"
    ) | Set-Content -Path $importUserFile -Encoding ascii

    $bulkLogin = @("127.0.0.1", "7514", "PTHBULK", "bulkpass1")
    $imported = Wait-Login "PTHBULK" "bulkpass1" 12
    Assert-Exit $imported 0 "bulk user import"

    $updateFile = Join-Path $updateUserDir "bulk1.txt"
    @("PTHBULK", "bulkpass2") | Set-Content -Path $updateFile -Encoding ascii

    $updated = Wait-Login "PTHBULK" "bulkpass2" 12
    Assert-Exit $updated 0 "bulk password update"
    Assert-Exit (Invoke-Probe "login" $bulkLogin) 2 "old bulk password refused"

    Set-Content -Path (Join-Path $importDonateDir "bulk1.txt") -Value "PTHBULK 15" -Encoding ascii
    Set-Content -Path (Join-Path $importItemDir "bulk1.txt") `
        -Value "PTHBULK 500 1 2 3 4 5 6" -Encoding ascii

    $deadline = [DateTime]::UtcNow.AddSeconds(70)
    $donateOk = $false
    $itemOk = $false
    $donateText = ""
    $cargoText = ""

    while ([DateTime]::UtcNow -lt $deadline -and -not ($donateOk -and $itemOk)) {
        $donateText = (Invoke-Probe "admin-request" ($admin + @("PTHBULK"))).Output
        $cargoText = (Invoke-Probe "cargo" @("127.0.0.1", "7514", "PTHBULK", "bulkpass2")).Output

        $donateOk = $donateText -match "donate=15"
        $itemOk = $cargoText -match "index=500"

        if (-not ($donateOk -and $itemOk)) { Start-Sleep -Seconds 3 }
    }

    if (-not $donateOk) { Write-Host $donateText; throw "donate import did not add 15" }
    if (-not $itemOk) { Write-Host $cargoText; throw "item import did not add item 500" }
    Write-Host "ok: donate and item imports"

    # ------------------------------------- credential non-disclosure scan
    $secretValues = @("hunter2", "bulkpass1", "bulkpass2", "delcred", "discred", "blkcred")
    $sources = @()

    if (Test-Path (Join-Path $ExeDir "Log")) {
        $sources += @(Get-ChildItem (Join-Path $ExeDir "Log") -File |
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

    if ($redirect -ne $null -and -not $redirect.HasExited) {
        $redirect.Kill()
        $redirect.WaitForExit()
    }

    if ($redirect -ne $null -and $redirect.HasExited) {
        Write-Host "redirect exit code: $($redirect.ExitCode)"
    }

    foreach ($file in @($redirectLog, $redirectErr)) {
        if (Test-Path $file) {
            Write-Host "--- $file"
            Get-Content $file -ErrorAction SilentlyContinue | ForEach-Object { Write-Host $_ }
            Remove-Item $file -Force -ErrorAction SilentlyContinue
        }
    }

    if (Test-Path $fixtureRoot) { Remove-Item $fixtureRoot -Recurse -Force }

    foreach ($directory in @($importUserDir, $importDonateDir, $importItemDir, $updateUserDir)) {
        if (Test-Path $directory) { Remove-Item "$directory\*" -Force -ErrorAction SilentlyContinue }
    }

    Remove-Item Env:\W2PP_REDIRECT_PASSWORD -ErrorAction SilentlyContinue
}

exit 0
