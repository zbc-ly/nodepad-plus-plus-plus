param([switch]$SkipTest)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
if (!$SkipTest) { & (Join-Path $PSScriptRoot 'build-native.ps1') -Test -Package; return }
$version = [regex]::Match((Get-Content (Join-Path $projectRoot 'native/CMakeLists.txt') -Raw), 'project\([^\r\n]*\bVERSION\s+([\d.]+)').Groups[1].Value
$releaseRoot = Join-Path $projectRoot "release/$version-native"
$builtExe = Join-Path $projectRoot 'native/build/nodepad+++.exe'
$releaseExe = Join-Path $releaseRoot 'nodepad+++.exe'
if (!(Test-Path -LiteralPath $releaseExe) -or (Get-FileHash -LiteralPath $builtExe).Hash -ne (Get-FileHash -LiteralPath $releaseExe).Hash) {
    throw 'The current build does not match the runtime package. Run build-native.ps1 -Package first.'
}
$portableRoot = Join-Path $projectRoot "release/nodepad+++-${version}-portable"
New-Item -ItemType Directory -Force -Path $portableRoot | Out-Null
foreach ($entry in Get-ChildItem -LiteralPath $releaseRoot) {
    if ($entry.Name -in @('nodepad-workspace.json','nodepad-ai.json')) { continue }
    Copy-Item -LiteralPath $entry.FullName -Destination $portableRoot -Recurse -Force
}
$instructions = @"
nodepad+++ $version - Windows x64 portable edition

1. Extract the complete folder to a writable location.
2. Double-click nodepad+++.exe. No Node.js, Qt SDK or installation is needed.
3. Choose your notes workspace the first time you launch it.

Keep the DLLs and plugin folders beside the EXE. Copy the complete folder to move it.
The EXE is a native Qt application; it is not a single-file executable.
Notes and recovery data stay inside your selected workspace.
Your last workspace path is stored beside the EXE in nodepad-workspace.json.
"@
[IO.File]::WriteAllText((Join-Path $portableRoot 'START-HERE.txt'), $instructions, [Text.UTF8Encoding]::new($false))
$zipPath = Join-Path $projectRoot "release/nodepad+++-${version}-portable-Windows-x64.zip"
# Exclude machine-local workspace locator and encrypted AI credentials from the distributable archive.
$archiveFiles = Get-ChildItem -LiteralPath $portableRoot | Where-Object { $_.Name -notin @('nodepad-workspace.json','nodepad-ai.json') }
Compress-Archive -LiteralPath $archiveFiles.FullName -DestinationPath $zipPath -Force
# Verify both EXEs and each source snapshot before installing the shortcut.
Add-Type -AssemblyName System.IO.Compression.FileSystem
foreach ($package in @($zipPath,(Join-Path $projectRoot "release/nodepad+++-$version-Windows.zip"))) {
    $zip = [IO.Compression.ZipFile]::OpenRead($package)
    try {
        if ($zip.GetEntry('nodepad-workspace.json')) {throw 'Workspace locator in distribution'}
        if ($zip.GetEntry('nodepad-ai.json')) {throw 'AI credentials in distribution'}
        $exeStream = $zip.GetEntry('nodepad+++.exe').Open()
        try {
            if ((Get-FileHash -InputStream $exeStream).Hash -ne (Get-FileHash -LiteralPath $builtExe).Hash) {throw 'Executable mismatch'}
        } finally { $exeStream.Dispose() }
        $sources = [IO.Compression.ZipArchive]::new($zip.GetEntry('source.zip').Open())
        try {
            foreach ($source in Get-ChildItem -Path "$projectRoot/native/*" -Include '*.cpp','*.h','CMakeLists.txt','app.rc') {
                $key = 'native/' + $source.Name
                $entry = $sources.Entries | Where-Object { $_.FullName.Replace('\','/') -eq $key }
                if (!$entry) {throw "Missing source $key"}
                $stream = $entry.Open()
                try {
                    if ((Get-FileHash -InputStream $stream).Hash -ne (Get-FileHash -LiteralPath $source.FullName).Hash) {throw "Stale source $key"}
                } finally { $stream.Dispose() }
            }
        } finally { $sources.Dispose() }
    } finally { $zip.Dispose() }
}
# Verify a freshly extracted copy with only system directories on PATH.
$testRoot = Join-Path $projectRoot ('.test-workspaces/portable-' + [guid]::NewGuid().ToString())
$unpacked = Join-Path $testRoot 'app'
$workspace = Join-Path $testRoot 'notes'
New-Item -ItemType Directory -Force -Path $workspace | Out-Null
Expand-Archive -LiteralPath $zipPath -DestinationPath $unpacked
$demo = Join-Path $workspace 'demo.txt'
$report = Join-Path $workspace 'report.json'
[IO.File]::WriteAllText($demo, 'Portable executable startup verification', [Text.UTF8Encoding]::new($false))
$savedPath = $env:PATH
try {
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    $process = Start-Process -FilePath (Join-Path $unpacked 'nodepad+++.exe') -WorkingDirectory $workspace -ArgumentList @('--isolated','--root',('"'+$workspace+'"'),'--verify-startup',('"'+$report+'"'),('"'+$demo+'"')) -PassThru -WindowStyle Hidden
    if (!$process.WaitForExit(20000)) { Stop-Process -Id $process.Id; throw 'Portable startup timed out' }
    if ($process.ExitCode -ne 0) { throw "Portable startup failed: $($process.ExitCode)" }
    $result = Get-Content -LiteralPath $report -Raw -Encoding UTF8 | ConvertFrom-Json
    if (!$result.passed -or $result.tabs -ne 1 -or (Test-Path -LiteralPath (Join-Path $unpacked 'nodepad-workspace.json'))) { throw 'Portable verification failed' }
    $flowReport = Join-Path $workspace 'flow-report.json'
    $flowProcess = Start-Process -FilePath (Join-Path $unpacked 'nodepad+++.exe') -WorkingDirectory $workspace -ArgumentList @('--isolated','--root',('"'+$workspace+'"'),'--verify-flow',('"'+$flowReport+'"')) -PassThru -WindowStyle Hidden
    if (!$flowProcess.WaitForExit(25000)) { Stop-Process -Id $flowProcess.Id; throw 'Portable Mermaid preview timed out' }
    $flowResult = Get-Content -LiteralPath $flowReport -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($flowProcess.ExitCode -ne 0 -or !$flowResult.ok -or $flowResult.nodes -ne 3) { throw 'Portable Mermaid rendering failed' }

} finally { $env:PATH = $savedPath }
New-Item -ItemType Directory -Force -Path (Join-Path $projectRoot 'test-results') | Out-Null
$result | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $projectRoot 'test-results/portable-startup.json') -Encoding UTF8
$locator = Join-Path $releaseRoot 'nodepad-workspace.json'
if (!(Test-Path -LiteralPath (Join-Path $portableRoot 'nodepad-workspace.json')) -and (Test-Path -LiteralPath $locator)) {
    Copy-Item -LiteralPath $locator -Destination $portableRoot
}
$latestRoot = Join-Path $projectRoot 'release/latest'
New-Item -ItemType Directory -Force -Path $latestRoot | Out-Null
foreach ($entry in Get-ChildItem -LiteralPath $portableRoot) {
    if ($entry.Name -in @('nodepad-workspace.json','nodepad-ai.json')) { continue }
    Copy-Item -LiteralPath $entry.FullName -Destination $latestRoot -Recurse -Force
}
if (!(Test-Path -LiteralPath (Join-Path $latestRoot 'nodepad-workspace.json'))) {
    $portableLocator = Join-Path $portableRoot 'nodepad-workspace.json'
    if (Test-Path -LiteralPath $portableLocator) { Copy-Item -LiteralPath $portableLocator -Destination $latestRoot }
    elseif (Test-Path -LiteralPath $locator) { Copy-Item -LiteralPath $locator -Destination $latestRoot }
}
$shell = New-Object -ComObject WScript.Shell
$shortcutPath = Join-Path $projectRoot 'nodepad+++ Quick Start.lnk'
$shortcut = $shell.CreateShortcut($shortcutPath)
$shortcut.TargetPath = Join-Path $latestRoot 'nodepad+++.exe'
$shortcut.WorkingDirectory = $latestRoot
$shortcut.IconLocation = (Join-Path $latestRoot 'icon.ico') + ',0'
$shortcut.Description = 'nodepad+++ latest native editor'
$shortcut.Save()
Write-Output "Portable archive: $zipPath"
Write-Output "Latest executable (fixed path): $(Join-Path $latestRoot 'nodepad+++.exe')"
Write-Output "Executable: $(Join-Path $portableRoot 'nodepad+++.exe')"
Write-Output "Shortcut: $shortcutPath"
Write-Output ('Archive size: ' + [math]::Round((Get-Item -LiteralPath $zipPath).Length / 1MB, 1) + ' MB')
Write-Output 'Extracted portable startup and offline Mermaid rendering: PASS'
