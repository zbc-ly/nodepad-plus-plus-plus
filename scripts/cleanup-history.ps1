param([switch]$Execute)
$ErrorActionPreference = 'Stop'
$projectRoot = [IO.Path]::GetFullPath((Split-Path $PSScriptRoot -Parent))
$targets = [System.Collections.Generic.List[object]]::new()
function Add-CleanupTarget([string]$Path, [string]$AllowedRoot) {
    if (!(Test-Path -LiteralPath $Path)) { return }
    $entry = Get-Item -LiteralPath $Path -Force
    $boundary = [IO.Path]::GetFullPath($AllowedRoot).TrimEnd('\') + '\'
    if (!$entry.FullName.StartsWith($boundary, [StringComparison]::OrdinalIgnoreCase)) { throw "Outside named cleanup directory: $Path" }
    if ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Refusing a linked cleanup root: $Path" }
    $targets.Add([pscustomobject]@{ Path=$entry.FullName; Root=$AllowedRoot })
}

# Project-only legacy code, previous releases and generated test data.
foreach ($relative in @('node_modules','src','tests','test-results','.test-workspaces','native\build','.toolchains\source-package','启动拾页.cmd','启动拾页旧版.cmd','package.json','package-lock.json','aqtinstall.log','scripts\build.cjs','scripts\create-icon.py','release\0.18.1-native\浣跨敤璇存槑.md')) {
    Add-CleanupTarget (Join-Path $projectRoot $relative) $projectRoot
}
$releaseRoot = Join-Path $projectRoot 'release'
foreach ($item in Get-ChildItem -LiteralPath $releaseRoot -Force) {
    if ($item.Name -ne 'latest' -and $item.Name -notmatch '^(nodepad\+\+\+-)?0\.(18\.1|19\.[012]|20\.0)-') { Add-CleanupTarget $item.FullName $releaseRoot }
}

$targets | Select-Object -ExpandProperty Path

if (!$Execute) {
    Write-Output 'PREVIEW ONLY. No files have been removed.'
    Write-Output 'Only files inside this project are included. Run with -Execute to delete the displayed targets.'
    exit 0
}

$running = Get-CimInstance Win32_Process | Where-Object { $_.ExecutablePath -and $_.ExecutablePath.StartsWith((Join-Path $projectRoot 'release\'), [StringComparison]::OrdinalIgnoreCase) }
if ($running) { throw 'Close all nodepad+++ / legacy tool windows before cleanup.' }
foreach ($target in $targets) {
    $entry = Get-Item -LiteralPath $target.Path -Force
    $boundary = [IO.Path]::GetFullPath($target.Root).TrimEnd('\') + '\'
    if (!$entry.FullName.StartsWith($boundary, [StringComparison]::OrdinalIgnoreCase) -or ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'Cleanup boundary changed.' }
    Remove-Item -LiteralPath $entry.FullName -Recurse -Force -ErrorAction Stop
}

Write-Output "Removed $($targets.Count) filesystem targets. Current 0.20.0 and earlier 0.19.x, 0.18.1 releases, C++ sources and toolchain retained."
