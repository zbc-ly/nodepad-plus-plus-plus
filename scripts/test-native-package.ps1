$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$version = [regex]::Match((Get-Content (Join-Path $projectRoot 'native/CMakeLists.txt') -Raw), 'project\([^\r\n]*\bVERSION\s+([\d.]+)').Groups[1].Value
$nativeExe = Join-Path $projectRoot "release\$version-native\nodepad+++.exe"
$testBase = Join-Path $projectRoot '.test-workspaces'
New-Item -ItemType Directory -Force -Path $testBase | Out-Null
$testRoot = Join-Path $testBase ('package-' + [guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $testRoot | Out-Null
$demo = Join-Path $testRoot 'demo.html'
$report = Join-Path $testRoot 'report.json'
[System.IO.File]::WriteAllText($demo, '<html><body><p>Native packaged startup</p><table border="1"><tr><td>A</td><td>B</td></tr></table></body></html>', [System.Text.UTF8Encoding]::new($false))
$savedPath = $env:PATH
$process = $null
try {
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    $process = Start-Process -FilePath $nativeExe -ArgumentList @('--isolated','--root',('"'+$testRoot+'"'),'--verify-startup',('"'+$report+'"'),('"'+$demo+'"')) -PassThru -WindowStyle Hidden
    if (!$process.WaitForExit(15000)) { throw 'Packaged startup timed out' }
    if ($process.ExitCode -ne 0) { throw "Packaged executable failed: $($process.ExitCode)" }
    $data = Get-Content -LiteralPath $report -Raw -Encoding UTF8 | ConvertFrom-Json
    if (!$data.passed -or $data.tabs -ne 1 -or $data.applicationDir -notlike "*release/$version-native" -or $data.displayName -ne 'nodepad+++' -or !$data.windowTitle.Contains('nodepad+++')) { throw 'Packaged startup report invalid' }
    New-Item -ItemType Directory -Force -Path (Join-Path $projectRoot 'test-results') | Out-Null
    $data | ConvertTo-Json | Tee-Object -FilePath (Join-Path $projectRoot 'test-results\native-packaged-smoke.json')
} finally {
    $env:PATH = $savedPath
    if ($process -and !$process.HasExited) { Stop-Process -Id $process.Id }
}
