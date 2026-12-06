# Builds a throwaway `content-pack migrate` source from the legacy fixture.
#
# The legacy fixture in this directory does not keep the 16 MiB heightmap and
# 1 MiB attribute map sidecars, but the game-server content requires the maps
# pack. Generating the sidecars per run keeps the repository small while still
# exercising the real migration path.
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Destination
)

$ErrorActionPreference = 'Stop'

$legacy = Join-Path $PSScriptRoot 'legacy'
if (-not (Test-Path -LiteralPath $legacy)) {
    throw "legacy content fixture not found: $legacy"
}

$Destination = [System.IO.Path]::GetFullPath($Destination)

if (Test-Path -LiteralPath $Destination) {
    Remove-Item -LiteralPath $Destination -Recurse -Force
}

New-Item -ItemType Directory -Force -Path $Destination | Out-Null
Copy-Item -Path (Join-Path $legacy '*') -Destination $Destination -Recurse -Force

# 4096 x 4096 height grid and 1024 x 1024 attribute grid, zeroed. The sizes are
# the ones `Code/content/Types.h` validates (`kHeightmapBytes`,
# `kAttributeMapBytes`).
[System.IO.File]::WriteAllBytes(
    (Join-Path $Destination 'heightmap.dat'),
    (New-Object byte[] (4096 * 4096)))
[System.IO.File]::WriteAllBytes(
    (Join-Path $Destination 'AttributeMap.dat'),
    (New-Object byte[] (1024 * 1024)))

Write-Output $Destination
