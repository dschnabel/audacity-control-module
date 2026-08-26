<#
.SYNOPSIS
    Graft mod-remote-control into an Audacity source tree so it builds in-tree.

.DESCRIPTION
    An Audacity module must link against the Audacity executable, which exports
    the transport API (ProjectAudioManager) that lives in src/ rather than in
    any shared library. There is no import library in the shipped installer, so
    the module has to be built inside a checkout of the matching Audacity
    source.

    This makes two changes to the Audacity tree, both idempotent:

      1. A directory junction at modules/scripting/mod-remote-control pointing
         at this repo's module sources. Junctions rather than symlinks, because
         they need neither elevation nor Developer Mode.
      2. Adds mod-remote-control to the MODULES list in
         modules/scripting/CMakeLists.txt.

    Re-running is safe; CI calls it on every build.

.EXAMPLE
    ./scripts/link-into-audacity.ps1 -AudacitySource . -ModuleSource ./_module/mod-remote-control
#>

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string] $AudacitySource,

    [Parameter(Mandatory = $true)]
    [string] $ModuleSource
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$moduleName = 'mod-remote-control'

$audacityRoot = (Resolve-Path -LiteralPath $AudacitySource).Path
$moduleRoot   = (Resolve-Path -LiteralPath $ModuleSource).Path

$groupDir = Join-Path $audacityRoot 'modules/scripting'
if (-not (Test-Path -LiteralPath $groupDir -PathType Container)) {
    throw "Not an Audacity source tree: '$groupDir' does not exist. " +
          "Expected a checkout of audacity/audacity at tag Audacity-3.7.8."
}

if (-not (Test-Path -LiteralPath (Join-Path $moduleRoot 'CMakeLists.txt'))) {
    throw "'$moduleRoot' has no CMakeLists.txt; that is not the module source directory."
}

# --- 1. Junction ------------------------------------------------------------

$linkPath = Join-Path $groupDir $moduleName

if (Test-Path -LiteralPath $linkPath) {
    # Remove whatever is there (stale junction, or a copy from an earlier run)
    # so a changed -ModuleSource actually takes effect.
    Remove-Item -LiteralPath $linkPath -Recurse -Force
}

New-Item -ItemType Junction -Path $linkPath -Target $moduleRoot | Out-Null
Write-Host "Linked $linkPath -> $moduleRoot"

# --- 2. Register with CMake -------------------------------------------------

$listFile = Join-Path $groupDir 'CMakeLists.txt'
$contents = Get-Content -LiteralPath $listFile -Raw

if ($contents -match [regex]::Escape($moduleName)) {
    Write-Host "$moduleName already listed in modules/scripting/CMakeLists.txt"
    return
}

# Line-based rather than a regex over the whole file, so this behaves the same
# whether git checked the tree out with LF or CRLF endings.
$newline = if ($contents.Contains("`r`n")) { "`r`n" } else { "`n" }
$lines = $contents -split "`r?`n"

$index = -1
for ($i = 0; $i -lt $lines.Count; $i++) {
    if ($lines[$i] -match '^\s*set\(\s*MODULES\s*$') { $index = $i; break }
}

if ($index -lt 0 -or $index -ge $lines.Count - 1) {
    throw "Could not find a 'set( MODULES' block in '$listFile'. " +
          "The Audacity module CMake layout may have changed; add " +
          "'$moduleName' to that list by hand."
}

$updated = @()
$updated += $lines[0..$index]
$updated += "   $moduleName"
$updated += $lines[($index + 1)..($lines.Count - 1)]

Set-Content -LiteralPath $listFile -Value ($updated -join $newline) -NoNewline
Write-Host "Added $moduleName to modules/scripting/CMakeLists.txt"
