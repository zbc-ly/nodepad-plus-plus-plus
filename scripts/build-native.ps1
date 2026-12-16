param([switch]$Test, [switch]$Package)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$version = [regex]::Match((Get-Content (Join-Path $projectRoot 'native/CMakeLists.txt') -Raw), 'project\([^\r\n]*\bVERSION\s+([\d.]+)').Groups[1].Value
$qtRoot = Join-Path $projectRoot '.toolchains\Qt\6.8.3\mingw_64'
$compilerRoot = Join-Path $projectRoot '.toolchains\Qt\Tools\mingw1310_64\bin'
$ninjaRoot = python -c 'import ninja; print(ninja.BIN_DIR)'
if ($LASTEXITCODE) { throw 'Missing Python ninja package' }
$env:PATH = "$compilerRoot;$qtRoot\bin;$ninjaRoot;$env:PATH"
if (!(Test-Path "$compilerRoot\g++.exe")) { throw 'Missing Qt / MinGW. See native/README.md for installation.' }
Push-Location $projectRoot
try {
    python -m cmake -S native -B native/build -G Ninja "-DCMAKE_PREFIX_PATH=$qtRoot" -DCMAKE_BUILD_TYPE=Release
    if ($LASTEXITCODE) { throw 'CMake configure failed' }
    python -m cmake --build native/build -j 4
    if ($LASTEXITCODE) { throw 'C++ build failed' }
    if ($Test) {
        New-Item -ItemType Directory -Force -Path 'test-results' | Out-Null
        # Clipboard tests use Qt's private offscreen clipboard. WebView2 requires Windows.
        $desktop = @('flowcharts','flowEditing','themeSwitching')
        $oldPlatform = $env:QT_QPA_PLATFORM
        $oldFonts = $env:QT_QPA_FONTDIR
        try {
            $env:QT_QPA_PLATFORM = 'offscreen'
            $env:QT_QPA_FONTDIR = "$env:windir\Fonts"
            $cases = & native/build/shiye_native_tests.exe -functions | ForEach-Object { $_.Replace('()','') } | Where-Object { $_ -and $_ -notin $desktop }
            if ($LASTEXITCODE -or !$cases) {throw 'No test cases discovered'}
            & native/build/shiye_native_tests.exe @cases -o test-results/native-offscreen.txt,txt
            $testExitCode = $LASTEXITCODE
            $env:QT_QPA_PLATFORM = 'windows'
            & native/build/shiye_native_tests.exe @desktop -o test-results/native-windows.txt,txt
            $desktopExitCode = $LASTEXITCODE
            Get-Content test-results/native-offscreen.txt,test-results/native-windows.txt -Encoding UTF8 | Where-Object { $_ -notmatch '^QWARN .*This plugin does not support' } | Tee-Object -FilePath test-results/native-test.txt
            if ($testExitCode -or $desktopExitCode) {throw 'Native tests failed'}
        } finally {
            $env:QT_QPA_PLATFORM = $oldPlatform
            $env:QT_QPA_FONTDIR = $oldFonts
        }
    }
    if ($Package) {
        $destination = Join-Path $projectRoot "release\$version-native"
        New-Item -ItemType Directory -Force -Path $destination | Out-Null
        Copy-Item -LiteralPath 'native/build/nodepad+++.exe' -Destination $destination
        Copy-Item -LiteralPath 'resources/icon.ico' -Destination $destination
        Copy-Item -LiteralPath 'native/build/WebView2Loader.dll' -Destination $destination
        Copy-Item -LiteralPath 'resources/mermaid' -Destination $destination -Recurse -Force
        & "$qtRoot\bin\windeployqt.exe" --release --compiler-runtime --no-translations --no-opengl-sw --no-system-d3d-compiler "$destination\nodepad+++.exe"
        if ($LASTEXITCODE) { throw 'Qt deployment failed' }
        Copy-Item -LiteralPath 'native/README.md' -Destination "$destination\使用说明.md"
        New-Item -ItemType Directory -Force -Path "$destination\licenses" | Out-Null
        Copy-Item -Path 'native/licenses/*' -Destination "$destination\licenses"
        Copy-Item -LiteralPath 'resources/mermaid/LICENSE' -Destination "$destination\licenses\Mermaid-MIT.txt"
        Copy-Item -LiteralPath '.toolchains/webview2/LICENSE.txt' -Destination "$destination\licenses\WebView2.txt"
        Copy-Item -LiteralPath (Join-Path (Split-Path $compilerRoot -Parent) 'licenses\gcc\COPYING.RUNTIME') -Destination "$destination\licenses\GCC-Runtime-Exception.txt"
        $sourceStage = Join-Path $projectRoot ('.test-workspaces/source-' + [guid]::NewGuid().ToString())
        foreach ($dir in @('native','scripts','resources')) { New-Item -ItemType Directory -Force -Path (Join-Path $sourceStage $dir) | Out-Null }
        Copy-Item -Path 'native/*.cpp','native/*.h','native/CMakeLists.txt','native/app.rc','native/README.md' -Destination (Join-Path $sourceStage 'native')
        Copy-Item -LiteralPath 'scripts/package-portable.ps1' -Destination (Join-Path $sourceStage 'scripts')
        Copy-Item -LiteralPath 'scripts/build-native.ps1' -Destination (Join-Path $sourceStage 'scripts')
        Copy-Item -LiteralPath 'scripts/test-native-package.ps1' -Destination (Join-Path $sourceStage 'scripts')
        Copy-Item -LiteralPath 'scripts/cleanup-history.ps1' -Destination (Join-Path $sourceStage 'scripts')
        Copy-Item -LiteralPath 'resources/icon.ico' -Destination (Join-Path $sourceStage 'resources')
        Copy-Item -LiteralPath 'resources/mermaid' -Destination (Join-Path $sourceStage 'resources') -Recurse -Force
        New-Item -ItemType Directory -Force -Path (Join-Path $sourceStage '.toolchains') | Out-Null
        Copy-Item -LiteralPath '.toolchains/webview2' -Destination (Join-Path $sourceStage '.toolchains') -Recurse -Force
        Copy-Item -LiteralPath 'native/licenses' -Destination (Join-Path $sourceStage 'native') -Recurse -Force
        Compress-Archive -Path "$sourceStage\*" -DestinationPath "$destination\source.zip" -Force
        if ((Get-Item -LiteralPath 'native/build/nodepad+++.exe').VersionInfo.ProductVersion -ne $version) {throw 'Executable version mismatch'}
        $archiveFiles = Get-ChildItem -LiteralPath $destination | Where-Object { $_.Name -notin @('nodepad-workspace.json','nodepad-ai.json') }
        Compress-Archive -LiteralPath $archiveFiles.FullName -DestinationPath "release\nodepad+++-$version-Windows.zip" -Force
        & (Join-Path $PSScriptRoot 'test-native-package.ps1')
        & (Join-Path $PSScriptRoot 'package-portable.ps1') -SkipTest
    }
} finally { Pop-Location }
